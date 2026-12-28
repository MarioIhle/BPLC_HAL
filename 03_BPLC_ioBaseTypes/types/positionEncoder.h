#ifndef positionEncoder_h
#define positionEncoder_h

#include "Arduino.h"
#include "00_ioInterface.h"
#include "digitalInput.h"

#define POSITION_ENCODER_COUNTS_PER_PULSE_4 4       ///< Vierfachauswertung: jede Flanke von A und B ist ein Zaehlschritt
#define POSITION_ENCODER_DEGREE_PER_REV_360 360
#define POSITION_ENCODER_STATE_COUNT_4      4       ///< Zustaende der Spuren A/B, Code = (A << 1) | B
#define POSITION_ENCODER_TRACK_A_SHIFT_1    1

/**
 * @brief Positionsencoder mit A/B Spur und Z Index.
 * Die Spuren werden entprellt und als Gray-Code ausgewertet (vier Zaehlschritte je Strich).
 * Die Position bezieht sich auf den Z Index und ist erst nach der ersten steigenden Flanke von Z gueltig.
 * Grenze: der Entpreller der Spuren (2 ms je Flanke) erlaubt ca. 150 Hz pro Spur.
 */
class positionEncoder:public IO_Interface
{
	public:
    /**
     * @brief Erzeugt einen Positionsencoder.
     * @param PULSES_PER_REV Striche pro Umdrehung, intern wird vierfach ausgewertet
     */
                        positionEncoder                 (const uint16_t PULSES_PER_REV)
    {
        this->ioType                = IO_TYPE__POSITION_ENCODER;
        this->countsPerRevolution   = (int32_t)PULSES_PER_REV * POSITION_ENCODER_COUNTS_PER_PULSE_4;
        this->position              = 0;
        this->lastStateAB           = this->getStateAB();
        this->f_zIndexIsKnown       = false;
    }
    /**
     * @brief Liefert die Position in Grad bezogen auf den Z Index.
     * @return Position 0..359 Grad, 0 solange der Z Index nicht bekannt ist
     */
    uint16_t            getPositionInDegree             ()
    {
        uint16_t positionInDegree = 0;

        const bool IS_POSITION_VALID = (this->f_zIndexIsKnown && (0 < this->countsPerRevolution));
        if(IS_POSITION_VALID)
        {
            positionInDegree = (uint16_t)((this->position * POSITION_ENCODER_DEGREE_PER_REV_360) / this->countsPerRevolution);
        }
        else
        {
            //Z Index noch nicht gefunden, Position unbekannt
        }
        return positionInDegree;
    }
    /**
     * @brief Liefert die Position in Zaehlschritten innerhalb einer Umdrehung bezogen auf den Z Index.
     * Der Rueckgabetyp begrenzt auf Encoder bis 16383 Striche pro Umdrehung.
     * @return Position 0..(4 * PULSES_PER_REV - 1), 0 solange der Z Index nicht bekannt ist
     */
    uint16_t            getPositionIncrement            ()
    {
        uint16_t positionIncrement = 0;

        if(this->f_zIndexIsKnown)
        {
            positionIncrement = (uint16_t)this->position;
        }
        else
        {
            //Z Index noch nicht gefunden, Position unbekannt
        }
        return positionIncrement;
    }

    //Hal handling
    bool            newDataAvailable(){return false;}
    /**
     * @brief Uebernimmt die Spurpegel von der HAL, zaehlt Gray-Code-Schritte und wertet den Z Index aus.
     * @param P_DATA Pegel der Spuren A, B und Z
     */
    void            setHalData      (u_HAL_DATA_t* P_DATA)
    {
        if(nullptr != P_DATA)
        {
            u_HAL_DATA_t BUFFER;
            BUFFER.digitalIoData.state = P_DATA->encoderData.stateA;
            this->A.setHalData(&BUFFER);
            BUFFER.digitalIoData.state = P_DATA->encoderData.stateB;
            this->B.setHalData(&BUFFER);
            BUFFER.digitalIoData.state = P_DATA->encoderData.stateZ;
            this->Z.setHalData(&BUFFER);

            //Richtung aus dem Zustandswechsel, nicht aus den Flankenmerkern: die loeschen sich beim Lesen
            const uint8_t STATE_AB = this->getStateAB();
            this->addStep(this->getStep(this->lastStateAB, STATE_AB));
            this->lastStateAB = STATE_AB;

            const bool Z_RISING_EDGE = this->Z.risingEdge();
            if(Z_RISING_EDGE)
            {
                this->position          = 0;
                this->f_zIndexIsKnown   = true;
            }
            else
            {
                //Keine Z Flanke
            }
        }
        else
        {
            //Keine Daten uebergeben
        }
    }
    u_HAL_DATA_t    getHalData      ()
    {
        u_HAL_DATA_t DATA; 
        memset(&DATA, 0, sizeof(u_HAL_DATA_t));
    
        return DATA;
    }

    private: 
    /**
     * @brief Bildet den entprellten Zustand der Spuren als Gray-Code.
     * @return Code (A << 1) | B
     */
    uint8_t         getStateAB      ()
    {
        const uint8_t STATE_A = this->A.getState() ? 1 : 0;
        const uint8_t STATE_B = this->B.getState() ? 1 : 0;
        return (uint8_t)((STATE_A << POSITION_ENCODER_TRACK_A_SHIFT_1) | STATE_B);
    }
    /**
     * @brief Ermittelt den Zaehlschritt zwischen zwei Spurzustaenden.
     * Vorwaerts (A eilt B voraus): 00 -> 10 -> 11 -> 01 -> 00. Wechseln beide Spuren gleichzeitig,
     * ist die Richtung unbekannt und es wird nicht gezaehlt.
     * @param LAST_STATE_AB Zustand der letzten Auswertung
     * @param STATE_AB      aktueller Zustand
     * @return +1 vorwaerts, -1 rueckwaerts, 0 ohne oder bei ungueltigem Wechsel
     */
    int8_t          getStep         (const uint8_t LAST_STATE_AB, const uint8_t STATE_AB)
    {
        static const int8_t ARR_STEP[POSITION_ENCODER_STATE_COUNT_4][POSITION_ENCODER_STATE_COUNT_4] =
        {
            // neu: 00  01  10  11
            {        0, -1,  1,  0 },  //alt 00
            {        1,  0,  0, -1 },  //alt 01
            {       -1,  0,  0,  1 },  //alt 10
            {        0,  1, -1,  0 },  //alt 11
        };
        return ARR_STEP[LAST_STATE_AB][STATE_AB];
    }
    /**
     * @brief Addiert einen Zaehlschritt und haelt die Position innerhalb einer Umdrehung.
     * @param STEP Zaehlschritt +1, -1 oder 0
     */
    void            addStep         (const int8_t STEP)
    {
        const bool IS_STEP_VALID = ((0 != STEP) && (0 < this->countsPerRevolution));
        if(IS_STEP_VALID)
        {
            //Rueckwaerts ueber 0 springt auf das Ende der Umdrehung
            this->position = (this->position + STEP + this->countsPerRevolution) % this->countsPerRevolution;
        }
        else
        {
            //Kein Schritt oder Encoder ohne Striche
        }
    }

    int32_t             countsPerRevolution;    ///< Zaehlschritte pro Umdrehung (Striche * 4)
    volatile int32_t    position;               ///< Zaehlschritte seit dem letzten Z Index, 0..countsPerRevolution-1
    uint8_t             lastStateAB;            ///< Spurzustand der letzten Auswertung
    digitalInput        A;
    digitalInput        B; 
    digitalInput        Z;   	   
    volatile bool       f_zIndexIsKnown;        ///< Mindestens eine steigende Flanke von Z erkannt
};
#endif