/**
 * @file    diagnoseLogic.c
 * @brief   Logik des Diagnosemodus: Steuerzeilen vom Host zerlegen und Kartennamen vergleichen.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "diagnoseLogic.h"

#include <stdio.h>
#include <string.h>

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define COMMAND_TEXT_LENGTH_8       8u      ///< Puffer fuer den Befehl inklusive Endezeichen
#define PARSE_FIELDS_REQUIRED_5     5       ///< "#DIAG OUT <Karte> <Adr> <Kanal> <Wert>"
#define PARSE_FIELDS_OPTIONAL_1     1       ///< "<Wert2>"
#define REVISION_PREFIX             "rev"

static const char* const arrWriteResultNames[DIAGNOSE_WRITE_RESULT_COUNT] =
{
    "OK", "NOT_IN_DIAGNOSE", "INVALID_LINE", "CARD_NOT_FOUND", "CHANNEL_FREE",
    "NOT_AN_OUTPUT", "READ_ONLY", "VALUE_OUT_OF_RANGE"
};

static bool this_isRestEmpty(const char* const CP_REST);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void diagnoseLogic_parseLine(const char* const CP_LINE, volatile sDiagnoseCommand_t* const cp_command)
{
    const bool IS_COMMAND_VALID = (NULL != cp_command);

    if(IS_COMMAND_VALID)
    {
        cp_command->command   = DIAGNOSE_COMMAND_INVALID;
        cp_command->address   = 0;
        cp_command->channel   = 0;
        cp_command->value     = 0;
        cp_command->value2    = 0;
        cp_command->hasValue2 = false;
        for(uint8_t nameIndex = 0; nameIndex < DIAGNOSE_CARD_NAME_LENGTH_16; nameIndex++)
        {
            cp_command->arrCardName[nameIndex] = '\0';
        }

        const bool IS_LINE_VALID = (NULL != CP_LINE);
        if(IS_LINE_VALID)
        {
            char         commandText[COMMAND_TEXT_LENGTH_8]        = {0};
            char         cardText[DIAGNOSE_CARD_NAME_LENGTH_16]    = {0};
            unsigned int address                                   = 0;
            unsigned int channel                                   = 0;
            unsigned int value                                     = 0;
            int          consumed                                  = 0;
            const int    FIELD_COUNT = sscanf(CP_LINE, "#DIAG %7s %15s %u %u %u%n", commandText, cardText, &address, &channel, &value, &consumed);

            const bool IS_OUT = ((PARSE_FIELDS_REQUIRED_5 == FIELD_COUNT) && (0 == strcmp(commandText, "OUT")));

            if(IS_OUT)
            {
                //Optionaler Zusatzwert, danach darf nichts mehr folgen (z. B. "1.5" waere sonst 1)
                const char* const CP_REST    = &CP_LINE[consumed];
                unsigned int      value2     = 0;
                int               consumed2  = 0;
                const int         FIELD2     = sscanf(CP_REST, " %u%n", &value2, &consumed2);
                const bool        HAS_VALUE2 = (PARSE_FIELDS_OPTIONAL_1 == FIELD2);
                const char* const CP_END     = HAS_VALUE2 ? &CP_REST[consumed2] : CP_REST;

                const bool IS_REST_EMPTY     = this_isRestEmpty(CP_END);
                const bool IS_ADDRESS_VALID  = ((1u <= address) && (DIAGNOSE_ADDRESS_MAX_8 >= address));
                const bool IS_CHANNEL_VALID  = ((1u <= channel) && (DIAGNOSE_CHANNEL_MAX_8 >= channel));
                const bool IS_VALUE_VALID    = (DIAGNOSE_VALUE_MAX_65535 >= value);
                const bool IS_VALUE2_VALID   = ((!HAS_VALUE2) || (DIAGNOSE_VALUE2_MAX_255 >= value2));

                if(IS_REST_EMPTY && IS_ADDRESS_VALID && IS_CHANNEL_VALID && IS_VALUE_VALID && IS_VALUE2_VALID)
                {
                    for(uint8_t nameIndex = 0; nameIndex < DIAGNOSE_CARD_NAME_LENGTH_16; nameIndex++)
                    {
                        cp_command->arrCardName[nameIndex] = cardText[nameIndex];
                    }
                    cp_command->address   = (uint8_t)address;
                    cp_command->channel   = (uint8_t)channel;
                    cp_command->value     = (uint16_t)value;
                    cp_command->value2    = (uint8_t)value2;
                    cp_command->hasValue2 = HAS_VALUE2;
                    cp_command->command   = DIAGNOSE_COMMAND_WRITE_OUTPUT;
                }
                else
                {
                    //Ungueltige Angaben, Ergebnis bleibt DIAGNOSE_COMMAND_INVALID
                }
            }
            else
            {
                //Unbekannter Befehl, Ergebnis bleibt DIAGNOSE_COMMAND_INVALID
            }
        }
        else
        {
            //Keine Zeile, Ergebnis bleibt DIAGNOSE_COMMAND_INVALID
        }
    }
    else
    {
        //Ohne Ergebnisspeicher nichts auszuwerten
    }
}

bool diagnoseLogic_isCardNameMatch(const char* const CP_GIVEN_NAME, const char* const CP_CARD_NAME)
{
    bool isMatch = false;
    const bool ARE_NAMES_VALID = ((NULL != CP_GIVEN_NAME) && (NULL != CP_CARD_NAME));

    if(ARE_NAMES_VALID)
    {
        const size_t GIVEN_LENGTH     = strlen(CP_GIVEN_NAME);
        const bool   IS_EXACT         = (0 == strcmp(CP_GIVEN_NAME, CP_CARD_NAME));
        const bool   IS_PREFIX        = ((0 < GIVEN_LENGTH) && (0 == strncmp(CP_GIVEN_NAME, CP_CARD_NAME, GIVEN_LENGTH)));
        bool         isBaseOfRevision = false;

        if(IS_PREFIX)
        {
            //Nur "REL11" zu "REL11revA" zulassen, nicht "REL1" zu "REL11revA"
            isBaseOfRevision = (0 == strncmp(&CP_CARD_NAME[GIVEN_LENGTH], REVISION_PREFIX, strlen(REVISION_PREFIX)));
        }
        else
        {
            //Anderer Name
        }
        isMatch = (IS_EXACT || isBaseOfRevision);
    }
    else
    {
        //Ohne Namen kein Treffer
    }
    return isMatch;
}

const char* diagnoseLogic_getWriteResultName(const eDiagnoseWriteResult_t RESULT)
{
    const char* p_name = "?";
    const bool  IS_RESULT_VALID = (DIAGNOSE_WRITE_RESULT_COUNT > RESULT);

    if(IS_RESULT_VALID)
    {
        p_name = arrWriteResultNames[RESULT];
    }
    else
    {
        //Unbekanntes Ergebnis, Platzhalter liefern
    }
    return p_name;
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Prueft, ob nach den Feldern nur noch Leerzeichen folgen.
 * @param  CP_REST  Rest der Zeile.
 * @return TRUE, wenn nichts Weiteres folgt.
 */
static bool this_isRestEmpty(const char* const CP_REST)
{
    bool   isEmpty   = true;
    size_t charIndex = 0;

    while(isEmpty && ('\0' != CP_REST[charIndex]))
    {
        const char CURRENT     = CP_REST[charIndex];
        const bool IS_SPACE    = ((' ' == CURRENT) || ('\t' == CURRENT) || ('\r' == CURRENT) || ('\n' == CURRENT));
        isEmpty = IS_SPACE;
        charIndex++;
    }
    return isEmpty;
}
