#ifndef hmiEncoder_h
#define hmiEncoder_h

#include "Arduino.h"
#include "00_ioInterface.h"
#include "digitalInput.h"

#define HMI_ENCODER_COUNTS_PER_DETENT_4     4       ///< Zaehlschritte je Rastung (Vierfachauswertung)
#define HMI_ENCODER_BUTTON_DEBOUNCE_MS_8    8       ///< Ab 10 ms wuerde digitalInput im Konstruktor loggen, bevor Serial laeuft
#define HMI_ENCODER_MAX_PENDING_DETENTS_100 100     ///< Begrenzung gepufferter Rastungen

/**
 * @brief Bedienencoder mit Rastungen und Taster.
 * Die Quadratur wird von der HAL ausgewertet, hier werden die gelieferten Zaehlschritte zu Rastungen
 * zusammengefasst. Eine Rastung zaehlt erst nach vollen HMI_ENCODER_COUNTS_PER_DETENT_4 Schritten in
 * dieselbe Richtung; Pendeln um eine Rastposition erzeugt daher keine Ausgabe (Hysterese).
 * Rastungen zwischen zwei Abfragen werden gepuffert und einzeln ausgegeben.
 */
class hmiEncoder:public IO_Interface
{
	public:
                        hmiEncoder              ()
    {
        this->f_invertedDirection   = false;
        this->f_encoderLogicLevel   = false;
        this->ioType                = IO_TYPE__HMI_ENCODER;
        this->countAccumulator      = 0;
        this->producedDetents       = 0;
        this->consumedDetents       = 0;
        this->pushButton.setDebounceTime(HMI_ENCODER_BUTTON_DEBOUNCE_MS_8, HMI_ENCODER_BUTTON_DEBOUNCE_MS_8);
    }
    /**
     * @brief Bleibt fuer Abwaertskompatibilitaet erhalten.
     * Die Rastungen werden aus der Quadratur bestimmt und sind damit unabhaengig vom Ruhepegel.
     */
    void                setLogicLevel           (const bool ENCODER_IS_HIGH_ACTIVE){this->f_encoderLogicLevel = ENCODER_IS_HIGH_ACTIVE;}
    void                invertTurningDirection  (){this->f_invertedDirection = !this->f_invertedDirection;}
    /**
     * @brief Liefert eine gepufferte Rastung und entfernt sie aus dem Puffer.
     * @return MOVEMENT__RIGHT, MOVEMENT__LEFT oder MOVEMENT__IDLE, wenn keine Rastung ansteht
     */
    e_MOVEMENT_t        getTurningDirection     ()
    {
        e_MOVEMENT_t direction = MOVEMENT__IDLE;

        //Rastungen werden vom ECM Task erzeugt und hier verbraucht, getrennte Zaehler vermeiden eine Sperre
        const int16_t PENDING_DETENTS   = (int16_t)(this->producedDetents - this->consumedDetents);
        const bool    IS_FORWARD        = (0 < PENDING_DETENTS);
        const bool    IS_BACKWARD       = (0 > PENDING_DETENTS);
        if(IS_FORWARD)
        {
            this->consumedDetents++;
        }
        else if(IS_BACKWARD)
        {
            this->consumedDetents--;
        }
        else
        {
            //Keine Rastung gepuffert
        }
        if(IS_FORWARD || IS_BACKWARD)
        {
            //Vorwaerts (A eilt B voraus) entspricht dem bisherigen MOVEMENT__RIGHT
            const bool IS_RIGHT = (IS_FORWARD != this->f_invertedDirection);
            direction = (IS_RIGHT ? MOVEMENT__RIGHT : MOVEMENT__LEFT);
        }
        else
        {
            //Keine Rastung, MOVEMENT__IDLE
        }

        return direction;
    }
    bool                buttonPressed           (){return this->pushButton.fallingEdge();}
    bool                buttonReleased          (){return this->pushButton.risingEdge();}
    bool                isButtonDown            (){return this->pushButton.islow();}
    //Hal handling
    bool            newDataAvailable        (){return false;}
    void            setHalData              (u_HAL_DATA_t* P_DATA)
    {
        if(nullptr != P_DATA)
        {
            u_HAL_DATA_t buttonData;
            memset(&buttonData, 0, sizeof(u_HAL_DATA_t));
            buttonData.digitalIoData.state = P_DATA->encoderData.stateZ;
            this->pushButton.setHalData(&buttonData);

            this->countAccumulator += P_DATA->encoderData.countDelta;

            //Division rundet Richtung 0, der Rest behaelt sein Vorzeichen; Pendeln unter einer Rastung erzeugt so keine Ausgabe
            const int32_t NEW_DETENTS   = (this->countAccumulator / HMI_ENCODER_COUNTS_PER_DETENT_4);
            this->countAccumulator     -= (NEW_DETENTS * HMI_ENCODER_COUNTS_PER_DETENT_4);

            //Nicht abgeholte Rastungen begrenzen, damit das Menue nach langer Pause nicht nachlaeuft
            const int16_t PENDING_DETENTS   = (int16_t)(this->producedDetents - this->consumedDetents);
            const int16_t LIMITED_PENDING   = (int16_t)constrain(PENDING_DETENTS + NEW_DETENTS, -HMI_ENCODER_MAX_PENDING_DETENTS_100, HMI_ENCODER_MAX_PENDING_DETENTS_100);
            this->producedDetents           = (int16_t)(this->producedDetents + (LIMITED_PENDING - PENDING_DETENTS));
        }
        else
        {
            //Keine Daten uebergeben
        }
    }
    u_HAL_DATA_t 	getHalData			    ()
	{
		u_HAL_DATA_t DATA;
        memset(&DATA, 0, sizeof(u_HAL_DATA_t));

		return DATA;
	}


    private:
    bool                f_invertedDirection;
    bool                f_encoderLogicLevel;
    digitalInput        pushButton;
    int32_t             countAccumulator;   ///< Zaehlschritte seit der letzten vollen Rastung, nur ECM Task
    volatile int16_t    producedDetents;    ///< Erzeugte Rastungen (vorwaerts positiv), schreibt nur der ECM Task
    volatile int16_t    consumedDetents;    ///< Abgeholte Rastungen, schreibt nur die Applikation
};

#endif
