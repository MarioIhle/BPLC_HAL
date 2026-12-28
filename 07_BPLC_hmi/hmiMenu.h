/**
 * @file    hmiMenu.h
 * @brief   Menuelogik des Onboard-HMI: Seiten, Zeilenauswahl, Bearbeiten und Ruhezustand, ohne Hardwarezugriff.
 *
 *          BROWSE: Drehen blaettert durch die sichtbaren Seiten, kurz druecken oeffnet die Seite.
 *          OPEN:   Drehen waehlt eine Zeile, kurz druecken bearbeitet sie oder loest die Aktion der Seite aus.
 *          EDIT:   Drehen aendert den Wert, kurz druecken uebernimmt ihn.
 *          Eine geoeffnete Liste beginnt mit der Zeile "Zurueck", danach folgen die Eintraege der Seite.
 *          Lang druecken verwirft in EDIT die Aenderung, sonst bleibt das Display einmalig 5 Minuten an.
 *          Eine bearbeitbare Seite mit nur einer Zeile wechselt beim Oeffnen direkt nach EDIT.
 */
#ifndef HMI_MENU_H
#define HMI_MENU_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define HMI_MENU_VISIBLE_ROWS_4             4u      ///< Zeilen einer Liste, die gleichzeitig auf das Display passen
#define HMI_MENU_BACK_ROW                   0u      ///< Zeile "Zurueck" der geoeffneten Liste
#define HMI_MENU_FIRST_ENTRY_ROW_1          1u      ///< Zeile des ersten Eintrags der geoeffneten Liste
#define HMI_MENU_LONG_PRESS_MS_600          600u
#define HMI_MENU_DISPLAY_TIMEOUT_MS_60000   60000u  ///< Ohne Eingabe geht das Display danach aus
#define HMI_MENU_EXTENDED_ON_MS_300000      300000u ///< Einmalige Verlaengerung nach langem Druck

typedef enum
{
    HMI_PAGE_STATUS,
    HMI_PAGE_VALUES,
    HMI_PAGE_NETWORK,
    HMI_PAGE_ERRORS,
    HMI_PAGE_SYSTEM,
    HMI_PAGE_VDIP,
    HMI_PAGE_SETTINGS,
    HMI_PAGE_COUNT,
} eHmiPage_t;

/** Wirkung eines kurzen Drucks auf eine Zeile der geoeffneten Seite */
typedef enum
{
    HMI_PAGE_TYPE_READ_ONLY,    ///< Nur blaettern
    HMI_PAGE_TYPE_EDITABLE,     ///< Zeile bearbeiten
    HMI_PAGE_TYPE_ACTION,       ///< Aktion der Seite ausloesen, danach zurueck nach BROWSE
} eHmiPageType_t;

typedef enum
{
    HMI_MENU_STATE_BROWSE,
    HMI_MENU_STATE_OPEN,
    HMI_MENU_STATE_EDIT,
} eHmiMenuState_t;

typedef enum
{
    HMI_MENU_EVENT_NONE,
    HMI_MENU_EVENT_EDIT_START,      ///< Aktuellen Wert der Zeile zum Bearbeiten laden
    HMI_MENU_EVENT_EDIT_STEP,       ///< Bearbeiteten Wert um editStep aendern
    HMI_MENU_EVENT_EDIT_CONFIRM,    ///< Bearbeiteten Wert uebernehmen
    HMI_MENU_EVENT_ACTION,          ///< Aktion der Seite ausfuehren
    HMI_MENU_EVENT_DISPLAY_EXTENDED,    ///< Display bleibt laenger an, Rueckmeldung zeigen
} eHmiMenuEvent_t;

typedef struct
{
    bool            isVisible;
    uint8_t         rowCount;       ///< Eintraege ohne "Zurueck", 0: Seite laesst sich nicht oeffnen
    eHmiPageType_t  type;
} sHmiPageInfo_t;

typedef struct
{
    uint32_t        now_ms;
    int8_t          turnStep;           ///< +1 rechts, -1 links, 0 keine Rastung
    bool            isButtonDown;       ///< Entprellter Taster
    bool            isWakeRequested;    ///< Display einschalten, zum Beispiel bei einem neuen Fehler
    sHmiPageInfo_t  arrPages[HMI_PAGE_COUNT];
} sHmiMenuInput_t;

typedef struct
{
    eHmiMenuEvent_t event;
    int8_t          editStep;           ///< Nur bei HMI_MENU_EVENT_EDIT_STEP
    bool            isTurned;           ///< Rastung in diesem Durchlauf, fuer den Bedienton
    bool            isPressed;          ///< Kurzer oder langer Druck erkannt, fuer den Bedienton
} sHmiMenuOutput_t;

typedef struct
{
    eHmiMenuState_t state;
    eHmiPage_t      page;
    uint8_t         selectedRow;        ///< Zeile der geoeffneten Liste, HMI_MENU_BACK_ROW = "Zurueck", beim Blaettern 0
    uint8_t         firstRow;           ///< Oberste sichtbare Zeile der geoeffneten Liste
    bool            isDisplayOn;
    uint32_t        lastInput_ms;
    bool            isExtended;         ///< Einmalige Verlaengerung laeuft
    uint32_t        extendStart_ms;

    struct
    {
        bool        wasDown;
        bool        isConsumed;         ///< Druck ist schon ausgewertet, das Loslassen bleibt ohne Wirkung
        uint32_t    pressStart_ms;
    } button;
} sHmiMenu_t;

/**
 * @brief  Startet auf der Statusseite mit eingeschaltetem Display.
 * @param  cp_menu  Menuezustand.
 * @param  NOW_MS   Aktuelle Zeit.
 */
void hmiMenu_init(volatile sHmiMenu_t* const cp_menu, const uint32_t NOW_MS);

/**
 * @brief  Wertet die Eingaben eines Durchlaufs aus.
 * @param  cp_menu    Menuezustand, wird fortgeschrieben.
 * @param  CP_INPUT   Eingaben und aktuelle Seitendaten.
 * @param  cp_output  Ereignis fuer den Aufrufer, gilt fuer page und selectedRow aus cp_menu.
 */
void hmiMenu_tick(volatile sHmiMenu_t* const cp_menu, const sHmiMenuInput_t* const CP_INPUT, volatile sHmiMenuOutput_t* const cp_output);

#ifdef __cplusplus
}
#endif

#endif
