/**
 * @file    test_hmi.c
 * @brief   PC-Test des Onboard-HMI: Menuelogik, Projektwerte und Kachelvergleich.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          clang -std=c99 -Wall -Wextra -Wconversion -Itest/test_native_taskMonitor/stub -I07_BPLC_hmi -I11_HAL_MCU11
 *              test/test_native_hmi/test_hmi.c 07_BPLC_hmi/hmiMenu.c 07_BPLC_hmi/hmiValues.c 11_HAL_MCU11/oledTiles.c
 *              -o test_hmi
 */
#include "hmiMenu.h"
#include "hmiValues.h"
#include "oledTiles.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TICK_MS_5           5u
#define VDIP_ROWS_8         8u
#define TILE_17             17u
#define TILE_100            100u

static int              this_failCount = 0;
static sHmiMenu_t       this_menu;
static sHmiMenuInput_t  this_input;
static sHmiMenuOutput_t this_output;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

static void this_tick(const int8_t TURN_STEP, const bool IS_DOWN)
{
    this_input.now_ms      += TICK_MS_5;
    this_input.turnStep     = TURN_STEP;
    this_input.isButtonDown = IS_DOWN;
    hmiMenu_tick(&this_menu, &this_input, &this_output);
    this_input.isWakeRequested = false;
}

static void this_shortPress(void)
{
    this_tick(0, true);
    this_tick(0, false);
}

/** @brief Haelt den Taster, liefert die Anzahl erkannter Drucke bis nach dem Loslassen. */
static int this_longPress(void)
{
    int pressCount = 0;
    for(uint32_t held_ms = 0; held_ms <= (2u * HMI_MENU_LONG_PRESS_MS_600); held_ms += TICK_MS_5)
    {
        this_tick(0, true);
        pressCount += this_output.isPressed ? 1 : 0;
    }
    this_tick(0, false);
    pressCount += this_output.isPressed ? 1 : 0;
    return pressCount;
}

static void this_reset(void)
{
    memset(&this_input, 0, sizeof(this_input));
    this_input.arrPages[HMI_PAGE_STATUS]   = (sHmiPageInfo_t){true,  1u,          HMI_PAGE_TYPE_EDITABLE};
    this_input.arrPages[HMI_PAGE_VALUES]   = (sHmiPageInfo_t){false, 0u,          HMI_PAGE_TYPE_READ_ONLY};
    this_input.arrPages[HMI_PAGE_NETWORK]  = (sHmiPageInfo_t){true,  0u,          HMI_PAGE_TYPE_READ_ONLY};
    this_input.arrPages[HMI_PAGE_ERRORS]   = (sHmiPageInfo_t){true,  2u,          HMI_PAGE_TYPE_ACTION};
    this_input.arrPages[HMI_PAGE_SYSTEM]   = (sHmiPageInfo_t){true,  0u,          HMI_PAGE_TYPE_READ_ONLY};
    this_input.arrPages[HMI_PAGE_VDIP]     = (sHmiPageInfo_t){true,  VDIP_ROWS_8, HMI_PAGE_TYPE_EDITABLE};
    this_input.arrPages[HMI_PAGE_SETTINGS] = (sHmiPageInfo_t){true,  3u,          HMI_PAGE_TYPE_EDITABLE};
    this_input.now_ms = 1000u;
    hmiMenu_init(&this_menu, this_input.now_ms);
    this_tick(0, false);
}

static void this_testBrowse(void)
{
    this_reset();
    this_tick(1, false);
    M_CHECK(HMI_PAGE_NETWORK == this_menu.page);        //Werte ohne Projektwerte uebersprungen
    this_tick(-1, false);
    this_tick(-1, false);
    M_CHECK(HMI_PAGE_SETTINGS == this_menu.page);       //rueckwaerts ueber den Anfang
    (void)this_longPress();
    M_CHECK(HMI_PAGE_SETTINGS == this_menu.page);       //lang druecken wechselt die Seite nicht
    this_tick(1, false);
    M_CHECK(HMI_PAGE_STATUS == this_menu.page);
    this_input.arrPages[HMI_PAGE_VALUES].isVisible = true;
    this_tick(1, false);
    M_CHECK(HMI_PAGE_VALUES == this_menu.page);
    this_shortPress();
    M_CHECK(HMI_MENU_STATE_BROWSE == this_menu.state);  //ohne weitere Bildschirme nicht zu oeffnen
}

static void this_testSingleRowEdit(void)
{
    this_reset();
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_EDIT == this_menu.state) && (HMI_MENU_EVENT_EDIT_START == this_output.event));
    this_tick(-1, false);
    M_CHECK((HMI_MENU_EVENT_EDIT_STEP == this_output.event) && (-1 == this_output.editStep));
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_BROWSE == this_menu.state) && (HMI_MENU_EVENT_EDIT_CONFIRM == this_output.event));
    this_shortPress();
    M_CHECK(1 == this_longPress());                     //lang verwirft und zaehlt genau einmal
    M_CHECK((HMI_MENU_STATE_BROWSE == this_menu.state) && (HMI_MENU_EVENT_NONE == this_output.event));
}

static void this_testListEdit(void)
{
    this_reset();
    this_tick(-1, false);
    this_tick(-1, false);
    M_CHECK(HMI_PAGE_VDIP == this_menu.page);
    this_shortPress();
    M_CHECK(HMI_MENU_STATE_OPEN == this_menu.state);
    M_CHECK((HMI_MENU_FIRST_ENTRY_ROW_1 == this_menu.selectedRow) && (0u == this_menu.firstRow));
    this_tick(-1, false);
    this_tick(-1, false);
    M_CHECK(HMI_MENU_BACK_ROW == this_menu.selectedRow);
    this_shortPress();                                  //"Zurueck" schliesst die Liste, die Seite bleibt
    M_CHECK((HMI_MENU_STATE_BROWSE == this_menu.state) && (HMI_PAGE_VDIP == this_menu.page) && (HMI_MENU_EVENT_NONE == this_output.event));
    this_shortPress();
    for(uint8_t rowIndex = 0; rowIndex < (VDIP_ROWS_8 + 2u); rowIndex++)
    {
        this_tick(1, false);
    }
    M_CHECK(VDIP_ROWS_8 == this_menu.selectedRow);
    M_CHECK((VDIP_ROWS_8 + 1u - HMI_MENU_VISIBLE_ROWS_4) == this_menu.firstRow);
    this_tick(-1, false);
    M_CHECK((VDIP_ROWS_8 + 1u - HMI_MENU_VISIBLE_ROWS_4) == this_menu.firstRow);    //scrollt erst am Rand
    this_tick(1, false);
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_EDIT == this_menu.state) && (VDIP_ROWS_8 == this_menu.selectedRow));
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_OPEN == this_menu.state) && (HMI_MENU_EVENT_EDIT_CONFIRM == this_output.event));
    (void)this_longPress();
    M_CHECK((HMI_MENU_STATE_OPEN == this_menu.state) && this_menu.isExtended);
    for(uint8_t rowIndex = 0; rowIndex < VDIP_ROWS_8; rowIndex++)
    {
        this_tick(-1, false);
    }
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_BROWSE == this_menu.state) && (HMI_PAGE_VDIP == this_menu.page) && (0u == this_menu.firstRow));
}

static void this_testErrorAction(void)
{
    this_reset();
    this_tick(1, false);
    this_tick(1, false);
    M_CHECK(HMI_PAGE_ERRORS == this_menu.page);
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_OPEN == this_menu.state) && (HMI_MENU_EVENT_NONE == this_output.event));
    this_tick(1, false);
    this_input.arrPages[HMI_PAGE_ERRORS].rowCount = 1u;
    this_tick(0, false);
    M_CHECK(1u == this_menu.selectedRow);
    this_tick(-1, false);
    this_input.arrPages[HMI_PAGE_ERRORS].rowCount = 2u;
    this_shortPress();                                  //neuer Fehler waehrend "Zurueck" gewaehlt ist: nicht quittieren
    M_CHECK((HMI_MENU_STATE_BROWSE == this_menu.state) && (HMI_MENU_EVENT_NONE == this_output.event));
    this_shortPress();
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_BROWSE == this_menu.state) && (HMI_MENU_EVENT_ACTION == this_output.event));
    this_input.arrPages[HMI_PAGE_ERRORS].rowCount = 0u;
    this_shortPress();
    M_CHECK((HMI_MENU_STATE_BROWSE == this_menu.state) && (HMI_MENU_EVENT_NONE == this_output.event));
}

static void this_testSleep(void)
{
    this_reset();
    this_shortPress();
    this_input.now_ms += HMI_MENU_DISPLAY_TIMEOUT_MS_60000;
    this_tick(0, false);
    M_CHECK((!this_menu.isDisplayOn) && (HMI_MENU_STATE_BROWSE == this_menu.state));
    this_tick(1, false);
    M_CHECK(this_menu.isDisplayOn && (HMI_PAGE_STATUS == this_menu.page));  //erste Rastung weckt nur
    this_input.now_ms += HMI_MENU_DISPLAY_TIMEOUT_MS_60000;
    this_tick(0, false);
    M_CHECK(0 == this_longPress());                                         //auch ein langer Druck weckt nur
    M_CHECK(this_menu.isDisplayOn && (HMI_MENU_STATE_BROWSE == this_menu.state));
    this_input.now_ms += HMI_MENU_DISPLAY_TIMEOUT_MS_60000;
    this_tick(0, false);
    this_input.isWakeRequested = true;
    this_tick(0, false);
    M_CHECK(this_menu.isDisplayOn);
}

/** @brief Langer Druck haelt das Display einmalig 5 Minuten an, auch wenn dazwischen bedient wird. */
static void this_testDisplayExtension(void)
{
    enum { MARGIN_MS = 2000 };
    int eventCount = 0;

    this_reset();
    for(uint32_t held_ms = 0; held_ms <= (2u * HMI_MENU_LONG_PRESS_MS_600); held_ms += TICK_MS_5)
    {
        this_tick(0, true);
        eventCount += (HMI_MENU_EVENT_DISPLAY_EXTENDED == this_output.event) ? 1 : 0;
    }
    this_tick(0, false);
    M_CHECK(1 == eventCount);
    this_tick(1, false);
    this_input.now_ms += (HMI_MENU_EXTENDED_ON_MS_300000 - MARGIN_MS);
    this_tick(0, false);
    M_CHECK(this_menu.isDisplayOn);
    this_input.now_ms += MARGIN_MS;
    this_tick(0, false);
    M_CHECK((!this_menu.isDisplayOn) && (!this_menu.isExtended));
    this_tick(1, false);
    this_input.now_ms += HMI_MENU_DISPLAY_TIMEOUT_MS_60000;
    this_tick(0, false);
    M_CHECK(!this_menu.isDisplayOn);                    //danach gilt wieder die normale Zeit

    this_reset();
    (void)this_longPress();
    this_input.now_ms += (HMI_MENU_EXTENDED_ON_MS_300000 - MARGIN_MS);
    this_tick(1, false);
    this_input.now_ms += (2u * MARGIN_MS);
    this_tick(0, false);
    M_CHECK(this_menu.isDisplayOn);                     //letzte Eingabe zaehlt weiter ihre 60 s
}

static void this_testButtonDownAtStart(void)
{
    this_reset();
    hmiMenu_init(&this_menu, this_input.now_ms);
    M_CHECK(0 == this_longPress());
    this_shortPress();
    M_CHECK(HMI_MENU_STATE_EDIT == this_menu.state);
}

static void this_testValues(void)
{
    sHmiValueRow_t row;
    M_CHECK(0u == hmiValues_getCount());
    hmiValues_setValue(2u, "Tank", 73.4f, 0u, "%", 1000u);
    hmiValues_setText(5u, "Ein viel zu langer Name", "Laeuft", 1000u);
    hmiValues_setText(HMI_VALUE_SLOT_COUNT_8, "x", "x", 1000u);
    M_CHECK(2u == hmiValues_getCount());
    M_CHECK(hmiValues_getRow(0u, 1000u, &row) && (0 == strcmp("Tank", row.arrName)) && (0 == strcmp("73 %", row.arrText)));
    M_CHECK(hmiValues_getRow(1u, 1000u, &row) && ((HMI_VALUE_NAME_LENGTH_13 - 1u) == strlen(row.arrName)));
    M_CHECK((!hmiValues_getRow(2u, 1000u, &row)) && ('\0' == row.arrName[0]));
    (void)hmiValues_getRow(0u, (1000u + HMI_VALUE_MAX_AGE_MS_10000), &row);
    M_CHECK(0 == strcmp("73 %", row.arrText));
    (void)hmiValues_getRow(0u, (1001u + HMI_VALUE_MAX_AGE_MS_10000), &row);
    M_CHECK(0 == strcmp(HMI_VALUE_INVALID_TEXT, row.arrText));
    (void)hmiValues_getRow(0u, 999u, &row);
    M_CHECK(0 == strcmp("73 %", row.arrText));          //knapp in der Zukunft geschrieben ist nicht veraltet
    hmiValues_setValue(2u, "Tank", NAN, 1u, "%", 1000u);
    (void)hmiValues_getRow(0u, 1000u, &row);
    M_CHECK(0 == strcmp(HMI_VALUE_INVALID_TEXT, row.arrText));
}

static void this_testTiles(void)
{
    static sOledTiles_t tiles;
    static uint8_t      arrFrame[OLED_FRAME_BYTES_1024];
    uint8_t             sentCount = 0;

    oledTiles_invalidate(&tiles);
    while(OLED_TILE_NONE != oledTiles_findChanged(&tiles, arrFrame, sentCount))
    {
        oledTiles_markShown(&tiles, arrFrame, oledTiles_findChanged(&tiles, arrFrame, sentCount));
        sentCount++;
    }
    M_CHECK(OLED_TILE_COUNT_128 == sentCount);
    arrFrame[TILE_17 * OLED_TILE_BYTES_8]          = 1u;
    arrFrame[(TILE_100 * OLED_TILE_BYTES_8) + 7u]  = 1u;
    M_CHECK(TILE_17 == oledTiles_findChanged(&tiles, arrFrame, 0u));
    M_CHECK(TILE_100 == oledTiles_findChanged(&tiles, arrFrame, (uint8_t)(TILE_17 + 1u)));
    M_CHECK(TILE_17 == oledTiles_findChanged(&tiles, arrFrame, (uint8_t)(TILE_100 + 1u)));
    oledTiles_markShown(&tiles, arrFrame, TILE_17);
    M_CHECK(TILE_100 == oledTiles_findChanged(&tiles, arrFrame, 0u));
}

int main(void)
{
    this_testBrowse();
    this_testSingleRowEdit();
    this_testListEdit();
    this_testErrorAction();
    this_testSleep();
    this_testDisplayExtension();
    this_testButtonDownAtStart();
    this_testValues();
    this_testTiles();
    printf("%s, %d Fehler\n", (0 == this_failCount) ? "OK" : "FEHLER", this_failCount);
    return (0 == this_failCount) ? 0 : 1;
}
