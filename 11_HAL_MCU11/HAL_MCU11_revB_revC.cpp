#include "HAL_MCU11.h"

//Callback für Hardware Interrupt 
//Zaehler der INT-Ereignisse, gehoert dem ECM. Jedes ECM erkennt neue Interrupts an einem
//geaenderten Stand, so verbraucht kein ECM das Ereignis fuer ein anderes.
volatile uint32_t* p_intEventCountMcuRevB = nullptr;
//Zaehlerstand fuer die IO-Abfrage (Kanal INT_COUNTER), es gibt je System nur eine MCU11
static counter intEventCounter;

static void IRAM_ATTR INT_ISR_MCU_REV_B()
{
    (*p_intEventCountMcuRevB)++;
}
HAL_MCU11_revB::HAL_MCU11_revB(volatile uint32_t* const cp_intEventCount)
{
    p_intEventCountMcuRevB = cp_intEventCount;
}
bool HAL_MCU11_revB::init(const e_EC_ADDR_t ADDR)
{
    //Alles Initialisieren
    this->p_buzzer  = nullptr;
    this->p_encoder = nullptr;
    this->p_ld1     = nullptr;
    this->p_ld2     = nullptr;
    this->p_ld3     = nullptr;
    this->p_oen     = nullptr;

    this->oenLog.commandedState = false;
    this->oenLog.loggedState    = false;
    this->oenLog.loggedPinLevel = LOW;
    this->oenLog.isInitialized  = false;

    //encoder
    pinMode(this->PIN.ENCODER_A, INPUT);
    pinMode(this->PIN.ENCODER_B, INPUT);
    pinMode(this->PIN.ENCODER_BUTTON, INPUT);
    //A/B zaehlt der PCNT in Hardware, so geht zwischen zwei Abfragen keine Rastung verloren
    if(!mcu11PcntEncoder_begin(this->PIN.ENCODER_A, this->PIN.ENCODER_B))
    {
        this->printLog("ONBOARD ENCODER PCNT INIT FAILED", __FILENAME__, __LINE__);
    }
    else
    {
        //PCNT bereit
    }
    //ld1-3
    pinMode(this->PIN.LD1, OUTPUT);
    pinMode(this->PIN.LD2, OUTPUT);
    pinMode(this->PIN.LD3, OUTPUT);    
    //BUZZER
    mcu11Buzzer_begin(this->PIN.BUZZER);
    //oen
    pinMode(this->PIN.OEN, OUTPUT);
    //INT
    pinMode(this->PIN.INT, INPUT_PULLUP);
    attachInterrupt(this->PIN.INT, INT_ISR_MCU_REV_B, CHANGE);       
    //Serielle Schnittstellen
    Serial.begin(this->baudrate.USB);       //USB
    Serial1.begin(this->baudrate.RS232, SERIAL_8N1, 32, 33);    //RS232
    Serial2.begin(this->baudrate.RS485);    //RS485
    //I2C
    Wire.begin();

    this->printLog("MCU11revB INIT SUCCESSFUL", __FILENAME__, __LINE__);  

    return true;
}
bool HAL_MCU11_revB::mapObjectToChannel(IO_Interface* P_IO_OBJECT, const e_EC_CHANNEL_t CHANNEL)
{
    bool error = true;
    switch(CHANNEL)
    {
        case MCU_CHANNEL__ENCODER:
            if(P_IO_OBJECT->getIoType() == IO_TYPE__HMI_ENCODER)
            {
                this->p_encoder = P_IO_OBJECT;
                error = false;
            }
            break;

        case MCU_CHANNEL__BUZZER:
            if(P_IO_OBJECT->getIoType() == IO_TYPE__OUTPUT_PUSH)
            {
                this->p_buzzer = P_IO_OBJECT;
                error = false;
            }            
            break;

        case MCU_CHANNEL__OEN:
            if(P_IO_OBJECT->getIoType() == IO_TYPE__OUTPUT_PUSH)
            {
                this->p_oen = P_IO_OBJECT;
                error = false;
            }
            break;

        case MCU_CHANNEL__LD1:
            if(P_IO_OBJECT->getIoType() == IO_TYPE__OUTPUT_PUSH)
            {
                this->p_ld1 = P_IO_OBJECT;
                error = false;
            }
            break;

        case MCU_CHANNEL__LD2:
            if(P_IO_OBJECT->getIoType() == IO_TYPE__OUTPUT_PUSH)
            {
                this->p_ld2 = P_IO_OBJECT;
                error = false;
            }
            break;

        case MCU_CHANNEL__LD3:
            if(P_IO_OBJECT->getIoType() == IO_TYPE__OUTPUT_PUSH)
            {
                this->p_ld3 = P_IO_OBJECT;
                error = false;
            }
            break;

        default:
        case MCU_CHANNEL__COUNT:
            this->setError(MCU11_ERROR__CHANNEL_OUT_OF_RANGE, __FILENAME__, __LINE__);
            break;
    }
    return error;
}
void HAL_MCU11_revB::tick(const bool READ_INPUTS)
{  
    //Hier prüfen bevor Pointer = NULL
    const bool NO_ERROR = (!this->tickSafety());

    if(NO_ERROR)
    {
        //encoder
        u_HAL_DATA_t tempbuffer;
        memset(&tempbuffer, 0, sizeof(u_HAL_DATA_t));
        tempbuffer.encoderData.stateA = digitalRead(this->PIN.ENCODER_A);
        tempbuffer.encoderData.stateB = digitalRead(this->PIN.ENCODER_B);
        tempbuffer.encoderData.stateZ = digitalRead(this->PIN.ENCODER_BUTTON);
        tempbuffer.encoderData.countDelta = mcu11PcntEncoder_getCountDelta();
        this->p_encoder->setHalData(&tempbuffer);
        //p_oen schreiben       
        if(this->p_oen->newDataAvailable())
        {         
            const bool OEN_STATE = this->p_oen->getHalData().digitalIoData.state;
            this->oenLog.commandedState = OEN_STATE;
            //HIGH = OEN aktiv
            if(OEN_STATE > 0)
            {
                digitalWrite(this->PIN.OEN, HIGH);
            }
            else
            {
                digitalWrite(this->PIN.OEN, LOW);
            }
        }
        this->tickOenLog();
        //BUZZER
        if(this->p_buzzer->newDataAvailable())
        {
            const u_HAL_DATA_t BUZZER_DATA = this->p_buzzer->getHalData();
            mcu11Buzzer_write((uint8_t)BUZZER_DATA.analogIoData.value, BUZZER_DATA.analogIoData.frequency_hz);
        }
        //p_ld1
        if(this->p_ld1->newDataAvailable())
        {
            analogWrite(this->PIN.LD1, this->p_ld1->getHalData().analogIoData.value);
        }
        //LD_COMMUNACTION_STATE
        if(this->p_ld2->newDataAvailable())
        {
            analogWrite(this->PIN.LD2, this->p_ld2->getHalData().analogIoData.value);
        }
        //p_ld3
        if(this->p_ld3->newDataAvailable())
        {
            analogWrite(this->PIN.LD3, this->p_ld3->getHalData().analogIoData.value);
        } 
        intEventCounter.setCount(*p_intEventCountMcuRevB);
        //!Super schrott fix, geht aber nicht anders
        //Problemstellung: Interruptpins der PCF sind mitinander verbunden daher kommt es manchmal zu einem Fehlerzustand auf den PCF und die INT leitung bleibt dann low
        //Damit die INT leitung wieder freigegeben wird, muss eine I2C kommunikation stattdinden
        const bool INT_LINE_GOT_STUCK_LOW_DUE_TO_PCF_ERROR = (digitalRead(this->PIN.INT)== LOW);
        if(INT_LINE_GOT_STUCK_LOW_DUE_TO_PCF_ERROR)
        {
            INT_ISR_MCU_REV_B();
        }      
    }    
}
/**
 * @brief  Liefert das IO-Objekt eines MCU-Kanals fuer Diagnose und IO-Abfrage.
 * @param  CHANNEL_INDEX  Kanal nach MCU_CHANNEL__*.
 * @return IO-Objekt, nullptr fuer unbelegte oder interne Kanaele.
 */
IO_Interface* HAL_MCU11_revB::getChannelObject(const uint8_t CHANNEL_INDEX)
{
    IO_Interface* p_ioObject = nullptr;

    switch(CHANNEL_INDEX)
    {
        case MCU_CHANNEL__ENCODER:  p_ioObject = this->p_encoder;   break;
        case MCU_CHANNEL__BUZZER:   p_ioObject = this->p_buzzer;    break;
        case MCU_CHANNEL__OEN:      p_ioObject = this->p_oen;       break;
        case MCU_CHANNEL__INT_COUNTER: p_ioObject = &intEventCounter; break;
        case MCU_CHANNEL__LD1:      p_ioObject = this->p_ld1;       break;
        case MCU_CHANNEL__LD2:      p_ioObject = this->p_ld2;       break;
        case MCU_CHANNEL__LD3:      p_ioObject = this->p_ld3;       break;
        default:
            //INT-Pegel ist nur Millisekunden aktiv, kein IO-Objekt
        break;
    }
    return p_ioObject;
}
void HAL_MCU11_revB::controlCommand(const e_EC_COMMAND_t COMMAND)
{
    switch (COMMAND)
    {       
        default:
            this->printLog("COMMAND NOT AVAILABLE", __FILENAME__, __LINE__);
            break;
    }
}
bool HAL_MCU11_revB::tickSafety()
{
    bool errorDetected = false;
    
    if(this->p_buzzer == nullptr)
    {
        errorDetected = true;
    }
    else if(this->p_encoder == nullptr)
    {
        errorDetected = true;
    }
    else if(this->p_ld1 == nullptr)
    {
        errorDetected = true;
    }
    else if(this->p_ld2 == nullptr)
    {
        errorDetected = true;
    }
    else if(this->p_ld3 == nullptr)
    {
        errorDetected = true;
    }
    else if(this->p_oen == nullptr)
    {
        errorDetected = true;
    }
    else if(p_intEventCountMcuRevB == nullptr)
    {
        errorDetected = true;
    }
    else
    {
        errorDetected = false;
    }

    return errorDetected;
}
/**
 * @brief Loggt Sollzustand und Pinpegel von OEN bei jeder Aenderung.
 * Der Pin wird zurueckgelesen, damit auch Aenderungen ausserhalb der BPLC sichtbar werden.
 */
void HAL_MCU11_revB::tickOenLog()
{
    const int  PIN_LEVEL            = digitalRead(this->PIN.OEN);
    //HIGH = OEN aktiv
    const bool PIN_ACTIVE           = (HIGH == PIN_LEVEL);
    const bool STATE_CHANGED        = (this->oenLog.commandedState != this->oenLog.loggedState);
    const bool PIN_LEVEL_CHANGED    = (this->oenLog.loggedPinLevel != PIN_LEVEL);
    const bool LOG_REQUIRED         = ((!this->oenLog.isInitialized) || STATE_CHANGED || PIN_LEVEL_CHANGED);

    if(LOG_REQUIRED)
    {
        const bool  PIN_MISMATCH    = (this->oenLog.commandedState != PIN_ACTIVE);
        String      logText         = "OEN SOLL: " + String(this->oenLog.commandedState ? "ON" : "OFF")
                                    + ", PIN: "     + String((HIGH == PIN_LEVEL) ? "HIGH" : "LOW")
                                    + " -> OEN "    + String(PIN_ACTIVE ? "AKTIV" : "INAKTIV");
        if(PIN_MISMATCH)
        {
            logText += " !!! PIN WEICHT VON SOLL AB";
        }
        else
        {
            //Pin entspricht Sollzustand, kein Zusatz
        }
        this->printLog(logText, __FILENAME__, __LINE__);

        this->oenLog.loggedState    = this->oenLog.commandedState;
        this->oenLog.loggedPinLevel = PIN_LEVEL;
        this->oenLog.isInitialized  = true;
    }
    else
    {
        //Keine Aenderung, nichts loggen
    }
}