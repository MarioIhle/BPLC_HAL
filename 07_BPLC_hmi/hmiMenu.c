/**
 * @file    hmiMenu.c
 * @brief   Menuelogik des Onboard-HMI, siehe hmiMenu.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "hmiMenu.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define SINGLE_ROW_1    1u

/** Auswertung des Tasters in einem Durchlauf */
typedef enum
{
    BUTTON_ACTION_NONE,
    BUTTON_ACTION_DOWN,     ///< Gerade gedrueckt, Dauer noch offen
    BUTTON_ACTION_SHORT,
    BUTTON_ACTION_LONG,
} eButtonAction_t;

static eButtonAction_t  this_readButton     (volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT);
static void             this_checkSelection (volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT);
static void             this_scroll         (volatile sHmiMenu_t* const cp_menu);
static void             this_turn           (volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output);
static void             this_shortPress     (volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output);
static void             this_longPress      (volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output);
static void             this_leaveEdit      (volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT);
static eHmiPage_t       this_getNextPage    (const eHmiPage_t PAGE, const int8_t STEP, const sHmiMenuInput_t* const CP_INPUT);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void hmiMenu_init(volatile sHmiMenu_t* const cp_menu, const uint32_t NOW_MS)
{
    cp_menu->state                  = HMI_MENU_STATE_BROWSE;
    cp_menu->page                   = HMI_PAGE_STATUS;
    cp_menu->selectedRow            = 0;
    cp_menu->isDisplayOn            = true;
    cp_menu->lastInput_ms           = NOW_MS;
    cp_menu->isExtended             = false;
    cp_menu->extendStart_ms         = NOW_MS;
    //Vor dem ersten Einlesen meldet der Taster "gedrueckt": erst nach einem Loslassen gilt ein Druck
    cp_menu->button.wasDown         = true;
    cp_menu->button.isConsumed      = true;
    cp_menu->button.pressStart_ms   = NOW_MS;
}

void hmiMenu_tick(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output)
{
    cp_output->event        = HMI_MENU_EVENT_NONE;
    cp_output->editStep     = 0;
    cp_output->isTurned     = (0 != CP_INPUT->turnStep);
    cp_output->isPressed    = false;

    this_checkSelection(cp_menu, CP_INPUT);

    const eButtonAction_t   BUTTON_ACTION   = this_readButton(cp_menu, CP_INPUT);
    const bool              IS_OPERATED     = ((0 != CP_INPUT->turnStep) || (BUTTON_ACTION_NONE != BUTTON_ACTION));
    const bool              WAS_DISPLAY_ON  = cp_menu->isDisplayOn;

    if(IS_OPERATED || CP_INPUT->isWakeRequested)
    {
        cp_menu->lastInput_ms = CP_INPUT->now_ms;
        cp_menu->isDisplayOn  = true;
    }
    else
    {
        //Keine Bedienung
    }

    //Einmalig: nach Ablauf gilt wieder die normale Zeit
    const bool IS_EXTENSION_OVER = (HMI_MENU_EXTENDED_ON_MS_300000 <= (uint32_t)(CP_INPUT->now_ms - cp_menu->extendStart_ms));
    cp_menu->isExtended = (cp_menu->isExtended && (!IS_EXTENSION_OVER));

    const bool IS_INPUT_OLD = (HMI_MENU_DISPLAY_TIMEOUT_MS_60000 <= (uint32_t)(CP_INPUT->now_ms - cp_menu->lastInput_ms));
    const bool IS_TIMEOUT   = (IS_INPUT_OLD && (!cp_menu->isExtended));

    if(!WAS_DISPLAY_ON)
    {
        //Die erste Eingabe weckt nur das Display, auch das Loslassen danach loest nichts aus
        if(IS_OPERATED)
        {
            cp_menu->button.isConsumed = true;
        }
        else
        {
            //Bleibt dunkel oder wurde ohne Bedienung geweckt
        }
    }
    else if(IS_TIMEOUT)
    {
        //Angefangene Eingabe verwerfen, damit spaeter kein Druck einen alten Wert uebernimmt
        cp_menu->isDisplayOn = false;
        cp_menu->state       = HMI_MENU_STATE_BROWSE;
        cp_menu->selectedRow = 0;
    }
    else if(BUTTON_ACTION_SHORT == BUTTON_ACTION)
    {
        cp_output->isPressed = true;
        this_shortPress(cp_menu, CP_INPUT, cp_output);
    }
    else if(BUTTON_ACTION_LONG == BUTTON_ACTION)
    {
        cp_output->isPressed = true;
        this_longPress(cp_menu, CP_INPUT, cp_output);
    }
    else if(0 != CP_INPUT->turnStep)
    {
        this_turn(cp_menu, CP_INPUT, cp_output);
    }
    else
    {
        //Keine auswertbare Eingabe
    }
    this_scroll(cp_menu);
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Unterscheidet kurzen und langen Druck. Der lange Druck gilt schon waehrend des Haltens.
 * @param  cp_menu   Menuezustand.
 * @param  CP_INPUT  Eingaben.
 * @return Auswertung des Tasters.
 */
static eButtonAction_t this_readButton(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT)
{
    eButtonAction_t action          = BUTTON_ACTION_NONE;
    const bool      IS_NEW_PRESS    = (CP_INPUT->isButtonDown && (!cp_menu->button.wasDown));
    const bool      IS_HELD         = (CP_INPUT->isButtonDown && cp_menu->button.wasDown && (!cp_menu->button.isConsumed));
    const bool      IS_RELEASED     = ((!CP_INPUT->isButtonDown) && cp_menu->button.wasDown && (!cp_menu->button.isConsumed));

    if(IS_NEW_PRESS)
    {
        cp_menu->button.pressStart_ms = CP_INPUT->now_ms;
        cp_menu->button.isConsumed    = false;
        action = BUTTON_ACTION_DOWN;
    }
    else if(IS_HELD && (HMI_MENU_LONG_PRESS_MS_600 <= (uint32_t)(CP_INPUT->now_ms - cp_menu->button.pressStart_ms)))
    {
        cp_menu->button.isConsumed = true;
        action = BUTTON_ACTION_LONG;
    }
    else if(IS_RELEASED)
    {
        action = BUTTON_ACTION_SHORT;
    }
    else
    {
        //Taster unveraendert oder Druck schon ausgewertet
    }
    cp_menu->button.wasDown = CP_INPUT->isButtonDown;
    return action;
}

/**
 * @brief  Haelt Seite und Zeile gueltig, wenn Seiten verschwinden oder Listen kuerzer werden.
 * @param  cp_menu   Menuezustand.
 * @param  CP_INPUT  Aktuelle Seitendaten.
 */
static void this_checkSelection(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT)
{
    if(!CP_INPUT->arrPages[cp_menu->page].isVisible)
    {
        cp_menu->page        = HMI_PAGE_STATUS;
        cp_menu->state       = HMI_MENU_STATE_BROWSE;
        cp_menu->selectedRow = 0;
    }
    else
    {
        const uint8_t ROW_COUNT = CP_INPUT->arrPages[cp_menu->page].rowCount;
        if(0 == ROW_COUNT)
        {
            cp_menu->state       = HMI_MENU_STATE_BROWSE;
            cp_menu->selectedRow = 0;
        }
        else if(ROW_COUNT < cp_menu->selectedRow)
        {
            cp_menu->selectedRow = ROW_COUNT;
        }
        else
        {
            //Auswahl gueltig
        }
    }
}

/**
 * @brief  Verschiebt den sichtbaren Ausschnitt nur so weit, dass die gewaehlte Zeile darin liegt.
 * @param  cp_menu  Menuezustand.
 */
static void this_scroll(volatile sHmiMenu_t* const cp_menu)
{
    if(cp_menu->selectedRow < cp_menu->firstRow)
    {
        cp_menu->firstRow = cp_menu->selectedRow;
    }
    else if((cp_menu->firstRow + HMI_MENU_VISIBLE_ROWS_4) <= cp_menu->selectedRow)
    {
        cp_menu->firstRow = (uint8_t)(cp_menu->selectedRow - HMI_MENU_VISIBLE_ROWS_4 + 1u);
    }
    else
    {
        //Zeile ist sichtbar
    }
}

/**
 * @brief  Verarbeitet eine Rastung je nach Ebene.
 */
static void this_turn(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output)
{
    switch(cp_menu->state)
    {
        case HMI_MENU_STATE_EDIT:
            cp_output->event    = HMI_MENU_EVENT_EDIT_STEP;
            cp_output->editStep = CP_INPUT->turnStep;
        break;

        case HMI_MENU_STATE_OPEN:
        {
            const int16_t LAST_ROW   = (int16_t)CP_INPUT->arrPages[cp_menu->page].rowCount;
            const int16_t TARGET_ROW = (int16_t)(cp_menu->selectedRow + CP_INPUT->turnStep);
            const bool    IS_VALID   = ((0 <= TARGET_ROW) && (LAST_ROW >= TARGET_ROW));
            if(IS_VALID)
            {
                cp_menu->selectedRow = (uint8_t)TARGET_ROW;
            }
            else
            {
                //Am Anfang oder Ende der Liste stehen bleiben
            }
        }
        break;

        case HMI_MENU_STATE_BROWSE:
        default:
            cp_menu->page        = this_getNextPage(cp_menu->page, CP_INPUT->turnStep, CP_INPUT);
            cp_menu->selectedRow = 0;
        break;
    }
}

/**
 * @brief  Verarbeitet einen kurzen Druck je nach Ebene und Seitentyp.
 */
static void this_shortPress(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output)
{
    const uint8_t           ROW_COUNT       = CP_INPUT->arrPages[cp_menu->page].rowCount;
    const eHmiPageType_t    PAGE_TYPE       = CP_INPUT->arrPages[cp_menu->page].type;
    const bool              IS_EDITABLE     = (HMI_PAGE_TYPE_EDITABLE == PAGE_TYPE);
    const bool              IS_SINGLE_EDIT  = (IS_EDITABLE && (SINGLE_ROW_1 == ROW_COUNT));

    switch(cp_menu->state)
    {
        case HMI_MENU_STATE_EDIT:
            cp_output->event = HMI_MENU_EVENT_EDIT_CONFIRM;
            this_leaveEdit(cp_menu, CP_INPUT);
        break;

        case HMI_MENU_STATE_OPEN:
            if(HMI_MENU_BACK_ROW == cp_menu->selectedRow)
            {
                cp_menu->state       = HMI_MENU_STATE_BROWSE;
                cp_menu->selectedRow = 0;
            }
            else if(IS_EDITABLE)
            {
                cp_menu->state   = HMI_MENU_STATE_EDIT;
                cp_output->event = HMI_MENU_EVENT_EDIT_START;
            }
            else if(HMI_PAGE_TYPE_ACTION == PAGE_TYPE)
            {
                cp_menu->state       = HMI_MENU_STATE_BROWSE;
                cp_menu->selectedRow = 0;
                cp_output->event     = HMI_MENU_EVENT_ACTION;
            }
            else
            {
                //Nur Anzeige
            }
        break;

        case HMI_MENU_STATE_BROWSE:
        default:
            if(IS_SINGLE_EDIT)
            {
                cp_menu->state   = HMI_MENU_STATE_EDIT;
                cp_output->event = HMI_MENU_EVENT_EDIT_START;
            }
            else if(0 < ROW_COUNT)
            {
                cp_menu->state       = HMI_MENU_STATE_OPEN;
                cp_menu->selectedRow = HMI_MENU_FIRST_ENTRY_ROW_1;
            }
            else
            {
                //Leere Seite
            }
        break;
    }
}

/**
 * @brief  Verarbeitet einen langen Druck: verwirft eine Bearbeitung, sonst bleibt das Display einmalig laenger an.
 */
static void this_longPress(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output)
{
    if(HMI_MENU_STATE_EDIT == cp_menu->state)
    {
        this_leaveEdit(cp_menu, CP_INPUT);
    }
    else
    {
        cp_menu->isExtended     = true;
        cp_menu->extendStart_ms = CP_INPUT->now_ms;
        cp_output->event        = HMI_MENU_EVENT_DISPLAY_EXTENDED;
    }
}

/**
 * @brief  Verlaesst EDIT: zur Zeilenauswahl, bei nur einer Zeile direkt zum Blaettern.
 */
static void this_leaveEdit(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT)
{
    const bool IS_SINGLE_ROW = (SINGLE_ROW_1 == CP_INPUT->arrPages[cp_menu->page].rowCount);
    cp_menu->state = IS_SINGLE_ROW ? HMI_MENU_STATE_BROWSE : HMI_MENU_STATE_OPEN;
}

/**
 * @brief  Sucht reihum die naechste sichtbare Seite.
 * @param  PAGE      Aktuelle Seite.
 * @param  STEP      +1 vorwaerts, -1 rueckwaerts.
 * @param  CP_INPUT  Aktuelle Seitendaten.
 * @return Naechste sichtbare Seite, PAGE wenn es keine andere gibt.
 */
static eHmiPage_t this_getNextPage(const eHmiPage_t PAGE, const int8_t STEP, const sHmiMenuInput_t* const CP_INPUT)
{
    const int8_t    PAGE_COUNT  = (int8_t)HMI_PAGE_COUNT;
    int8_t          page        = (int8_t)PAGE;
    int8_t          checkedCount = 0;
    bool            isFound     = false;

    while((PAGE_COUNT > checkedCount) && (!isFound))
    {
        page    = (int8_t)((page + STEP + PAGE_COUNT) % PAGE_COUNT);
        isFound = CP_INPUT->arrPages[page].isVisible;
        checkedCount++;
    }
    return isFound ? (eHmiPage_t)page : PAGE;
}
