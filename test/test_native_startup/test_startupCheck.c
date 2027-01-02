/**
 * @file    test_startupCheck.c
 * @brief   PC-Test der Startanzeige: Reihenfolge, Wartezeit, Fehler, Abbruch.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          gcc -std=c99 -Wall -Wextra -Wconversion -I09_BPLC_startup
 *              test/test_native_startup/test_startupCheck.c 09_BPLC_startup/startupCheck.c -o test_startupCheck
 */
#include "startupCheck.h"

#include <stdio.h>
#include <string.h>

#define TICK_MS_5       5u
#define RUN_MS_20000    20000u

static int this_failCount = 0;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

typedef struct
{
    uint8_t         resultCount;
    eStartupState_t arrStates[STARTUP_MODULE_COUNT];
    uint32_t        arrTimes_ms[STARTUP_MODULE_COUNT];
    uint32_t        finished_ms;
    uint8_t         finishCount;
} sRun_t;

/** Laesst die Anzeige laufen; der Bus kommt nach COM_READY_MS, das Setup endet nach 500 ms */
static sRun_t this_run(const sStartupInput_t* const CP_INPUT, const uint32_t COM_READY_MS)
{
    sStartupCheck_t check;
    sRun_t          run;
    memset(&run, 0, sizeof(run));
    startupCheck_init(&check, 0);

    for(uint32_t now_ms = 0; now_ms < RUN_MS_20000; now_ms += TICK_MS_5)
    {
        sStartupInput_t  input = *CP_INPUT;
        sStartupOutput_t output;
        input.now_ms            = now_ms;
        input.isSetupFinished   = (500u <= now_ms);
        if(!input.isSetupFinished)
        {
            input.arrObserved[STARTUP_MODULE_CARDS] = STARTUP_STATE_WAITING;
            input.arrObserved[STARTUP_MODULE_APP]   = STARTUP_STATE_WAITING;
        }
        if(COM_READY_MS > now_ms)
        {
            input.arrObserved[STARTUP_MODULE_COM] = STARTUP_STATE_WAITING;
        }
        startupCheck_tick(&check, &input, &output);
        if(output.isResultNew)
        {
            M_CHECK(run.resultCount == (uint8_t)output.module);
            run.arrStates[output.module]   = output.state;
            run.arrTimes_ms[output.module] = now_ms;
            run.resultCount++;
        }
        if(output.isFinished)
        {
            run.finished_ms = now_ms;
            run.finishCount++;
        }
    }
    M_CHECK(!check.isActive);
    M_CHECK(1u == run.finishCount);
    return run;
}

static void this_testAllOk(void)
{
    const sStartupInput_t INPUT = {0, false, false, {STARTUP_STATE_OK, STARTUP_STATE_OK, STARTUP_STATE_OK, STARTUP_STATE_OK}};
    const sRun_t RUN = this_run(&INPUT, 2000u);
    M_CHECK(4u == RUN.resultCount);
    M_CHECK(0u == RUN.arrTimes_ms[STARTUP_MODULE_HAL]);
    M_CHECK(500u == RUN.arrTimes_ms[STARTUP_MODULE_CARDS]);
    M_CHECK(2000u == RUN.arrTimes_ms[STARTUP_MODULE_COM]);
    M_CHECK(2300u == RUN.arrTimes_ms[STARTUP_MODULE_APP]);
    M_CHECK(3800u == RUN.finished_ms);
}

static void this_testNoBusAndNoApp(void)
{
    const sStartupInput_t INPUT = {0, false, false, {STARTUP_STATE_OK, STARTUP_STATE_OFF, STARTUP_STATE_OK, STARTUP_STATE_WAITING}};
    const sRun_t RUN = this_run(&INPUT, RUN_MS_20000);
    M_CHECK(STARTUP_STATE_OFF == RUN.arrStates[STARTUP_MODULE_CARDS]);
    M_CHECK(STARTUP_STATE_FAULT == RUN.arrStates[STARTUP_MODULE_COM]);
    M_CHECK(10500u == RUN.arrTimes_ms[STARTUP_MODULE_COM]);
    M_CHECK(STARTUP_STATE_OFF == RUN.arrStates[STARTUP_MODULE_APP]);
    M_CHECK(11300u == RUN.arrTimes_ms[STARTUP_MODULE_APP]);
}

static void this_testAbort(void)
{
    const sStartupInput_t INPUT = {0, false, true, {STARTUP_STATE_OK, STARTUP_STATE_OK, STARTUP_STATE_OK, STARTUP_STATE_OK}};
    const sRun_t RUN = this_run(&INPUT, 0u);
    M_CHECK(0u == RUN.resultCount);
    M_CHECK(0u == RUN.finished_ms);
}

int main(void)
{
    this_testAllOk();
    this_testNoBusAndNoApp();
    this_testAbort();
    printf("%s\n", (0 == this_failCount) ? "startupCheck: alle Tests OK" : "startupCheck: FEHLER");
    return this_failCount;
}
