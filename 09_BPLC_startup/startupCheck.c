/**
 * @file    startupCheck.c
 * @brief   Ablauf der Startanzeige, siehe startupCheck.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "startupCheck.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
static eStartupState_t  this_evaluate   (const volatile sStartupCheck_t* const CP_CHECK, const sStartupInput_t* const CP_INPUT);
static uint32_t         this_getPause   (const uint8_t MODULE, const eStartupState_t STATE);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void startupCheck_init(volatile sStartupCheck_t* const cp_check, const uint32_t NOW_MS)
{
    cp_check->isActive          = true;
    cp_check->moduleIndex       = 0;
    cp_check->nextStep_ms       = NOW_MS;
    cp_check->isSetupFinished   = false;
    cp_check->setupFinished_ms  = NOW_MS;
    for(uint8_t moduleIndex = 0; moduleIndex < STARTUP_MODULE_COUNT; moduleIndex++)
    {
        cp_check->arrStates[moduleIndex] = STARTUP_STATE_WAITING;
    }
}

void startupCheck_tick(volatile sStartupCheck_t* const cp_check, const sStartupInput_t* const CP_INPUT, volatile sStartupOutput_t* const cp_output)
{
    cp_output->isResultNew  = false;
    cp_output->module       = STARTUP_MODULE_HAL;
    cp_output->state        = STARTUP_STATE_WAITING;
    cp_output->isFinished   = false;

    if(CP_INPUT->isSetupFinished && (!cp_check->isSetupFinished))
    {
        cp_check->isSetupFinished  = true;
        cp_check->setupFinished_ms = CP_INPUT->now_ms;
    }
    else
    {
        //Setup laeuft noch oder Wartezeit laeuft schon
    }

    const bool IS_STEP_DUE      = (0 <= (int32_t)(CP_INPUT->now_ms - cp_check->nextStep_ms));
    const bool IS_ALL_CHECKED   = (STARTUP_MODULE_COUNT <= cp_check->moduleIndex);

    if(!cp_check->isActive)
    {
        //Anzeige schon beendet
    }
    else if(CP_INPUT->isAbortRequested || (IS_ALL_CHECKED && IS_STEP_DUE))
    {
        cp_check->isActive      = false;
        cp_output->isFinished   = true;
    }
    else if(IS_STEP_DUE)
    {
        const uint8_t           MODULE  = cp_check->moduleIndex;
        const eStartupState_t   STATE   = this_evaluate(cp_check, CP_INPUT);
        if(STARTUP_STATE_WAITING != STATE)
        {
            cp_check->arrStates[MODULE] = STATE;
            cp_check->moduleIndex       = (uint8_t)(MODULE + 1u);
            cp_check->nextStep_ms       = (CP_INPUT->now_ms + this_getPause(MODULE, STATE));
            cp_output->isResultNew      = true;
            cp_output->module           = (eStartupModule_t)MODULE;
            cp_output->state            = STATE;
        }
        else
        {
            //Modul noch nicht bereit
        }
    }
    else
    {
        //Ton des letzten Ergebnisses ausspielen lassen
    }
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Bewertet das aktuelle Modul, nach der Wartezeit auch ohne Meldung.
 * @param  CP_CHECK  Zustand der Anzeige.
 * @param  CP_INPUT  Aktuelle Zustaende der Module.
 * @return Ergebnis oder STARTUP_STATE_WAITING.
 */
static eStartupState_t this_evaluate(const volatile sStartupCheck_t* const CP_CHECK, const sStartupInput_t* const CP_INPUT)
{
    eStartupState_t state       = CP_INPUT->arrObserved[CP_CHECK->moduleIndex];
    const bool      IS_TIME_UP  = (STARTUP_TIMEOUT_MS_10000 <= (uint32_t)(CP_INPUT->now_ms - CP_CHECK->setupFinished_ms));
    const bool      IS_TIMEOUT  = (CP_CHECK->isSetupFinished && IS_TIME_UP && (STARTUP_STATE_WAITING == state));

    if(IS_TIMEOUT)
    {
        //Ohne Bus ist eine Stoerung, eine nicht laufende Applikation kann gewollt sein
        state = (STARTUP_MODULE_APP == CP_CHECK->moduleIndex) ? STARTUP_STATE_OFF : STARTUP_STATE_FAULT;
    }
    else
    {
        //Gemeldeter Zustand gilt
    }
    return state;
}

/**
 * @brief  Liefert den Abstand zum naechsten Schritt, damit sich die Toene nicht ueberlagern.
 * @param  MODULE  Gerade bewertetes Modul.
 * @param  STATE   Ergebnis.
 * @return Abstand in ms.
 */
static uint32_t this_getPause(const uint8_t MODULE, const eStartupState_t STATE)
{
    const bool  IS_LAST     = (STARTUP_MODULE_APP == MODULE);
    const bool  IS_FAULT    = (STARTUP_STATE_FAULT == STATE);
    return IS_LAST ? STARTUP_RESULT_MS_1500 : (IS_FAULT ? STARTUP_STEP_FAULT_MS_800 : STARTUP_STEP_MS_300);
}
