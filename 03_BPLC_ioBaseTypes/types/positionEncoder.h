#ifndef positionEncoder_h
#define positionEncoder_h

#include "Arduino.h"
#include "00_ioInterface.h"

#define POSITION_ENCODER_COUNTS_PER_PULSE_4 4   ///< Vierfachauswertung: 4 Zaehlschritte je Strich
#define POSITION_ENCODER_DEGREE_PER_REV_360 360

/**
 * @brief Positionsencoder mit A/B Spur und Z Index.
 * Die Quadratur wird von der HAL ausgewertet, hier werden nur die gelieferten Zaehlschritte
 * aufsummiert. Die Position bezieht sich auf den Z Index und ist erst nach dem ersten Z Impuls gueltig.
 * Schreiber ist ausschliesslich der ECM Task, die Applikation liest nur.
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
        this->lostStepCount         = 0;
        this->f_zIndexIsKnown       = false;
        this->lastStateZ            = false;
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
            positionInDegree = (uint16_t)((this->getPositionIncrement() * (uint32_t)POSITION_ENCODER_DEGREE_PER_REV_360) / (uint32_t)this->countsPerRevolution);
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

        const bool IS_POSITION_VALID = (this->f_zIndexIsKnown && (0 < this->countsPerRevolution));
        if(IS_POSITION_VALID)
        {
            //Position kann durch Rueckwaertsdrehen negativ werden, daher in den Bereich einer Umdrehung abbilden
            const int32_t POSITION          = this->position;
            int32_t       positionInRev     = (POSITION % this->countsPerRevolution);
            if(0 > positionInRev)
            {
                positionInRev += this->countsPerRevolution;
            }
            else
            {
                //Bereits im gueltigen Bereich
            }
            positionIncrement = (uint16_t)positionInRev;
        }
        else
        {
            //Z Index noch nicht gefunden, Position unbekannt
        }

        return positionIncrement;
    }
    /**
     * @brief Liefert die Anzahl der Abtastungen, bei denen ein Schritt verloren ging.
     * Steigt der Wert, ist die Abtastung (I2C Bus) zu langsam fuer die Drehzahl.
     * @return Anzahl verlorener Schritte seit dem Start
     */
    uint32_t            getLostStepCount                (){return this->lostStepCount;}

    //Hal handling
    bool            newDataAvailable(){return false;}
    void            setHalData      (u_HAL_DATA_t* P_DATA)
    {
        if(nullptr != P_DATA)
        {
            this->position += P_DATA->encoderData.countDelta;

            if(P_DATA->encoderData.stepLost)
            {
                this->lostStepCount++;
            }
            else
            {
                //Kein Schritt verloren
            }
            //Z Index: steigende Flanke setzt den Nullpunkt
            const bool Z_RISING_EDGE = (P_DATA->encoderData.stateZ && (!this->lastStateZ));
            if(Z_RISING_EDGE)
            {
                this->position          = 0;
                this->f_zIndexIsKnown   = true;
            }
            else
            {
                //Keine Z Flanke
            }
            this->lastStateZ = P_DATA->encoderData.stateZ;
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
    int32_t             countsPerRevolution;    ///< Zaehlschritte pro Umdrehung (Striche * 4)
    volatile int32_t    position;               ///< Zaehlschritte seit dem letzten Z Index
    volatile uint32_t   lostStepCount;          ///< Abtastungen mit verlorenem Schritt
    volatile bool       f_zIndexIsKnown;        ///< Mindestens ein Z Impuls erkannt
    bool                lastStateZ;             ///< Z Pegel der letzten Uebergabe
};
#endif
