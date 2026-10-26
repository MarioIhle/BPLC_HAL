#include "HAL_MCU11.h"

HAL_MCU11_revA::HAL_MCU11_revA()
{}
bool HAL_MCU11_revA::init(const e_EC_ADDR_t ADDR)
{
    //Alles Initialisieren
    this->p_buzzer  = nullptr;
    this->p_encoder = nullptr;
    this->p_ld1     = nullptr;
    this->p_ld2     = nullptr;
    this->p_ld3     = nullptr;
    this->p_oen     = nullptr;
     
    //encoder, A/B werden vom PCNT in Hardware gezaehlt
    pinMode(this->PIN.ENCODER_A, INPUT);
    pinMode(this->PIN.ENCODER_B, INPUT);
    pinMode(this->PIN.ENCODER_BUTTON, INPUT);
    if(!mcu11PcntEncoder_begin(this->PIN.ENCODER_A, this->PIN.ENCODER_B))
    {
        this->printLog("ONBOARD ENCODER PCNT INIT FAILED", __FILENAME__, __LINE__);
    }
    else
    {
        //PCNT bereit
    }
    //p_ld1-3
    pinMode(this->PIN.LD1, OUTPUT);
    pinMode(this->PIN.LD2, OUTPUT);
    pinMode(this->PIN.LD3, OUTPUT);    
    //P_BUZZER
    pinMode(this->PIN.BUZZER, OUTPUT);
    //p_oen
    pinMode(this->PIN.OEN, OUTPUT);
    //INT Leitung der Erweiterungskarten
    intLine_begin(this->PIN.INT);
    //Serielle Schnittstellen
    Serial.begin(this->baudrate.USB);       //USB
    Serial1.begin(this->baudrate.RS232, SERIAL_8N1, 32, 33);
    Serial2.begin(this->baudrate.RS485);    //RS485
    //I2C
    Wire.begin();

    this->printLog("MCU11revA INIT SUCCESSFUL", __FILENAME__, __LINE__);  
    return true;
}
bool HAL_MCU11_revA::mapObjectToChannel(IO_Interface* P_IO_OBJECT, const e_EC_CHANNEL_t CHANNEL)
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
void HAL_MCU11_revA::tick(const bool READ_INPUTS)
{  
    const bool NO_ERROR = (!this->tickSafety());
    
    if(NO_ERROR)
    {
        //encoder
        u_HAL_DATA_t encoderInput;
        memset(&encoderInput, 0, sizeof(u_HAL_DATA_t));
        encoderInput.encoderData.stateA     = digitalRead(this->PIN.ENCODER_A);
        encoderInput.encoderData.stateB     = digitalRead(this->PIN.ENCODER_B);
        encoderInput.encoderData.stateZ     = digitalRead(this->PIN.ENCODER_BUTTON);
        encoderInput.encoderData.countDelta = mcu11PcntEncoder_getCountDelta();
        this->p_encoder->setHalData(&encoderInput);
        //p_oen schreiben
        if(this->p_oen->newDataAvailable())
        {
            digitalWrite(this->PIN.OEN, this->p_oen->getHalData().digitalIoData.state);
        }
        //BUZZER
        if(this->p_buzzer->newDataAvailable())
        {
            analogWrite(this->PIN.BUZZER, this->p_buzzer->getHalData().analogIoData.value);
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
    }
}
void HAL_MCU11_revA::controlCommand(const e_EC_COMMAND_t COMMAND)
{
    switch (COMMAND)
    {       
        default:
            this->printLog("COMMAND NOT AVAILABLE", __FILENAME__, __LINE__);
            break;
    }
}
bool HAL_MCU11_revA::tickSafety()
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
    else
    {
        errorDetected = false;
    }
    
    return errorDetected;
}