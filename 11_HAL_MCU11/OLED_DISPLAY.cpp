/**
 * @file    OLED_DISPLAY.cpp
 * @brief   Onboard-OLED der MCU11 mit eigenem Task, siehe OLED_DISPLAY.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "OLED_DISPLAY.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#include <Wire.h>
#include <esp_task_wdt.h>
#include "Adafruit_GFX.h"
#include "Adafruit_SSD1306.h"
#include "oledTiles.h"
#include "taskMonitor.h"

#define OLED_I2C_ADDRESS_0x3C       0x3C
#define OLED_I2C_CLOCK_HZ_400000    400000UL
#define OLED_NO_RESET_PIN           -1
#define OLED_WIDTH_128              128
#define OLED_HEIGHT_64              64

#define OLED_TASK_STACK_4096        4096
#define OLED_TASK_PRIORITY_1        1       ///< Zeichnen unter dem RS485-Senden (Prioritaet 2)
#define OLED_TRANSFER_PRIORITY_3    3       ///< Nur waehrend eines I2C-Transfers, siehe this_transfer()
#define OLED_TILE_COMMAND_COUNT_3   3
#define OLED_TASK_CORE_1            1       ///< Kern 0 bleibt dem schnellen DIN11-ECM
#define OLED_IDLE_DELAY_MS_20       20
#define OLED_RETRY_INTERVAL_MS_1000 1000    ///< Abstand der Versuche, wenn das Display nicht antwortet

//Befehle SSD1306, Page Addressing: drei Befehlsbytes legen die Kachel fest
#define OLED_CONTROL_COMMAND        0x00
#define OLED_CONTROL_DATA           0x40
#define OLED_COMMAND_SET_PAGE       0xB0
#define OLED_COMMAND_COLUMN_LOW     0x00
#define OLED_COMMAND_COLUMN_HIGH    0x10
#define OLED_PAGE_ADDRESSING_MODE   0x02
#define OLED_COLUMN_LOW_MASK        0x0F
#define OLED_COLUMN_HIGH_SHIFT_4    4

//Bildaufteilung in Pixeln
#define OLED_CHAR_WIDTH_6           6
#define OLED_TEXT_SIZE_NORMAL_1     1
#define OLED_TEXT_SIZE_HEADLINE_2   2
#define OLED_MARGIN_X_1             1
#define OLED_HEADER_LINE_Y_9        9
#define OLED_FIRST_ROW_Y_13         13
#define OLED_ROW_HEIGHT_11          11
#define OLED_ROW_BAR_HEIGHT_10      10
#define OLED_HEADLINE_Y_14          14
#define OLED_HEADLINE_BAR_HEIGHT_18 18
#define OLED_HEADLINE_ROW_COUNT_2   2       ///< Zeilen, die die grosse Schrift ersetzt
#define OLED_SCROLLBAR_X_125        125
#define OLED_SCROLLBAR_WIDTH_3      3
#define OLED_SCROLLBAR_Y_12         12
#define OLED_SCROLLBAR_HEIGHT_44    44
#define OLED_SCROLLBAR_SPACE_4      4       ///< Breite, die der Scrollbalken den Zeilen nimmt
#define OLED_DOT_Y_59               59
#define OLED_DOT_SIZE_4             4
#define OLED_DOT_DISTANCE_8         8

typedef struct
{
    portMUX_TYPE    lock;
    sOledScreen_t   sharedScreen;       ///< Uebergabe an den Task, nur unter lock
    volatile bool   isScreenChanged;    ///< Neuer Inhalt in sharedScreen, nur unter lock geaendert

    //Ab hier nur Display-Task (und begin vor dessen Start)
    sOledScreen_t   screen;
    sOledTiles_t    tiles;
    uint8_t         nextTile;           ///< Suche reihum, damit kein Bildteil verhungert
    bool            isPanelOn;
} sOledDisplay_t;

static sOledDisplay_t   this_oledDisplay = { portMUX_INITIALIZER_UNLOCKED };
//Takte ausdruecklich angeben: der kurze Konstruktor laesst sie uninitialisiert, der Bus lief dadurch mit 100 kHz
static Adafruit_SSD1306 this_panel(OLED_WIDTH_128, OLED_HEIGHT_64, &Wire, OLED_NO_RESET_PIN, OLED_I2C_CLOCK_HZ_400000, OLED_I2C_CLOCK_HZ_400000);

static void this_task           (void* taskParameter);
static void this_setupPanel     ();
static bool this_isPanelReady   ();
static bool this_fetchScreen    ();
static void this_tickPower      ();
static void this_render         ();
static void this_renderRow      (const sOledRow_t* const CP_ROW, const uint8_t ROW, const bool IS_SELECTED, const bool IS_EDITING, const int16_t WIDTH);
static void this_renderScrollbar(const uint8_t FIRST_ROW, const uint8_t ROW_COUNT);
static void this_renderDots     (const uint8_t PAGE_INDEX, const uint8_t PAGE_COUNT);
static bool this_sendTile       (const uint8_t TILE);
static bool this_transfer       (const uint8_t CONTROL, const uint8_t* const CP_DATA, const uint8_t BYTE_COUNT);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
bool oledDisplay_begin()
{
    bool isAvailable = false;

    if(this_isPanelReady())
    {
        this_setupPanel();
        strncpy(this_oledDisplay.sharedScreen.arrTitle, "BPLC", (OLED_TITLE_LENGTH_14 - 1));
        strncpy(this_oledDisplay.sharedScreen.arrHeadline, "Start...", (OLED_HEADLINE_LENGTH_11 - 1));
        this_oledDisplay.sharedScreen.selectedRow = OLED_ROW_NONE;
        this_oledDisplay.sharedScreen.isDisplayOn = true;
        this_oledDisplay.isScreenChanged          = true;
        isAvailable = (pdPASS == xTaskCreatePinnedToCore(this_task, "oledTask", OLED_TASK_STACK_4096, nullptr, OLED_TASK_PRIORITY_1, nullptr, OLED_TASK_CORE_1));
    }
    else
    {
        //Kein Display, die BPLC arbeitet ohne weiter
    }
    return isAvailable;
}

void oledDisplay_show(const sOledScreen_t* const CP_SCREEN)
{
    portENTER_CRITICAL(&this_oledDisplay.lock);
    memcpy(&this_oledDisplay.sharedScreen, CP_SCREEN, sizeof(sOledScreen_t));
    this_oledDisplay.isScreenChanged = true;
    portEXIT_CRITICAL(&this_oledDisplay.lock);
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Display-Task: zeichnet bei Aenderungen und sendet danach je Durchlauf hoechstens eine Kachel.
 * @param  taskParameter  Nicht verwendet.
 */
static void this_task(void* taskParameter)
{
    (void)taskParameter;
    esp_task_wdt_add(NULL);
    const uint8_t MONITOR_SLOT = taskMonitor_registerCurrentTask("oledTask");

    while(true)
    {
        esp_task_wdt_reset();
        taskMonitor_markCycle(MONITOR_SLOT);

        if(this_fetchScreen())
        {
            this_tickPower();
            this_render();
        }
        else
        {
            //Bild unveraendert
        }

        //Bei dunklem Display ruht der Bus
        const uint8_t TILE = this_oledDisplay.screen.isDisplayOn
                           ? oledTiles_findChanged(&this_oledDisplay.tiles, this_panel.getBuffer(), this_oledDisplay.nextTile)
                           : OLED_TILE_NONE;
        if(OLED_TILE_NONE == TILE)
        {
            vTaskDelay(pdMS_TO_TICKS(OLED_IDLE_DELAY_MS_20));
        }
        else if(this_sendTile(TILE))
        {
            oledTiles_markShown(&this_oledDisplay.tiles, this_panel.getBuffer(), TILE);
            this_oledDisplay.nextTile = (uint8_t)((TILE + 1) % OLED_TILE_COUNT_128);
        }
        else
        {
            //Display antwortet nicht: nach einer Pause neu einrichten, sein Inhalt ist dann unbekannt
            vTaskDelay(pdMS_TO_TICKS(OLED_RETRY_INTERVAL_MS_1000));
            if(this_isPanelReady())
            {
                this_setupPanel();
                this_tickPower();
                this_render();
            }
            else
            {
                //Weiter ohne Antwort, naechster Versuch im naechsten Durchlauf
            }
        }
    }
}

/**
 * @brief  Richtet das Display ein und verwirft den bekannten Bildinhalt.
 */
static void this_setupPanel()
{
    //Wire laeuft schon, einen Reset-Pin gibt es nicht
    this_panel.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDRESS_0x3C, false, false);
    this_panel.ssd1306_command(SSD1306_MEMORYMODE);
    this_panel.ssd1306_command(OLED_PAGE_ADDRESSING_MODE);
    this_panel.clearDisplay();
    this_panel.setTextWrap(false);
    this_oledDisplay.isPanelOn = true;
    oledTiles_invalidate(&this_oledDisplay.tiles);
}

/**
 * @brief  Prueft, ob das Display auf seine Adresse antwortet.
 * @return TRUE bei Antwort.
 */
static bool this_isPanelReady()
{
    Wire.beginTransmission(OLED_I2C_ADDRESS_0x3C);
    return (0 == Wire.endTransmission());
}

/**
 * @brief  Holt neuen Bildinhalt aus der Uebergabe.
 * @return TRUE, wenn sich der Inhalt geaendert hat.
 */
static bool this_fetchScreen()
{
    bool isChanged = false;

    portENTER_CRITICAL(&this_oledDisplay.lock);
    if(this_oledDisplay.isScreenChanged)
    {
        isChanged = (0 != memcmp(&this_oledDisplay.screen, &this_oledDisplay.sharedScreen, sizeof(sOledScreen_t)));
        memcpy(&this_oledDisplay.screen, &this_oledDisplay.sharedScreen, sizeof(sOledScreen_t));
        this_oledDisplay.isScreenChanged = false;
    }
    else
    {
        //Nichts uebergeben
    }
    portEXIT_CRITICAL(&this_oledDisplay.lock);

    return isChanged;
}

/**
 * @brief  Schaltet die Anzeige passend zum Bildinhalt ein oder aus.
 */
static void this_tickPower()
{
    const bool IS_ON_REQUESTED = this_oledDisplay.screen.isDisplayOn;
    if(IS_ON_REQUESTED != this_oledDisplay.isPanelOn)
    {
        const uint8_t COMMAND = IS_ON_REQUESTED ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF;
        (void)this_transfer(OLED_CONTROL_COMMAND, &COMMAND, sizeof(COMMAND));
        this_oledDisplay.isPanelOn = IS_ON_REQUESTED;
    }
    else
    {
        //Schon richtig geschaltet
    }
}

/**
 * @brief  Zeichnet den Bildinhalt in den Bildspeicher, ohne I2C.
 */
static void this_render()
{
    const sOledScreen_t* const P_SCREEN     = &this_oledDisplay.screen;
    const bool                 HAS_HEADLINE = ('\0' != P_SCREEN->arrHeadline[0]);
    const bool                 IS_SCROLLED  = (OLED_ROW_COUNT_4 < P_SCREEN->listRowCount);
    const int16_t              ROW_WIDTH    = IS_SCROLLED ? (OLED_WIDTH_128 - OLED_SCROLLBAR_SPACE_4) : OLED_WIDTH_128;
    const uint8_t              FIRST_ROW    = HAS_HEADLINE ? OLED_HEADLINE_ROW_COUNT_2 : 0;

    this_panel.clearDisplay();
    this_panel.setTextColor(SSD1306_WHITE);
    this_panel.setTextSize(OLED_TEXT_SIZE_NORMAL_1);

    this_panel.setCursor(OLED_MARGIN_X_1, 0);
    this_panel.print(P_SCREEN->arrTitle);
    this_panel.setCursor((int16_t)(OLED_WIDTH_128 - OLED_MARGIN_X_1 - ((int16_t)strlen(P_SCREEN->arrInfo) * OLED_CHAR_WIDTH_6)), 0);
    this_panel.print(P_SCREEN->arrInfo);
    this_panel.drawFastHLine(0, OLED_HEADER_LINE_Y_9, OLED_WIDTH_128, SSD1306_WHITE);

    if(HAS_HEADLINE)
    {
        const bool IS_INVERTED = (0 == P_SCREEN->selectedRow);
        if(IS_INVERTED)
        {
            this_panel.fillRect(0, (OLED_HEADLINE_Y_14 - 1), OLED_WIDTH_128, OLED_HEADLINE_BAR_HEIGHT_18, SSD1306_WHITE);
            this_panel.setTextColor(SSD1306_BLACK);
        }
        else
        {
            //Normale Darstellung
        }
        this_panel.setTextSize(OLED_TEXT_SIZE_HEADLINE_2);
        this_panel.setCursor(OLED_MARGIN_X_1, OLED_HEADLINE_Y_14);
        this_panel.print(P_SCREEN->arrHeadline);
        this_panel.setTextSize(OLED_TEXT_SIZE_NORMAL_1);
    }
    else
    {
        //Alle Zeilen in normaler Schrift
    }

    for(uint8_t rowIndex = FIRST_ROW; rowIndex < OLED_ROW_COUNT_4; rowIndex++)
    {
        this_renderRow(&P_SCREEN->arrRows[rowIndex], rowIndex, (rowIndex == P_SCREEN->selectedRow), P_SCREEN->isEditing, ROW_WIDTH);
    }
    if(IS_SCROLLED)
    {
        this_renderScrollbar(P_SCREEN->firstListRow, P_SCREEN->listRowCount);
    }
    else
    {
        //Alles sichtbar
    }
    this_renderDots(P_SCREEN->pageIndex, P_SCREEN->pageCount);
}

/**
 * @brief  Zeichnet eine Zeile, der linke Text wird gekuerzt, bis der rechte passt.
 * @param  CP_ROW       Texte.
 * @param  ROW          Zeile 0..3.
 * @param  IS_SELECTED  Hervorgehoben.
 * @param  IS_EDITING   Statt der ganzen Zeile nur den Wert hervorheben, ohne Blinken bleibt der I2C dabei frei.
 * @param  WIDTH        Nutzbare Breite in Pixeln.
 */
static void this_renderRow(const sOledRow_t* const CP_ROW, const uint8_t ROW, const bool IS_SELECTED, const bool IS_EDITING, const int16_t WIDTH)
{
    const int16_t   ROW_Y           = (int16_t)(OLED_FIRST_ROW_Y_13 + (ROW * OLED_ROW_HEIGHT_11));
    const int16_t   RIGHT_LENGTH    = (int16_t)strlen(CP_ROW->arrRight);
    const int16_t   LEFT_LENGTH_MAX = (int16_t)(((WIDTH - OLED_MARGIN_X_1) / OLED_CHAR_WIDTH_6) - ((0 < RIGHT_LENGTH) ? (RIGHT_LENGTH + 1) : 0));

    const int16_t   VALUE_X         = (int16_t)(WIDTH - OLED_MARGIN_X_1 - (RIGHT_LENGTH * OLED_CHAR_WIDTH_6));
    const int16_t   BAR_X           = IS_EDITING ? (int16_t)(VALUE_X - OLED_MARGIN_X_1) : 0;

    if(IS_SELECTED)
    {
        this_panel.fillRect(BAR_X, (int16_t)(ROW_Y - 1), (int16_t)(WIDTH - BAR_X), OLED_ROW_BAR_HEIGHT_10, SSD1306_WHITE);
    }
    else
    {
        //Dunkler Hintergrund
    }
    this_panel.setTextColor((IS_SELECTED && (!IS_EDITING)) ? SSD1306_BLACK : SSD1306_WHITE);
    this_panel.setCursor(OLED_MARGIN_X_1, ROW_Y);
    this_panel.write((const uint8_t*)CP_ROW->arrLeft, strnlen(CP_ROW->arrLeft, (size_t)LEFT_LENGTH_MAX));
    this_panel.setTextColor(IS_SELECTED ? SSD1306_BLACK : SSD1306_WHITE);
    this_panel.setCursor(VALUE_X, ROW_Y);
    this_panel.print(CP_ROW->arrRight);
}

/**
 * @brief  Zeichnet den Scrollbalken rechts neben den Zeilen.
 * @param  FIRST_ROW  Oberste sichtbare Zeile.
 * @param  ROW_COUNT  Zeilen der Liste, mehr als OLED_ROW_COUNT_4.
 */
static void this_renderScrollbar(const uint8_t FIRST_ROW, const uint8_t ROW_COUNT)
{
    const int16_t THUMB_HEIGHT = (int16_t)max((OLED_SCROLLBAR_HEIGHT_44 * OLED_ROW_COUNT_4) / ROW_COUNT, OLED_SCROLLBAR_WIDTH_3);
    const int16_t THUMB_Y      = (int16_t)(OLED_SCROLLBAR_Y_12 + (((OLED_SCROLLBAR_HEIGHT_44 - THUMB_HEIGHT) * FIRST_ROW) / (ROW_COUNT - OLED_ROW_COUNT_4)));

    this_panel.drawFastVLine((OLED_SCROLLBAR_X_125 + 1), OLED_SCROLLBAR_Y_12, OLED_SCROLLBAR_HEIGHT_44, SSD1306_WHITE);
    this_panel.fillRect(OLED_SCROLLBAR_X_125, THUMB_Y, OLED_SCROLLBAR_WIDTH_3, THUMB_HEIGHT, SSD1306_WHITE);
}

/**
 * @brief  Zeichnet die Punktleiste, die aktuelle Seite ausgefuellt.
 * @param  PAGE_INDEX  Aktuelle Seite.
 * @param  PAGE_COUNT  Anzahl Seiten, 0 = keine Leiste.
 */
static void this_renderDots(const uint8_t PAGE_INDEX, const uint8_t PAGE_COUNT)
{
    const int16_t BAR_WIDTH = (int16_t)((PAGE_COUNT * OLED_DOT_DISTANCE_8) - (OLED_DOT_DISTANCE_8 - OLED_DOT_SIZE_4));
    const int16_t FIRST_X   = (int16_t)((OLED_WIDTH_128 - BAR_WIDTH) / 2);

    for(uint8_t dotIndex = 0; dotIndex < PAGE_COUNT; dotIndex++)
    {
        const int16_t DOT_X = (int16_t)(FIRST_X + (dotIndex * OLED_DOT_DISTANCE_8));
        if(PAGE_INDEX == dotIndex)
        {
            this_panel.fillRect(DOT_X, OLED_DOT_Y_59, OLED_DOT_SIZE_4, OLED_DOT_SIZE_4, SSD1306_WHITE);
        }
        else
        {
            this_panel.drawRect(DOT_X, OLED_DOT_Y_59, OLED_DOT_SIZE_4, OLED_DOT_SIZE_4, SSD1306_WHITE);
        }
    }
}

/**
 * @brief  Sendet eine Kachel und gibt den Bus danach fuer eine Tick-Periode frei.
 * @param  TILE  Kachel 0..127.
 * @return TRUE, wenn das Display alle Transfers bestaetigt hat.
 */
static bool this_sendTile(const uint8_t TILE)
{
    const uint8_t PAGE   = (uint8_t)(TILE / OLED_TILES_PER_PAGE_16);
    const uint8_t COLUMN = (uint8_t)((TILE % OLED_TILES_PER_PAGE_16) * OLED_TILE_BYTES_8);
    const uint8_t ARR_COMMANDS[OLED_TILE_COMMAND_COUNT_3] =
    {
        (uint8_t)(OLED_COMMAND_SET_PAGE | PAGE),
        (uint8_t)(OLED_COMMAND_COLUMN_LOW | (COLUMN & OLED_COLUMN_LOW_MASK)),
        (uint8_t)(OLED_COMMAND_COLUMN_HIGH | (COLUMN >> OLED_COLUMN_HIGH_SHIFT_4)),
    };

    const bool IS_SENT = (this_transfer(OLED_CONTROL_COMMAND, ARR_COMMANDS, OLED_TILE_COMMAND_COUNT_3)
                       && this_transfer(OLED_CONTROL_DATA, &this_panel.getBuffer()[TILE * OLED_TILE_BYTES_8], OLED_TILE_BYTES_8));
    vTaskDelay(1);
    return IS_SENT;
}

/**
 * @brief  Fuehrt einen I2C-Transfer mit erhoehter Prioritaet aus.
 *         Wire haelt seine Sperre von beginTransmission() bis endTransmission(). Kaeme der Display-Task dazwischen
 *         nicht an die Reihe, wartete das DIN11-ECM mehrere Millisekunden auf den Bus. Auch das RS485-Senden
 *         (Prioritaet 2, wartet aktiv) darf ihn nicht aufhalten; waehrend der Bytes auf dem Bus laeuft es weiter.
 * @param  CONTROL     OLED_CONTROL_COMMAND oder OLED_CONTROL_DATA.
 * @param  CP_DATA     Zu sendende Bytes.
 * @param  BYTE_COUNT  Anzahl Bytes.
 * @return TRUE, wenn das Display den Transfer bestaetigt hat.
 */
static bool this_transfer(const uint8_t CONTROL, const uint8_t* const CP_DATA, const uint8_t BYTE_COUNT)
{
    vTaskPrioritySet(NULL, OLED_TRANSFER_PRIORITY_3);
    Wire.beginTransmission(OLED_I2C_ADDRESS_0x3C);
    Wire.write(CONTROL);
    Wire.write(CP_DATA, BYTE_COUNT);
    const bool IS_SENT = (0 == Wire.endTransmission());
    vTaskPrioritySet(NULL, OLED_TASK_PRIORITY_1);
    return IS_SENT;
}
