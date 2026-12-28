/**
 * @file    HAL_VIRTUAL.cpp
 * @brief   Virtuelle Erweiterungskarte: meldet Ausgaenge an den PC und versorgt Eingaenge mit
 *          den vom PC gesetzten Werten. Wird in der Simulation statt der echten Karte angelegt.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "HAL_VIRTUAL.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define ENCODER_CHANNELS_3          3u      ///< Encoder belegt A, B und Taster auf drei Kanaelen
#define ENCODER_OFFSET_B_1          1u
#define ENCODER_OFFSET_Z_2          2u

/** Kanalanzahl je Kartentyp wie auf der echten Hardware, Reihenfolge wie eVirtualEcCard_t */
static const uint8_t arrCardChannelCount[VIRTUAL_EC_CARD_COUNT] =
{
    8u,     //DIN11
    4u,     //AIN11
    8u,     //DO11
    3u,     //REL11
    1u,     //MOT11
    4u,     //TMP11
    8u,     //PPO11
    8u,     //NANO11
};

HAL_VIRTUAL* HAL_VIRTUAL::p_firstCard = nullptr;

static String this_getIoTypeName(const e_IO_TYPE_t IO_TYPE);
static bool   this_isEncoder(const e_IO_TYPE_t IO_TYPE);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
HAL_VIRTUAL::HAL_VIRTUAL(const eVirtualEcCard_t CARD)
{
    this->card = CARD;
    for(uint8_t channelIndex = 0; channelIndex < VIRTUAL_EC_CHANNEL_COUNT_8; channelIndex++)
    {
        this->outputs.lastValue[channelIndex]   = 0;
        this->outputs.isReported[channelIndex]  = false;
        this->pulses.lastTick_us[channelIndex]  = 0;
    }
    //Neue Karte vorne einhaengen, Karten werden im Betrieb nicht geloescht
    this->p_nextCard        = HAL_VIRTUAL::p_firstCard;
    HAL_VIRTUAL::p_firstCard = this;
}

/**
 * @brief  Immer erfolgreich, es gibt keine Hardware zu pruefen.
 * @param  ADDR  Kartenadresse.
 * @return TRUE.
 */
bool HAL_VIRTUAL::init(const e_EC_ADDR_t ADDR)
{
    this->bplcAddress = ADDR;
    this->sendLine("#VEC CARD " + String(virtualEcLogic_getCardName(this->card)) + " " + String(this->getAddressNumber()));
    return true;
}

/**
 * @brief  Ordnet ein IO-Objekt einem Kanal zu. Grenzen wie auf der echten Karte.
 * @param  P_IO_OBJECT  IO-Objekt.
 * @param  CHANNEL      Kanal ab 1.
 * @return TRUE bei Fehler (Konvention der anderen HAL-Module).
 */
bool HAL_VIRTUAL::mapObjectToChannel(IO_Interface* P_IO_OBJECT, const e_EC_CHANNEL_t CHANNEL)
{
    bool isError = true;
    const uint8_t CHANNEL_COUNT = this->getCardChannelCount();

    if(nullptr == P_IO_OBJECT)
    {
        this->setError(VEC_ERROR__CHANNEL_NOT_MAPPABLE, __FILENAME__, __LINE__);
    }
    else
    {
        const bool    IS_ENCODER        = this_isEncoder(P_IO_OBJECT->getIoType());
        const uint8_t CHANNELS_NEEDED   = IS_ENCODER ? (uint8_t)ENCODER_CHANNELS_3 : (uint8_t)1u;
        const uint8_t LAST_CHANNEL      = (uint8_t)((uint8_t)CHANNEL + CHANNELS_NEEDED - 1u);
        bool          isFree            = this->channels.isChannelInRange(LAST_CHANNEL, CHANNEL_COUNT);

        if(isFree)
        {
            for(uint8_t channelNumber = (uint8_t)CHANNEL; channelNumber <= LAST_CHANNEL; channelNumber++)
            {
                isFree = (isFree && this->channels.isChannelFree(channelNumber, CHANNEL_COUNT));
            }
        }
        else
        {
            //Kanal ausserhalb der Karte
        }

        if(isFree)
        {
            for(uint8_t channelNumber = (uint8_t)CHANNEL; channelNumber <= LAST_CHANNEL; channelNumber++)
            {
                this->channels.set((uint8_t)(channelNumber - 1u), P_IO_OBJECT);
                this->pulses.lastTick_us[channelNumber - 1u] = (uint32_t)micros();
            }
            this->sendLine(this->getChannelPrefix("MAP", (uint8_t)(CHANNEL - 1)) + " " + this_getIoTypeName(P_IO_OBJECT->getIoType()));
            isError = false;
        }
        else
        {
            this->sendLine(this->getChannelPrefix("MAP", (uint8_t)(CHANNEL - 1)) + " FAILED");
            this->setError(VEC_ERROR__CHANNEL_NOT_MAPPABLE, __FILENAME__, __LINE__);
        }
    }
    return isError;
}

/**
 * @brief  Bedient alle Kanaele. READ_INPUTS wird nicht ausgewertet, Eingaenge werden immer versorgt.
 * @param  READ_INPUTS  Unbenutzt.
 */
void HAL_VIRTUAL::tick(const bool READ_INPUTS)
{
    (void)READ_INPUTS;

    uint8_t channelIndex = 0;
    while(VIRTUAL_EC_CHANNEL_COUNT_8 > channelIndex)
    {
        IO_Interface* const P_IO_OBJECT = this->channels.get(channelIndex);

        if(nullptr != P_IO_OBJECT)
        {
            switch(P_IO_OBJECT->getIoType())
            {
                case IO_TYPE__OUTPUT_PULL:
                case IO_TYPE__OUTPUT_PUSH:
                case IO_TYPE__OUTPUT_PUSH_PULL:
                case IO_TYPE__OUTPUT_PUSH_PULL_INVERT:
                case IO_TYPE__SERVO:
                case IO_TYPE__DC_DRIVE:
                    this->tickOutput(channelIndex, P_IO_OBJECT);
                    channelIndex++;
                break;

                case IO_TYPE__DIGITAL_COUNTER:
                case IO_TYPE__RPM_SENS:
                    this->tickPulses(channelIndex, P_IO_OBJECT);
                    channelIndex++;
                break;

                case IO_TYPE__HMI_ENCODER:
                case IO_TYPE__POSITION_ENCODER:
                    this->tickEncoder(channelIndex, P_IO_OBJECT);
                    channelIndex = (uint8_t)(channelIndex + ENCODER_CHANNELS_3);
                break;

                default:
                    this->tickInput(channelIndex, P_IO_OBJECT);
                    channelIndex++;
                break;
            }
        }
        else
        {
            channelIndex++;
        }
    }
}

void HAL_VIRTUAL::controlCommand(const e_EC_COMMAND_t COMMAND)
{
    switch(COMMAND)
    {
        case EC_COMMAND__ENABLE_DEBUG_OUTPUT:
            this->debugOutputEnabled = true;
        break;

        case EC_COMMAND__DISABLE_ERROR_DETECTION:
            this->disableErrordetection(__FILENAME__, __LINE__);
        break;

        default:
            //Selbsttest und MOT11-Stromabgleich haben virtuell keine Wirkung
            this->sendLine("#VEC CMD " + String((uint8_t)COMMAND) + " IGNORED");
        break;
    }
}

void HAL_VIRTUAL::handleCommandLine(const String LINE)
{
    sVirtualEcCommandResult_t result;
    virtualEcLogic_parseLine(LINE.c_str(), &result);

    switch(result.command)
    {
        case VIRTUAL_EC_COMMAND_SET_INPUT:
        case VIRTUAL_EC_COMMAND_SET_FREQ:
            Serial.println("#VEC OK " + LINE);
        break;

        case VIRTUAL_EC_COMMAND_DUMP:
        {
            HAL_VIRTUAL* p_card = HAL_VIRTUAL::p_firstCard;
            while(nullptr != p_card)
            {
                p_card->dumpChannels();
                p_card = p_card->p_nextCard;
            }
            Serial.println("#VEC OK DUMP");
        }
        break;

        default:
            Serial.println("#VEC ERR " + LINE);
        break;
    }
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Holt den Ausgangswert vom IO-Objekt und meldet ihn, wenn er sich geaendert hat.
 *         newDataAvailable() wird in jedem Aufruf benoetigt, da Blinken und Dimmen darin laufen.
 */
void HAL_VIRTUAL::tickOutput(const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT)
{
    if(P_IO_OBJECT->newDataAvailable())
    {
        const u_HAL_DATA_t DATA     = P_IO_OBJECT->getHalData();
        const bool         IS_DRIVE = (IO_TYPE__DC_DRIVE == P_IO_OBJECT->getIoType());
        uint32_t           value    = DATA.analogIoData.value;
        String             text     = String(value);

        if(IS_DRIVE)
        {
            value = (((uint32_t)DATA.dcDriveData.speed) << 8) | (uint32_t)DATA.dcDriveData.direction;
            text  = String(DATA.dcDriveData.speed) + " " + String((uint8_t)DATA.dcDriveData.direction);
        }
        else
        {
            //Schalt-, Dimm- und Servoausgaenge liefern den Wert in analogIoData
        }

        const bool IS_CHANGED = ((!this->outputs.isReported[CHANNEL_INDEX]) || (value != this->outputs.lastValue[CHANNEL_INDEX]));
        if(IS_CHANGED)
        {
            this->outputs.lastValue[CHANNEL_INDEX]  = value;
            this->outputs.isReported[CHANNEL_INDEX] = true;
            this->sendLine(this->getChannelPrefix("OUT", CHANNEL_INDEX) + " " + text);
        }
        else
        {
            //Gleicher Wert, keine Meldung
        }
    }
    else
    {
        //Keine neuen Ausgangsdaten
    }
}

/**
 * @brief  Versorgt Digital-, Analog- und Temperatureingaenge mit dem gesetzten Wert.
 *         Analog und Temperatur wie auf der echten Karte nur auf Anforderung des Objekts.
 */
void HAL_VIRTUAL::tickInput(const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT)
{
    const e_IO_TYPE_t IO_TYPE        = P_IO_OBJECT->getIoType();
    const bool        IS_TEMPERATURE = ((IO_TYPE__PT100 == IO_TYPE) || (IO_TYPE__PT1000 == IO_TYPE) || (IO_TYPE__PTC == IO_TYPE));
    const float       VALUE          = virtualEcLogic_getInput(this->card, this->getAddressNumber(), (uint8_t)(CHANNEL_INDEX + 1u), IS_TEMPERATURE);
    u_HAL_DATA_t      data;
    memset(&data, 0, sizeof(data));

    if(IO_TYPE__DIGITAL_INPUT == IO_TYPE)
    {
        data.digitalIoData.state = (0.0f != VALUE);
        P_IO_OBJECT->setHalData(&data);
    }
    else if(IS_TEMPERATURE)
    {
        if(P_IO_OBJECT->newDataAvailable())
        {
            data.tempSensData.temperatur = VALUE;
            P_IO_OBJECT->setHalData(&data);
        }
        else
        {
            //Abtastzeit des Fuehlers noch nicht abgelaufen
        }
    }
    else if(IO_TYPE__ANALOG_INPUT == IO_TYPE)
    {
        if(P_IO_OBJECT->newDataAvailable())
        {
            const bool IS_NEGATIVE = (0.0f > VALUE);
            data.analogIoData.value = IS_NEGATIVE ? 0u : (uint32_t)VALUE;
            P_IO_OBJECT->setHalData(&data);
        }
        else
        {
            //Abtastzeit des Eingangs noch nicht abgelaufen
        }
    }
    else
    {
        //Unbekannter Eingangstyp, nicht versorgt
    }
}

/**
 * @brief  Erzeugt fuer Zaehler und Drehzahl die Flanken passend zur eingestellten Frequenz.
 *         newDataAvailable() wird bewusst nicht aufgerufen, da der Zaehler darin selbst hochzaehlt.
 */
void HAL_VIRTUAL::tickPulses(const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT)
{
    const uint32_t NOW_US     = (uint32_t)micros();
    const uint32_t ELAPSED_US = (NOW_US - this->pulses.lastTick_us[CHANNEL_INDEX]);
    this->pulses.lastTick_us[CHANNEL_INDEX] = NOW_US;

    const uint32_t PULSE_COUNT = virtualEcLogic_getPulses(this->card, this->getAddressNumber(), (uint8_t)(CHANNEL_INDEX + 1u), ELAPSED_US);
    u_HAL_DATA_t   data;
    memset(&data, 0, sizeof(data));

    for(uint32_t pulseIndex = 0; pulseIndex < PULSE_COUNT; pulseIndex++)
    {
        data.digitalIoData.state = true;
        P_IO_OBJECT->setHalData(&data);
        data.digitalIoData.state = false;
        P_IO_OBJECT->setHalData(&data);
    }
}

/**
 * @brief  Bildet die Encoderdaten aus den Eingaengen Kanal (A), Kanal + 1 (B) und Kanal + 2 (Taster).
 */
void HAL_VIRTUAL::tickEncoder(const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT)
{
    const uint8_t ADDRESS     = this->getAddressNumber();
    const uint8_t CHANNEL_A   = (uint8_t)(CHANNEL_INDEX + 1u);
    u_HAL_DATA_t  data;
    memset(&data, 0, sizeof(data));

    data.encoderData.stateA = (0.0f != virtualEcLogic_getInput(this->card, ADDRESS, CHANNEL_A, false));
    data.encoderData.stateB = (0.0f != virtualEcLogic_getInput(this->card, ADDRESS, (uint8_t)(CHANNEL_A + ENCODER_OFFSET_B_1), false));
    data.encoderData.stateZ = (0.0f != virtualEcLogic_getInput(this->card, ADDRESS, (uint8_t)(CHANNEL_A + ENCODER_OFFSET_Z_2), false));
    data.encoderData.countDelta = quadratureDecoder_update(&this->arrDecoder[CHANNEL_INDEX], data.encoderData.stateA, data.encoderData.stateB).countDelta;
    P_IO_OBJECT->setHalData(&data);
}

/**
 * @brief  Meldet alle zugeordneten Kanaele mit Typ und aktuellem Wert.
 */
void HAL_VIRTUAL::dumpChannels()
{
    for(uint8_t channelIndex = 0; channelIndex < VIRTUAL_EC_CHANNEL_COUNT_8; channelIndex++)
    {
        IO_Interface* const P_IO_OBJECT = this->channels.get(channelIndex);

        if(nullptr != P_IO_OBJECT)
        {
            const e_IO_TYPE_t IO_TYPE        = P_IO_OBJECT->getIoType();
            const bool        IS_TEMPERATURE = ((IO_TYPE__PT100 == IO_TYPE) || (IO_TYPE__PT1000 == IO_TYPE) || (IO_TYPE__PTC == IO_TYPE));
            const bool        IS_OUTPUT      = ((IO_TYPE__OUTPUT_PULL == IO_TYPE) || (IO_TYPE__OUTPUT_PUSH == IO_TYPE)
                                             || (IO_TYPE__OUTPUT_PUSH_PULL == IO_TYPE) || (IO_TYPE__OUTPUT_PUSH_PULL_INVERT == IO_TYPE)
                                             || (IO_TYPE__SERVO == IO_TYPE) || (IO_TYPE__DC_DRIVE == IO_TYPE));
            String            valueText      = "";

            if(IS_OUTPUT)
            {
                valueText = String(this->outputs.lastValue[channelIndex]);
            }
            else
            {
                valueText = String(virtualEcLogic_getInput(this->card, this->getAddressNumber(), (uint8_t)(channelIndex + 1u), IS_TEMPERATURE), 2);
            }
            this->sendLine(this->getChannelPrefix("CH", channelIndex) + " " + this_getIoTypeName(IO_TYPE) + " " + valueText);
        }
        else
        {
            //Kanal nicht belegt
        }
    }
}

/**
 * @brief  Sendet eine Zeile in einem Aufruf, damit sie nicht mit Ausgaben anderer Tasks vermischt wird.
 */
void HAL_VIRTUAL::sendLine(const String TEXT)
{
    Serial.print(TEXT + "\r\n");
}

/**
 * @brief  Liefert "#VEC <Art> <Karte> <Adr> <Kanal>" mit Kanal ab 1.
 */
String HAL_VIRTUAL::getChannelPrefix(const String KIND, const uint8_t CHANNEL_INDEX)
{
    return ("#VEC " + KIND + " " + String(virtualEcLogic_getCardName(this->card)) + " "
            + String(this->getAddressNumber()) + " " + String(CHANNEL_INDEX + 1u));
}

/**
 * @brief  Kanalanzahl der echten Karte.
 */
uint8_t HAL_VIRTUAL::getCardChannelCount()
{
    uint8_t channelCount = 0;

    if(VIRTUAL_EC_CARD_COUNT > this->card)
    {
        channelCount = arrCardChannelCount[this->card];
    }
    else
    {
        //Unbekannter Kartentyp, kein Kanal zuordenbar
    }
    return channelCount;
}

/**
 * @brief  Kartenadresse ab 1, wie sie auch in den Projekten angegeben wird (EC_ADDR_1 = 1).
 */
uint8_t HAL_VIRTUAL::getAddressNumber()
{
    return (uint8_t)((uint8_t)this->bplcAddress + 1u);
}

/**
 * @brief  Lesbarer Name eines IO-Typs fuer die Meldungen.
 */
static String this_getIoTypeName(const e_IO_TYPE_t IO_TYPE)
{
    String name = "UNKNOWN";

    switch(IO_TYPE)
    {
        case IO_TYPE__DIGITAL_INPUT:            name = "DIGITAL_INPUT";     break;
        case IO_TYPE__DIGITAL_COUNTER:          name = "COUNTER";           break;
        case IO_TYPE__RPM_SENS:                 name = "RPM";               break;
        case IO_TYPE__HMI_ENCODER:              name = "HMI_ENCODER";       break;
        case IO_TYPE__POSITION_ENCODER:         name = "POS_ENCODER";       break;
        case IO_TYPE__ANALOG_INPUT:             name = "ANALOG_INPUT";      break;
        case IO_TYPE__OUTPUT_PULL:              name = "OUTPUT_PULL";       break;
        case IO_TYPE__OUTPUT_PUSH:              name = "OUTPUT_PUSH";       break;
        case IO_TYPE__OUTPUT_PUSH_PULL:         name = "OUTPUT_PUSH_PULL";  break;
        case IO_TYPE__OUTPUT_PUSH_PULL_INVERT:  name = "OUTPUT_INVERT";     break;
        case IO_TYPE__SERVO:                    name = "SERVO";             break;
        case IO_TYPE__DC_DRIVE:                 name = "DC_DRIVE";          break;
        case IO_TYPE__PT100:                    name = "PT100";             break;
        case IO_TYPE__PT1000:                   name = "PT1000";            break;
        case IO_TYPE__PTC:                      name = "PTC";               break;
        default:
            //Unbekannter Typ
        break;
    }
    return name;
}

/**
 * @brief  Encoder belegen drei Kanaele.
 */
static bool this_isEncoder(const e_IO_TYPE_t IO_TYPE)
{
    return ((IO_TYPE__HMI_ENCODER == IO_TYPE) || (IO_TYPE__POSITION_ENCODER == IO_TYPE));
}
