/**
 * @file    deviceName.c
 * @brief   Pruefung des Geraetenamens, siehe deviceName.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "deviceName.h"

#include <string.h>

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define PREFIX_LENGTH           (sizeof(DEVICE_NAME_LINE_PREFIX) - 1u)
#define FIRST_PRINTABLE_CHAR    ' '
#define LAST_PRINTABLE_CHAR     '~'

static const char* const this_arrResultTexts[DEVICE_NAME_RESULT_COUNT] = {"OK", "TOO_LONG", "INVALID_CHAR", "FLASH_FAILED"};

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
bool deviceName_isNameLine(const char* const CP_LINE)
{
    bool        isNameLine = false;
    const bool  HAS_PREFIX = (0 == strncmp(CP_LINE, DEVICE_NAME_LINE_PREFIX, PREFIX_LENGTH));

    if(HAS_PREFIX)
    {
        const char NEXT_CHAR = CP_LINE[PREFIX_LENGTH];
        isNameLine = (('\0' == NEXT_CHAR) || (' ' == NEXT_CHAR));
    }
    else
    {
        //Andere Zeile
    }
    return isNameLine;
}

eDeviceNameResult_t deviceName_parseLine(const char* const CP_LINE, volatile char* const cp_name)
{
    eDeviceNameResult_t result      = DEVICE_NAME_RESULT_OK;
    size_t              startIndex  = PREFIX_LENGTH;
    size_t              endIndex    = strlen(CP_LINE);

    while(' ' == CP_LINE[startIndex])
    {
        startIndex++;
    }
    while((startIndex < endIndex) && (' ' == CP_LINE[endIndex - 1u]))
    {
        endIndex--;
    }

    const size_t NAME_LENGTH = (endIndex - startIndex);
    for(size_t charIndex = startIndex; charIndex < endIndex; charIndex++)
    {
        const char CHARACTER    = CP_LINE[charIndex];
        const bool IS_PRINTABLE = ((FIRST_PRINTABLE_CHAR <= CHARACTER) && (LAST_PRINTABLE_CHAR >= CHARACTER));
        result = IS_PRINTABLE ? result : DEVICE_NAME_RESULT_INVALID_CHAR;
    }

    if(DEVICE_NAME_RESULT_OK != result)
    {
        //Ungueltiges Zeichen, nichts uebernehmen
    }
    else if(DEVICE_NAME_LENGTH_14 <= NAME_LENGTH)
    {
        result = DEVICE_NAME_RESULT_TOO_LONG;
    }
    else
    {
        for(size_t nameIndex = 0; nameIndex < NAME_LENGTH; nameIndex++)
        {
            cp_name[nameIndex] = CP_LINE[startIndex + nameIndex];
        }
        cp_name[NAME_LENGTH] = '\0';
    }
    return result;
}

const char* deviceName_getResultText(const eDeviceNameResult_t RESULT)
{
    const bool IS_VALID = (DEVICE_NAME_RESULT_COUNT > RESULT);
    return IS_VALID ? this_arrResultTexts[RESULT] : "?";
}
