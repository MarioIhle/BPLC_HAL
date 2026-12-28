/**
 * @file    hmiValues.c
 * @brief   Projektwerte fuer die Seite "Werte", siehe hmiValues.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "hmiValues.h"

#include <math.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
typedef struct
{
    bool            isUsed;
    uint32_t        updated_ms;
    sHmiValueRow_t  row;
} sHmiValueSlot_t;

typedef struct
{
    portMUX_TYPE    lock;
    sHmiValueSlot_t arrSlots[HMI_VALUE_SLOT_COUNT_8];
} sHmiValues_t;

static sHmiValues_t this_hmiValues = { portMUX_INITIALIZER_UNLOCKED, {{false, 0, {{0}, {0}}}} };

static void this_copyText(volatile char* const cp_target, const char* const CP_SOURCE, const uint8_t TARGET_LENGTH);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void hmiValues_setValue(const uint8_t SLOT, const char* const CP_NAME, const float VALUE, const uint8_t DECIMALS, const char* const CP_UNIT, const uint32_t NOW_MS)
{
    char        arrText[HMI_VALUE_TEXT_LENGTH_13] = HMI_VALUE_INVALID_TEXT;
    const bool  IS_VALUE_VALID  = (0 != isfinite(VALUE));
    const bool  HAS_UNIT        = ((NULL != CP_UNIT) && ('\0' != CP_UNIT[0]));
    const int   DECIMAL_COUNT   = (HMI_VALUE_DECIMALS_MAX_3 < DECIMALS) ? (int)HMI_VALUE_DECIMALS_MAX_3 : (int)DECIMALS;

    if(IS_VALUE_VALID)
    {
        (void)snprintf(arrText, sizeof(arrText), "%.*f%s%s", DECIMAL_COUNT, (double)VALUE, HAS_UNIT ? " " : "", HAS_UNIT ? CP_UNIT : "");
    }
    else
    {
        //Ungueltig-Text bleibt stehen
    }
    hmiValues_setText(SLOT, CP_NAME, arrText, NOW_MS);
}

void hmiValues_setText(const uint8_t SLOT, const char* const CP_NAME, const char* const CP_TEXT, const uint32_t NOW_MS)
{
    const bool IS_SLOT_VALID = (HMI_VALUE_SLOT_COUNT_8 > SLOT);
    if(IS_SLOT_VALID)
    {
        volatile sHmiValueSlot_t* const P_SLOT = &this_hmiValues.arrSlots[SLOT];

        portENTER_CRITICAL(&this_hmiValues.lock);
        this_copyText(P_SLOT->row.arrName, CP_NAME, HMI_VALUE_NAME_LENGTH_13);
        this_copyText(P_SLOT->row.arrText, CP_TEXT, HMI_VALUE_TEXT_LENGTH_13);
        P_SLOT->updated_ms = NOW_MS;
        P_SLOT->isUsed     = true;
        portEXIT_CRITICAL(&this_hmiValues.lock);
    }
    else
    {
        //Platz gibt es nicht
    }
}

uint8_t hmiValues_getCount(void)
{
    uint8_t count = 0;
    for(uint8_t slotIndex = 0; slotIndex < HMI_VALUE_SLOT_COUNT_8; slotIndex++)
    {
        count = (uint8_t)(count + (this_hmiValues.arrSlots[slotIndex].isUsed ? 1u : 0u));
    }
    return count;
}

bool hmiValues_getRow(const uint8_t ROW, const uint32_t NOW_MS, volatile sHmiValueRow_t* const cp_row)
{
    uint8_t slotIndex   = 0;
    uint8_t usedCount   = 0;
    bool    isFound     = false;

    cp_row->arrName[0] = '\0';
    cp_row->arrText[0] = '\0';

    portENTER_CRITICAL(&this_hmiValues.lock);
    while((HMI_VALUE_SLOT_COUNT_8 > slotIndex) && (!isFound))
    {
        const sHmiValueSlot_t* const P_SLOT = &this_hmiValues.arrSlots[slotIndex];
        if(P_SLOT->isUsed)
        {
            isFound = (ROW == usedCount);
            usedCount++;
        }
        else
        {
            //Unbelegter Platz erzeugt keine Zeile
        }

        if(isFound)
        {
            //Schreibt die Applikation nach dem Lesen von NOW_MS, liegt updated_ms knapp in der Zukunft
            const int32_t   AGE_MS      = (int32_t)(NOW_MS - P_SLOT->updated_ms);
            const bool      IS_OUTDATED = ((int32_t)HMI_VALUE_MAX_AGE_MS_10000 < AGE_MS);
            this_copyText(cp_row->arrName, P_SLOT->row.arrName, HMI_VALUE_NAME_LENGTH_13);
            this_copyText(cp_row->arrText, IS_OUTDATED ? HMI_VALUE_INVALID_TEXT : P_SLOT->row.arrText, HMI_VALUE_TEXT_LENGTH_13);
        }
        else
        {
            //Weiter suchen
        }
        slotIndex++;
    }
    portEXIT_CRITICAL(&this_hmiValues.lock);
    return isFound;
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Kopiert einen Text gekuerzt und mit Endezeichen.
 * @param  cp_target      Ziel.
 * @param  CP_SOURCE      Quelle, NULL ergibt einen leeren Text.
 * @param  TARGET_LENGTH  Groesse des Ziels inklusive Endezeichen.
 */
static void this_copyText(volatile char* const cp_target, const char* const CP_SOURCE, const uint8_t TARGET_LENGTH)
{
    uint8_t charIndex = 0;
    while((NULL != CP_SOURCE) && ((TARGET_LENGTH - 1u) > charIndex) && ('\0' != CP_SOURCE[charIndex]))
    {
        cp_target[charIndex] = CP_SOURCE[charIndex];
        charIndex++;
    }
    cp_target[charIndex] = '\0';
}
