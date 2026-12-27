/**
 * @file    BPLC_ecDiagnose.cpp
 * @brief   Diagnose und IO-Abfrage des Extension Card Managers.
 *
 *          - printIoStates():   alle Kanaele aller Karten mit IO-Typ und aktuellem Wert ausgeben,
 *                               fuer den IO-Stream nur die seit der letzten Meldung geaenderten.
 *          - writeOutput():     im Diagnosemodus einen Ausgang direkt am IO-Objekt setzen.
 *          - resetAllOutputs(): alle Ausgaenge auf 0, beim Wechsel in und aus der Diagnose.
 *
 *          Ausgabeformat (eine Zeile je Kanal, Kanal ab 1):
 *          - "#IO <Karte> <Adr> <Kanal> <IO-Typ> <Wert>"   Wert bei MOT11: "<Geschwindigkeit> <Richtung> <Strom>"
 *          - "#IO <Karte> <Adr> <Kanal> FREE"
 *          - "#IOC ..." gleiche Form, nur geaenderte Kanaele (IO-Stream), ohne Abschlusszeile
 *          Werte werden nur ueber Getter gelesen, getHalData() wuerde bei Ausgaengen das Flag fuer neue
 *          Daten loeschen und damit die Ausgabe auf die Karte verhindern.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "BPLC_ecManager.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define OUTPUT_VALUE_MAX_255        255u
#define SERVO_POSITION_MAX_180      180u
#define TEMPERATURE_DECIMALS_1      1u
#define FNV_OFFSET_BASIS_32         2166136261u
#define FNV_PRIME_32                16777619u

String getEcName(e_EC_TYPE_t EC_TYPE);

static String this_getIoTypeName(const e_IO_TYPE_t IO_TYPE);
static String this_getIoValue(IO_Interface* const P_IO_OBJECT);
static bool   this_isMcuCard(const e_EC_TYPE_t CARD);
static bool   this_isOutput(const e_IO_TYPE_t IO_TYPE);
static bool   this_isEncoder(const e_IO_TYPE_t IO_TYPE);
static uint32_t this_hashText(const String& TEXT);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Meldet die Kanaele aller Karten dieses ECM.
 * @param  ONLY_CHANGES  TRUE: nur seit der letzten Meldung geaenderte Kanaele als "#IOC",
 *                       FALSE: alle Kanaele als "#IO".
 */
void BPLC_extensionCardManager::printIoStates(const bool ONLY_CHANGES)
{
    extensionCard* p_card = this->p_firstExtensionCard;

    while(nullptr != p_card)
    {
        halInterface* const P_HAL         = p_card->getHalInterface();
        uint32_t* const     P_HASHES      = p_card->getIoHashes();
        const String        CARD_TEXT     = getEcName(p_card->getCardType()) + " " + String(p_card->getAddr() + 1) + " ";
        const uint8_t       CHANNEL_COUNT = P_HAL->getChannelCount();
        IO_Interface*       p_previous    = nullptr;

        for(uint8_t channelIndex = 0; channelIndex < CHANNEL_COUNT; channelIndex++)
        {
            IO_Interface* const P_IO_OBJECT = P_HAL->getChannelObject(channelIndex);
            String              stateText   = "FREE";

            if(nullptr == P_IO_OBJECT)
            {
                //Kanal ohne IO-Objekt
            }
            else if((P_IO_OBJECT == p_previous) && this_isEncoder(P_IO_OBJECT->getIoType()))
            {
                //Encoder belegt mehrere Kanaele mit demselben Objekt, Wert nur am ersten Kanal
                stateText = "LINKED";
            }
            else
            {
                stateText = this_getIoTypeName(P_IO_OBJECT->getIoType()) + " " + this_getIoValue(P_IO_OBJECT);
            }
            p_previous = P_IO_OBJECT;

            const String   LINE_TEXT       = CARD_TEXT + String(channelIndex + 1u) + " " + stateText;
            const uint32_t HASH            = this_hashText(LINE_TEXT);
            const bool     HAS_HASH_SLOT   = (EC_IO_CHANNEL_MAX_8 > channelIndex);
            const bool     IS_CHANGED      = ((!HAS_HASH_SLOT) || (HASH != P_HASHES[channelIndex]));

            if((!ONLY_CHANGES) || IS_CHANGED)
            {
                Serial.print((ONLY_CHANGES ? "#IOC " : "#IO ") + LINE_TEXT + "\r\n");
            }
            else
            {
                //Unveraendert, im Stream nicht melden
            }
            if(HAS_HASH_SLOT)
            {
                P_HASHES[channelIndex] = HASH;
            }
            else
            {
                //Mehr Kanaele als vorgesehen, wird immer gemeldet
            }
        }
        p_card = p_card->getNext();
    }
}

eDiagnoseWriteResult_t BPLC_extensionCardManager::writeOutput(const sDiagnoseCommand_t* const CP_COMMAND)
{
    eDiagnoseWriteResult_t writeResult = DIAGNOSE_WRITE_CARD_NOT_FOUND;
    extensionCard*         p_card      = this->p_firstExtensionCard;
    extensionCard*         p_found     = nullptr;

    while((nullptr == p_found) && (nullptr != p_card))
    {
        const String CARD_NAME      = getEcName(p_card->getCardType());
        const bool   IS_NAME_MATCH  = diagnoseLogic_isCardNameMatch(CP_COMMAND->arrCardName, CARD_NAME.c_str());
        const bool   IS_ADDR_MATCH  = (CP_COMMAND->address == (uint8_t)(p_card->getAddr() + 1));

        if(IS_NAME_MATCH && IS_ADDR_MATCH)
        {
            p_found = p_card;
        }
        else
        {
            p_card = p_card->getNext();
        }
    }

    if(nullptr != p_found)
    {
        halInterface* const P_HAL         = p_found->getHalInterface();
        const uint8_t       CHANNEL_INDEX = (uint8_t)(CP_COMMAND->channel - 1u);
        IO_Interface* const P_IO_OBJECT   = (CHANNEL_INDEX < P_HAL->getChannelCount()) ? P_HAL->getChannelObject(CHANNEL_INDEX) : nullptr;

        if(this_isMcuCard(p_found->getCardType()))
        {
            //LEDs, Buzzer und OEN steuert die BPLC selbst
            writeResult = DIAGNOSE_WRITE_READ_ONLY;
        }
        else if(nullptr == P_IO_OBJECT)
        {
            writeResult = DIAGNOSE_WRITE_CHANNEL_FREE;
        }
        else if(!this_isOutput(P_IO_OBJECT->getIoType()))
        {
            writeResult = DIAGNOSE_WRITE_NOT_AN_OUTPUT;
        }
        else
        {
            const e_IO_TYPE_t IO_TYPE = P_IO_OBJECT->getIoType();

            if(IO_TYPE__SERVO == IO_TYPE)
            {
                const bool IS_IN_RANGE = (SERVO_POSITION_MAX_180 >= CP_COMMAND->value);
                if(IS_IN_RANGE)
                {
                    static_cast<servoMotor*>(P_IO_OBJECT)->setServoPosition(CP_COMMAND->value);
                    writeResult = DIAGNOSE_WRITE_OK;
                }
                else
                {
                    writeResult = DIAGNOSE_WRITE_VALUE_OUT_OF_RANGE;
                }
            }
            else if(IO_TYPE__DC_DRIVE == IO_TYPE)
            {
                const bool IS_SPEED_IN_RANGE     = (OUTPUT_VALUE_MAX_255 >= CP_COMMAND->value);
                const bool IS_DIRECTION_IN_RANGE = ((!CP_COMMAND->hasValue2) || (MOVEMENT__COUNT > CP_COMMAND->value2));
                if(IS_SPEED_IN_RANGE && IS_DIRECTION_IN_RANGE)
                {
                    dcDrive* const P_DRIVE = static_cast<dcDrive*>(P_IO_OBJECT);
                    const e_MOVEMENT_t DIRECTION = CP_COMMAND->hasValue2 ? (e_MOVEMENT_t)CP_COMMAND->value2 : P_DRIVE->getDirection();
                    P_DRIVE->setDirectionAndSpeed(DIRECTION, (uint8_t)CP_COMMAND->value);
                    writeResult = DIAGNOSE_WRITE_OK;
                }
                else
                {
                    writeResult = DIAGNOSE_WRITE_VALUE_OUT_OF_RANGE;
                }
            }
            else
            {
                const bool IS_IN_RANGE = (OUTPUT_VALUE_MAX_255 >= CP_COMMAND->value);
                if(IS_IN_RANGE)
                {
                    static_cast<output*>(P_IO_OBJECT)->forceValue((uint8_t)CP_COMMAND->value);
                    writeResult = DIAGNOSE_WRITE_OK;
                }
                else
                {
                    writeResult = DIAGNOSE_WRITE_VALUE_OUT_OF_RANGE;
                }
            }
        }
    }
    else
    {
        //Karte nicht in diesem ECM, Ergebnis bleibt DIAGNOSE_WRITE_CARD_NOT_FOUND
    }
    return writeResult;
}

void BPLC_extensionCardManager::resetAllOutputs()
{
    extensionCard* p_card = this->p_firstExtensionCard;

    while(nullptr != p_card)
    {
        if(!this_isMcuCard(p_card->getCardType()))
        {
            halInterface* const P_HAL         = p_card->getHalInterface();
            const uint8_t       CHANNEL_COUNT = P_HAL->getChannelCount();

            for(uint8_t channelIndex = 0; channelIndex < CHANNEL_COUNT; channelIndex++)
            {
                IO_Interface* const P_IO_OBJECT = P_HAL->getChannelObject(channelIndex);
                const bool          IS_OUTPUT   = ((nullptr != P_IO_OBJECT) && this_isOutput(P_IO_OBJECT->getIoType()));

                if(IS_OUTPUT)
                {
                    const e_IO_TYPE_t IO_TYPE = P_IO_OBJECT->getIoType();
                    if(IO_TYPE__DC_DRIVE == IO_TYPE)
                    {
                        static_cast<dcDrive*>(P_IO_OBJECT)->setDirectionAndSpeed(MOVEMENT__IDLE, 0);
                    }
                    else if(IO_TYPE__SERVO == IO_TYPE)
                    {
                        //Servo behaelt seine Position, ein Sprung auf 0 Grad koennte die Mechanik belasten
                    }
                    else
                    {
                        static_cast<output*>(P_IO_OBJECT)->forceValue(0);
                    }
                }
                else
                {
                    //Eingang oder freier Kanal
                }
            }
        }
        else
        {
            //MCU11-Kanaele steuert die BPLC selbst
        }
        p_card = p_card->getNext();
    }
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Lesbarer Name eines IO-Typs, gleiche Namen wie bei den virtuellen Karten.
 * @param  IO_TYPE  IO-Typ.
 * @return Name, "UNKNOWN" bei unbekanntem Typ.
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
 * @brief  Aktueller Wert eines IO-Objekts ohne Nebenwirkung auf die Kartenausgabe.
 * @param  P_IO_OBJECT  IO-Objekt.
 * @return Wert als Text.
 */
static String this_getIoValue(IO_Interface* const P_IO_OBJECT)
{
    String valueText = "0";

    switch(P_IO_OBJECT->getIoType())
    {
        case IO_TYPE__DIGITAL_INPUT:
            valueText = String(static_cast<digitalInput*>(P_IO_OBJECT)->getState() ? 1 : 0);
        break;

        case IO_TYPE__DIGITAL_COUNTER:
            valueText = String((unsigned long)static_cast<counter*>(P_IO_OBJECT)->getCount());
        break;

        case IO_TYPE__ANALOG_INPUT:
            valueText = String(static_cast<analogInput*>(P_IO_OBJECT)->getValue());
        break;

        case IO_TYPE__PT100:
        case IO_TYPE__PT1000:
        case IO_TYPE__PTC:
            valueText = String(static_cast<TempSens*>(P_IO_OBJECT)->getTemperature(), TEMPERATURE_DECIMALS_1);
        break;

        case IO_TYPE__OUTPUT_PULL:
        case IO_TYPE__OUTPUT_PUSH:
        case IO_TYPE__OUTPUT_PUSH_PULL:
        case IO_TYPE__OUTPUT_PUSH_PULL_INVERT:
            valueText = String(static_cast<output*>(P_IO_OBJECT)->getValue());
        break;

        case IO_TYPE__SERVO:
            valueText = String(static_cast<servoMotor*>(P_IO_OBJECT)->getPosition());
        break;

        case IO_TYPE__DC_DRIVE:
        {
            dcDrive* const P_DRIVE = static_cast<dcDrive*>(P_IO_OBJECT);
            valueText = String(P_DRIVE->getSpeed()) + " " + String((uint8_t)P_DRIVE->getDirection()) + " " + String(P_DRIVE->getCurrent(), 2);
        }
        break;

        case IO_TYPE__RPM_SENS:
            //Rechnet nur nach Ablauf der Abtastzeit neu, sonst letzter Wert; in Diagnose liest die App nicht
            valueText = String((unsigned long)static_cast<rpmSensor*>(P_IO_OBJECT)->getRPM());
        break;

        case IO_TYPE__POSITION_ENCODER:
            valueText = String(static_cast<positionEncoder*>(P_IO_OBJECT)->getPositionIncrement());
        break;

        default:
            //HMI-Encoder: Lesen der Drehrichtung loescht sie, nur der Typ wird gemeldet
        break;
    }
    return valueText;
}

/**
 * @brief  MCU11-Karten aller Revisionen.
 */
static bool this_isMcuCard(const e_EC_TYPE_t CARD)
{
    return ((EC__MCU11revA == CARD) || (EC__MCU11revB == CARD) || (EC__MCU11revC == CARD));
}

/**
 * @brief  Schreibbare IO-Typen.
 */
static bool this_isOutput(const e_IO_TYPE_t IO_TYPE)
{
    return ((IO_TYPE__OUTPUT_PULL == IO_TYPE) || (IO_TYPE__OUTPUT_PUSH == IO_TYPE)
         || (IO_TYPE__OUTPUT_PUSH_PULL == IO_TYPE) || (IO_TYPE__OUTPUT_PUSH_PULL_INVERT == IO_TYPE)
         || (IO_TYPE__SERVO == IO_TYPE) || (IO_TYPE__DC_DRIVE == IO_TYPE));
}

/**
 * @brief  Pruefsumme einer Kanalzeile (FNV-1a), erkennt Aenderungen ohne die Zeile zu speichern.
 * @param  TEXT  Kanalzeile.
 * @return Pruefsumme.
 */
static uint32_t this_hashText(const String& TEXT)
{
    uint32_t hash = FNV_OFFSET_BASIS_32;

    for(unsigned int charIndex = 0; charIndex < TEXT.length(); charIndex++)
    {
        hash = (hash ^ (uint8_t)TEXT[charIndex]) * FNV_PRIME_32;
    }
    return hash;
}

/**
 * @brief  Encoder belegen drei Kanaele mit demselben Objekt.
 */
static bool this_isEncoder(const e_IO_TYPE_t IO_TYPE)
{
    return ((IO_TYPE__HMI_ENCODER == IO_TYPE) || (IO_TYPE__POSITION_ENCODER == IO_TYPE));
}
