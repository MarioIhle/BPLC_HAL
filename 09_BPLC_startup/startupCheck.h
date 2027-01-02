/**
 * @file    startupCheck.h
 * @brief   Ablauf der Startanzeige: HAL, Karten, COM und APP melden nacheinander ihr Ergebnis.
 *
 *          Die Anzeige laeuft neben dem Start her und verzoegert ihn nicht. Der Aufrufer liefert je Durchlauf
 *          den aktuellen Zustand aller Module, spielt zu jedem neuen Ergebnis den Ton und zeigt die Liste an.
 */
#ifndef STARTUP_CHECK_H
#define STARTUP_CHECK_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define STARTUP_TIMEOUT_MS_10000        10000u  ///< So lange darf ein Modul nach dem Setup auf sich warten lassen
#define STARTUP_STEP_MS_300             300u    ///< Abstand zum naechsten Ergebnis, laenger als der Ton eines Moduls
#define STARTUP_STEP_FAULT_MS_800       800u    ///< Abstand nach einem Fehler, laenger als der Fehlerton
#define STARTUP_RESULT_MS_1500          1500u   ///< Anzeige nach dem letzten Ergebnis

typedef enum
{
    STARTUP_MODULE_HAL,
    STARTUP_MODULE_CARDS,
    STARTUP_MODULE_COM,
    STARTUP_MODULE_APP,
    STARTUP_MODULE_COUNT,
} eStartupModule_t;

typedef enum
{
    STARTUP_STATE_WAITING,
    STARTUP_STATE_OK,
    STARTUP_STATE_OFF,      ///< Nicht vorhanden oder nicht aktiv, ohne Ton
    STARTUP_STATE_FAULT,
} eStartupState_t;

typedef struct
{
    uint32_t        now_ms;
    bool            isSetupFinished;    ///< Alle Karten und Ports sind zugeordnet, ab hier laeuft die Wartezeit
    bool            isAbortRequested;   ///< Anzeige sofort beenden
    eStartupState_t arrObserved[STARTUP_MODULE_COUNT];
} sStartupInput_t;

typedef struct
{
    bool                isResultNew;    ///< module und state gelten nur dann
    eStartupModule_t    module;
    eStartupState_t     state;
    bool                isFinished;     ///< Einmalig beim Ende der Anzeige
} sStartupOutput_t;

typedef struct
{
    bool            isActive;
    uint8_t         moduleIndex;        ///< Modul, auf dessen Ergebnis gewartet wird, STARTUP_MODULE_COUNT = alle fertig
    eStartupState_t arrStates[STARTUP_MODULE_COUNT];
    uint32_t        nextStep_ms;
    bool            isSetupFinished;
    uint32_t        setupFinished_ms;
} sStartupCheck_t;

/**
 * @brief  Startet die Anzeige.
 * @param  cp_check  Zustand der Anzeige.
 * @param  NOW_MS    Aktuelle Zeit.
 */
void startupCheck_init(volatile sStartupCheck_t* const cp_check, const uint32_t NOW_MS);

/**
 * @brief  Wertet das naechste Modul aus.
 * @param  cp_check   Zustand der Anzeige, wird fortgeschrieben.
 * @param  CP_INPUT   Aktuelle Zustaende der Module.
 * @param  cp_output  Neues Ergebnis und Ende der Anzeige.
 */
void startupCheck_tick(volatile sStartupCheck_t* const cp_check, const sStartupInput_t* const CP_INPUT, volatile sStartupOutput_t* const cp_output);

#ifdef __cplusplus
}
#endif

#endif
