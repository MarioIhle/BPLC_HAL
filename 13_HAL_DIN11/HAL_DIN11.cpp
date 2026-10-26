#include "HAL_DIN11.h"

HAL_DIN11::HAL_DIN11()
{
    this->readErrorCount = 0;
    for(uint8_t channelIndex = 0; channelIndex < DIN11_CHANNEL_COUNT; channelIndex++)
    {
        quadratureDecoder_reset(&this->arrEncoderDecoder[channelIndex]);
    }
}
bool HAL_DIN11::init(const e_EC_ADDR_t ADDR)
{ 
    this->bplcAddress = ADDR;

    if(ADDR < DIN11_ADDRESS_COUNT)
    {
        this->i2cAddress = DIN11_I2C_ADDRESSES[ADDR];             
    }
    else
    {
        this->setError(DIN11_ERROR__I2C_ADDRESS_OUT_OF_RANGE, __FILENAME__, __LINE__);
    } 

    for(uint8_t CH =0; CH < DIN11_CHANNEL_COUNT; CH++)
    {
    }       

    //I2C verbindung prüfen
    if(!I2C_check::begin(this->i2cAddress))
    {
        this->setError(DIN11_ERROR__I2C_CONNECTION_FAILED, __FILENAME__, __LINE__);     
    }

    //Applikationsparameter initialisieren
    if(this->noErrorSet())
    {   
        PCF.setAddress(this->i2cAddress);   
        PCF.begin();      
        this->printLog("DIN11revA CARD (" + String(this->bplcAddress + 1 )  + ") INIT SUCCESSFUL", __FILENAME__, __LINE__);      
    }    
    else
    {
        this->printLog("DIN11revA CARD (" + String(this->bplcAddress + 1 )  + ") INIT FAILED", __FILENAME__, __LINE__);
    }

    return this->noErrorSet();
}
bool HAL_DIN11::mapObjectToChannel(IO_Interface* P_IO_OBJECT, const e_EC_CHANNEL_t CHANNEL)
{
    bool error = true;

    const uint8_t OBJECT_INSTANCE = (uint8_t)CHANNEL - 1;

    if(P_IO_OBJECT == nullptr)
    {
        this->setError(DIN11_ERROR__IO_OBJECT_NOT_SUITABLE, __FILENAME__, __LINE__);
    }
    else if(CHANNEL < EC_CHANNEL_1 || CHANNEL > DIN11_CHANNEL_COUNT)
    {
        this->setError(DIN11_ERROR__CHANNEL_OUT_OF_RANGE, __FILENAME__, __LINE__);
    }
    else if(!this->channels.isChannelFree((uint8_t)CHANNEL, DIN11_CHANNEL_COUNT) && CHANNEL == DIN11_CHANNEL_COUNT)
    {
        this->setError(DIN11_ERROR__ALL_CHANNELS_ALREADY_IN_USE, __FILENAME__, __LINE__);
    }
    else if(!this->channels.isChannelFree((uint8_t)CHANNEL, DIN11_CHANNEL_COUNT))
    {
        this->setError(DIN11_ERROR__CHANNEL_ALREADY_IN_USE, __FILENAME__, __LINE__);       
    }
    else
    {
        switch (P_IO_OBJECT->getIoType())
        {                    
            case IO_TYPE__DIGITAL_INPUT:
            case IO_TYPE__RPM_SENS:
            case IO_TYPE__DIGITAL_COUNTER:
                this->channels.set(OBJECT_INSTANCE, P_IO_OBJECT);
                error = false;
                break;

            case IO_TYPE__HMI_ENCODER:
            case IO_TYPE__POSITION_ENCODER:
                //3 pinPorts belegen mit gleichen objekt
                if((OBJECT_INSTANCE + 2 >= DIN11_CHANNEL_COUNT)
                || this->channels.get(OBJECT_INSTANCE + 1) != nullptr
                || this->channels.get(OBJECT_INSTANCE + 2) != nullptr)
                {
                    this->setError(DIN11_ERROR__CHANNEL_ALREADY_IN_USE, __FILENAME__, __LINE__);
                }
                else
                {
                    this->channels.set(OBJECT_INSTANCE, P_IO_OBJECT);      //A
                    this->channels.set(OBJECT_INSTANCE + 1, P_IO_OBJECT);  //B
                    this->channels.set(OBJECT_INSTANCE + 2, P_IO_OBJECT);  //Z
                    error = false;
                }
                break;

            default:
            case IO_TYPE__NOT_DEFINED:
                this->setError(DIN11_ERROR__IO_OBJECT_NOT_SUITABLE, __FILENAME__, __LINE__);
                break;               
        }
    }
    return error;
}
void HAL_DIN11::tick(const bool READ_INPUTS)
{
    //Hal ticken
    //Das Lesen ersetzt den Heartbeat, ein zusaetzlicher Verbindungstest wuerde nur Buszeit kosten
    bool areInputsRead = false;
    const bool NO_ERROR_SET = this->noErrorSet();
    if(NO_ERROR_SET)
    {
        areInputsRead = this->tickReadInputs();
    }
    else
    {
        //Karte im Fehlerzustand, nicht lesen
    }

    if(areInputsRead)
    {
        for(uint8_t CH = 0; CH < DIN11_CHANNEL_COUNT; CH++)
        {      
            if(this->channels.get(CH) != nullptr)
            {
                u_HAL_DATA_t tempBuffer;                

                switch (this->channels.get(CH)->getIoType())
                {                    
                    case IO_TYPE__DIGITAL_INPUT:
                    case IO_TYPE__RPM_SENS:
                    case IO_TYPE__DIGITAL_COUNTER:
                        tempBuffer.digitalIoData.state = !PCF.read(this->PIN[CH]);         //pinstates bitweise aus Datenpaket filtern
                        this->channels.get(CH)->setHalData(&tempBuffer);
                        if(this->debugOutputEnabled)
                        {
                            this->printExtensionCardDebugOutput("DIN11", String(this->bplcAddress), String(CH), String(tempBuffer.digitalIoData.state));
                        }
                    break;

                    case IO_TYPE__HMI_ENCODER:
                    case IO_TYPE__POSITION_ENCODER:
                    {
                        memset(&tempBuffer, 0, sizeof(u_HAL_DATA_t));
                        tempBuffer.encoderData.stateA  = !PCF.read(this->PIN[CH]);          //pinstates bitweise aus Datenpaket filtern
                        tempBuffer.encoderData.stateB  = !PCF.read(this->PIN[CH + 1]);      //pinstates bitweise aus Datenpaket filtern
                        tempBuffer.encoderData.stateZ  = !PCF.read(this->PIN[CH + 2]);      //pinstates bitweise aus Datenpaket filtern
                        //Quadratur auf den Rohpegeln auswerten, eine Entprellung wuerde bei hoher Drehzahl Schritte verschlucken
                        const sQuadratureStep_t STEP = quadratureDecoder_update(&this->arrEncoderDecoder[CH], tempBuffer.encoderData.stateA, tempBuffer.encoderData.stateB);
                        tempBuffer.encoderData.countDelta = STEP.countDelta;
                        tempBuffer.encoderData.stepLost   = STEP.stepLost;
                        this->channels.get(CH)->setHalData(&tempBuffer);
                        CH += 2;//Nach break CH++ = CH3, //Sonst wird encoder 3x gelesen...
                    }
                    break;

                    default:
                    case IO_TYPE__NOT_DEFINED:
                        this->setError(DIN11_ERROR__IO_OBJECT_NOT_SUITABLE, __FILENAME__, __LINE__);
                    break;               
                }
            }                                              
        }                   
    }
}
void HAL_DIN11::controlCommand(const e_EC_COMMAND_t COMMAND)
{
    switch (COMMAND)
    {       
        default:
            this->printLog("COMMAND NOT AVAILABLE", __FILENAME__, __LINE__);
            this->bplcAddress;
        break;

        case EC_COMMAND__ENABLE_DEBUG_OUTPUT: 
            this->debugOutputEnabled = true;
            this->printLog("DEBUG OUTPUT ENABLED", __FILENAME__, __LINE__);
        break;

        case EC_COMMAND__DISABLE_ERROR_DETECTION:
            this->printLog("ERROR DETECTION DISABLED", __FILENAME__, __LINE__);
            this->disableErrordetection(__FILENAME__, __LINE__);
        break;
    }
}
/**
 * @brief Liest alle Pins des PCF und ueberwacht dabei die I2C Verbindung.
 * Erst nach DIN11_MAX_READ_ERRORS_3 aufeinanderfolgenden Fehlern wird ein Verbindungsfehler gesetzt,
 * einzelne Stoerungen auf dem Bus fuehren damit nicht zum Abschalten der Karte.
 * @return true, wenn neue Pinzustaende gelesen wurden
 */
bool HAL_DIN11::tickReadInputs()
{
    this->PCF.read8();
    const bool IS_READ_OK = (PCF8574_OK == this->PCF.lastError());

    if(IS_READ_OK)
    {
        this->readErrorCount = 0;
    }
    else
    {
        this->readErrorCount++;

        const bool CONNECTION_LOST = (DIN11_MAX_READ_ERRORS_3 <= this->readErrorCount);
        if(CONNECTION_LOST)
        {
            this->setError(DIN11_ERROR__I2C_CONNECTION_FAILED, __FILENAME__, __LINE__);
        }
        else
        {
            //Einzelner Lesefehler, Zustaende bleiben bis zur naechsten Abtastung erhalten
        }
    }

    return IS_READ_OK;
}