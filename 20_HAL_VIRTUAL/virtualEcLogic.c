/**
 * @file    virtualEcLogic.c
 * @brief   Logik der virtuellen Erweiterungskarten: Eingangswerte, Steuerzeilen, Impulsberechnung.
 *          Wird nur mit dem Build-Flag BPLC_VIRTUAL_EC uebersetzt.
 */
#ifdef BPLC_VIRTUAL_EC
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "virtualEcLogic.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define US_PER_S_1000000            1000000.0f
#define FREQ_MAX_HZ_10000           10000.0f    ///< Oberhalb davon gilt die Frequenz als Eingabefehler
#define COMMAND_TEXT_LENGTH_8       8u          ///< Puffer fuer Befehl und Kartenname inklusive Endezeichen
#define PARSE_FIELDS_DUMP_1         1           ///< "#VEC DUMP"
#define PARSE_FIELDS_SET_5          5           ///< "#VEC IN|HZ <Karte> <Adr> <Kanal> <Wert>"

/** Zustand eines Kanals. Jeder Wert ist ein 32-Bit-Wort, damit Schreiben (Steuerzeile) und
 *  Lesen (Kartentask auf dem anderen Kern) ohne Sperre konsistent bleiben. */
typedef struct
{
    float       value;          ///< Gesetzter Eingangswert
    float       freq_Hz;        ///< Impulsfrequenz fuer Zaehler und Drehzahl
    float       phase;          ///< Angefangene Periode aus dem letzten Aufruf, 0..1
    uint32_t    isSet;          ///< 1, sobald der Wert einmal gesetzt wurde
} sVirtualEcChannel_t;

typedef struct
{
    sVirtualEcChannel_t arrChannels[VIRTUAL_EC_CARD_COUNT][VIRTUAL_EC_ADDRESS_COUNT_8][VIRTUAL_EC_CHANNEL_COUNT_8];
} sVirtualEcLogicModule_t;

/** Nullinitialisiert entspricht dem Anfangszustand, daher in der Firmware kein init-Aufruf noetig */
static sVirtualEcLogicModule_t this_virtualEcLogic;

static const char* const arrCardNames[VIRTUAL_EC_CARD_COUNT] =
{
    "DIN11", "AIN11", "DO11", "REL11", "MOT11", "TMP11", "PPO11", "NANO11"
};

static sVirtualEcChannel_t* this_getChannel(const eVirtualEcCard_t CARD, const uint8_t ADDRESS, const uint8_t CHANNEL);
static bool this_parseCard(const char* const CP_NAME, volatile eVirtualEcCard_t* const cp_card);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void virtualEcLogic_init(void)
{
    memset(&this_virtualEcLogic, 0, sizeof(this_virtualEcLogic));
}

void virtualEcLogic_parseLine(const char* const CP_LINE, volatile sVirtualEcCommandResult_t* const cp_result)
{
    const bool IS_RESULT_VALID = (NULL != cp_result);

    if(IS_RESULT_VALID)
    {
        cp_result->command = VIRTUAL_EC_COMMAND_INVALID;
        cp_result->card    = VIRTUAL_EC_CARD_COUNT;
        cp_result->address = 0;
        cp_result->channel = 0;
        cp_result->value   = 0.0f;

        const bool IS_LINE_VALID = (NULL != CP_LINE);
        if(IS_LINE_VALID)
        {
            char         commandText[COMMAND_TEXT_LENGTH_8] = {0};
            char         cardText[COMMAND_TEXT_LENGTH_8]    = {0};
            unsigned int address                            = 0;
            unsigned int channel                            = 0;
            float        value                              = 0.0f;
            const int    FIELD_COUNT = sscanf(CP_LINE, "#VEC %7s %7s %u %u %f", commandText, cardText, &address, &channel, &value);

            const bool IS_DUMP      = ((PARSE_FIELDS_DUMP_1 <= FIELD_COUNT) && (0 == strcmp(commandText, "DUMP")));
            const bool IS_SET_INPUT = ((PARSE_FIELDS_SET_5 == FIELD_COUNT) && (0 == strcmp(commandText, "IN")));
            const bool IS_SET_FREQ  = ((PARSE_FIELDS_SET_5 == FIELD_COUNT) && (0 == strcmp(commandText, "HZ")));

            if(IS_DUMP)
            {
                cp_result->command = VIRTUAL_EC_COMMAND_DUMP;
            }
            else if(IS_SET_INPUT || IS_SET_FREQ)
            {
                eVirtualEcCard_t card = VIRTUAL_EC_CARD_COUNT;
                const bool IS_CARD_KNOWN      = this_parseCard(cardText, &card);
                const bool IS_ADDRESS_VALID   = ((1u <= address) && (VIRTUAL_EC_ADDRESS_COUNT_8 >= address));
                const bool IS_CHANNEL_VALID   = ((1u <= channel) && (VIRTUAL_EC_CHANNEL_COUNT_8 >= channel));
                const bool IS_VALUE_FINITE    = (0 != isfinite(value));
                const bool IS_FREQ_IN_RANGE   = ((0.0f <= value) && (FREQ_MAX_HZ_10000 >= value));
                const bool IS_VALUE_ALLOWED   = (IS_VALUE_FINITE && ((!IS_SET_FREQ) || IS_FREQ_IN_RANGE));

                if(IS_CARD_KNOWN && IS_ADDRESS_VALID && IS_CHANNEL_VALID && IS_VALUE_ALLOWED)
                {
                    sVirtualEcChannel_t* const p_channel = this_getChannel(card, (uint8_t)address, (uint8_t)channel);

                    if(IS_SET_INPUT)
                    {
                        p_channel->value   = value;
                        p_channel->isSet   = 1u;
                        cp_result->command = VIRTUAL_EC_COMMAND_SET_INPUT;
                    }
                    else
                    {
                        p_channel->freq_Hz = value;
                        cp_result->command = VIRTUAL_EC_COMMAND_SET_FREQ;
                    }
                    cp_result->card    = card;
                    cp_result->address = (uint8_t)address;
                    cp_result->channel = (uint8_t)channel;
                    cp_result->value   = value;
                }
                else
                {
                    //Ungueltige Angaben, Ergebnis bleibt VIRTUAL_EC_COMMAND_INVALID
                }
            }
            else
            {
                //Unbekannter Befehl, Ergebnis bleibt VIRTUAL_EC_COMMAND_INVALID
            }
        }
        else
        {
            //Keine Zeile, Ergebnis bleibt VIRTUAL_EC_COMMAND_INVALID
        }
    }
    else
    {
        //Ohne Ergebnisspeicher nichts auszuwerten
    }
}

float virtualEcLogic_getInput(const eVirtualEcCard_t CARD, const uint8_t ADDRESS, const uint8_t CHANNEL, const bool IS_TEMPERATURE)
{
    float value = 0.0f;
    const sVirtualEcChannel_t* const CP_CHANNEL = this_getChannel(CARD, ADDRESS, CHANNEL);

    if(NULL != CP_CHANNEL)
    {
        const bool IS_SET = (0u != CP_CHANNEL->isSet);

        if(IS_SET)
        {
            value = CP_CHANNEL->value;
        }
        else if(IS_TEMPERATURE)
        {
            value = VIRTUAL_EC_DEFAULT_TEMP_C;
        }
        else
        {
            //Nie gesetzt, Eingang bleibt 0
        }
    }
    else
    {
        //Ungueltige Angaben, Eingang bleibt 0
    }
    return value;
}

uint32_t virtualEcLogic_getPulses(const eVirtualEcCard_t CARD, const uint8_t ADDRESS, const uint8_t CHANNEL, const uint32_t ELAPSED_US)
{
    uint32_t pulses = 0;
    sVirtualEcChannel_t* const p_channel = this_getChannel(CARD, ADDRESS, CHANNEL);

    if(NULL != p_channel)
    {
        const float FREQ_HZ      = p_channel->freq_Hz;
        const float PHASE        = p_channel->phase + ((FREQ_HZ * (float)ELAPSED_US) / US_PER_S_1000000);
        const float WHOLE_PULSES = floorf(PHASE);
        const bool  IS_TOO_MANY  = (WHOLE_PULSES > (float)VIRTUAL_EC_PULSES_PER_TICK_MAX);

        if(IS_TOO_MANY)
        {
            //Langer Aufrufabstand: ueberzaehlige Impulse verwerfen, sonst blockiert der Kartentask
            pulses = VIRTUAL_EC_PULSES_PER_TICK_MAX;
        }
        else
        {
            pulses = (uint32_t)WHOLE_PULSES;
        }
        p_channel->phase = (PHASE - WHOLE_PULSES);
    }
    else
    {
        //Ungueltige Angaben, keine Impulse
    }
    return pulses;
}

const char* virtualEcLogic_getCardName(const eVirtualEcCard_t CARD)
{
    const char* p_name = "?";
    const bool  IS_CARD_VALID = (VIRTUAL_EC_CARD_COUNT > CARD);

    if(IS_CARD_VALID)
    {
        p_name = arrCardNames[CARD];
    }
    else
    {
        //Unbekannter Typ, Platzhalter liefern
    }
    return p_name;
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Liefert den Kanalzustand.
 * @param  CARD     Kartentyp.
 * @param  ADDRESS  Adresse ab 1.
 * @param  CHANNEL  Kanal ab 1.
 * @return Zeiger auf den Kanal, NULL bei ungueltigen Angaben.
 */
static sVirtualEcChannel_t* this_getChannel(const eVirtualEcCard_t CARD, const uint8_t ADDRESS, const uint8_t CHANNEL)
{
    sVirtualEcChannel_t* p_channel = NULL;
    const bool IS_CARD_VALID    = (VIRTUAL_EC_CARD_COUNT > CARD);
    const bool IS_ADDRESS_VALID = ((1u <= ADDRESS) && (VIRTUAL_EC_ADDRESS_COUNT_8 >= ADDRESS));
    const bool IS_CHANNEL_VALID = ((1u <= CHANNEL) && (VIRTUAL_EC_CHANNEL_COUNT_8 >= CHANNEL));

    if(IS_CARD_VALID && IS_ADDRESS_VALID && IS_CHANNEL_VALID)
    {
        p_channel = &this_virtualEcLogic.arrChannels[CARD][ADDRESS - 1u][CHANNEL - 1u];
    }
    else
    {
        //Ungueltige Angaben
    }
    return p_channel;
}

/**
 * @brief  Ordnet einen Kartennamen dem Kartentyp zu.
 * @param  CP_NAME  Kartenname, z. B. "REL11".
 * @param  cp_card  Gefundener Kartentyp.
 * @return TRUE, wenn der Name bekannt ist.
 */
static bool this_parseCard(const char* const CP_NAME, volatile eVirtualEcCard_t* const cp_card)
{
    bool     isFound   = false;
    uint32_t cardIndex = 0;

    while((!isFound) && (VIRTUAL_EC_CARD_COUNT > cardIndex))
    {
        const bool IS_SAME_NAME = (0 == strcmp(CP_NAME, arrCardNames[cardIndex]));

        if(IS_SAME_NAME)
        {
            *cp_card = (eVirtualEcCard_t)cardIndex;
            isFound  = true;
        }
        else
        {
            cardIndex++;
        }
    }
    return isFound;
}
#endif
