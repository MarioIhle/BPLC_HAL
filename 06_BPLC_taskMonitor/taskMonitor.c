/**
 * @file    taskMonitor.c
 * @brief   Laufzeitmessung der BPLC-Tasks, siehe taskMonitor.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "taskMonitor.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
/** Messwerte eines Tasks, geschrieben vom Task selbst, gelesen von der Abfrage */
typedef struct
{
    TaskHandle_t    handle;
    char            arrName[TASK_MONITOR_NAME_LENGTH_20];
    int64_t         lastCycleStart_us;
    uint64_t        cycleSum_us;
    uint32_t        cycleCount;
    uint32_t        maxCycle_us;
} sTaskSlot_t;

typedef struct
{
    portMUX_TYPE    lock;
    uint8_t         slotCount;
    sTaskSlot_t     arrSlots[TASK_MONITOR_SLOT_COUNT_8];
} sTaskMonitor_t;

static sTaskMonitor_t this_taskMonitor = { portMUX_INITIALIZER_UNLOCKED, 0, {{0}} };

static void this_readTask(const uint8_t SLOT, volatile sTaskMonitorTask_t* const cp_task);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
uint8_t taskMonitor_registerCurrentTask(const char* const CP_NAME)
{
    uint8_t slot = TASK_MONITOR_SLOT_NONE;

    portENTER_CRITICAL(&this_taskMonitor.lock);
    const bool IS_SLOT_FREE = (TASK_MONITOR_SLOT_COUNT_8 > this_taskMonitor.slotCount);
    if(IS_SLOT_FREE)
    {
        slot = this_taskMonitor.slotCount;
        this_taskMonitor.slotCount++;
    }
    else
    {
        //Alle Plaetze belegt, Task wird nicht gemessen
    }
    portEXIT_CRITICAL(&this_taskMonitor.lock);

    if(TASK_MONITOR_SLOT_NONE != slot)
    {
        sTaskSlot_t* const P_SLOT = &this_taskMonitor.arrSlots[slot];
        const bool IS_NAME_VALID = (NULL != CP_NAME);
        if(IS_NAME_VALID)
        {
            strncpy(P_SLOT->arrName, CP_NAME, (TASK_MONITOR_NAME_LENGTH_20 - 1u));
        }
        else
        {
            strncpy(P_SLOT->arrName, "?", (TASK_MONITOR_NAME_LENGTH_20 - 1u));
        }
        P_SLOT->arrName[TASK_MONITOR_NAME_LENGTH_20 - 1u] = '\0';
        P_SLOT->lastCycleStart_us = esp_timer_get_time();
        //Handle zuletzt: erst dann wird der Platz in der Abfrage ausgegeben
        P_SLOT->handle = xTaskGetCurrentTaskHandle();
    }
    else
    {
        //Kein Platz
    }
    return slot;
}

void taskMonitor_markCycle(const uint8_t SLOT)
{
    const bool IS_SLOT_VALID = (TASK_MONITOR_SLOT_COUNT_8 > SLOT);
    if(IS_SLOT_VALID)
    {
        sTaskSlot_t* const P_SLOT = &this_taskMonitor.arrSlots[SLOT];
        const int64_t NOW_US = esp_timer_get_time();

        portENTER_CRITICAL(&this_taskMonitor.lock);
        const uint32_t CYCLE_US = (uint32_t)(NOW_US - P_SLOT->lastCycleStart_us);
        P_SLOT->lastCycleStart_us = NOW_US;
        P_SLOT->cycleSum_us += CYCLE_US;
        P_SLOT->cycleCount++;
        if(CYCLE_US > P_SLOT->maxCycle_us)
        {
            P_SLOT->maxCycle_us = CYCLE_US;
        }
        else
        {
            //Kein neues Maximum
        }
        portEXIT_CRITICAL(&this_taskMonitor.lock);
    }
    else
    {
        //Task nicht angemeldet
    }
}

void taskMonitor_getReport(volatile sTaskMonitorReport_t* const cp_report)
{
    const bool IS_REPORT_VALID = (NULL != cp_report);
    if(IS_REPORT_VALID)
    {
        uint8_t taskCount = 0;
        for(uint8_t slotIndex = 0; slotIndex < this_taskMonitor.slotCount; slotIndex++)
        {
            const bool IS_REGISTERED = (NULL != this_taskMonitor.arrSlots[slotIndex].handle);
            if(IS_REGISTERED)
            {
                this_readTask(slotIndex, &cp_report->arrTasks[taskCount]);
                taskCount++;
            }
            else
            {
                //Anmeldung laeuft noch
            }
        }
        cp_report->taskCount = taskCount;
    }
    else
    {
        //Kein Ziel
    }
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Liest die Werte eines Tasks und beginnt einen neuen Messabschnitt fuer ihn.
 * @param  SLOT     Platz des Tasks.
 * @param  cp_task  Ergebnis.
 */
static void this_readTask(const uint8_t SLOT, volatile sTaskMonitorTask_t* const cp_task)
{
    sTaskSlot_t* const P_SLOT = &this_taskMonitor.arrSlots[SLOT];

    portENTER_CRITICAL(&this_taskMonitor.lock);
    //Zeit erst unter der Sperre lesen: der Task auf dem anderen Kern kann sonst dazwischen einen Zyklus beginnen
    const int64_t   NOW_US          = esp_timer_get_time();
    const uint64_t  CYCLE_SUM_US    = P_SLOT->cycleSum_us;
    const uint32_t  CYCLE_COUNT     = P_SLOT->cycleCount;
    const uint32_t  MAX_CYCLE_US    = P_SLOT->maxCycle_us;
    const uint32_t  RUNNING_US      = (uint32_t)(NOW_US - P_SLOT->lastCycleStart_us);
    P_SLOT->cycleSum_us = 0;
    P_SLOT->cycleCount  = 0;
    P_SLOT->maxCycle_us = 0;
    portEXIT_CRITICAL(&this_taskMonitor.lock);

    const BaseType_t AFFINITY = xTaskGetAffinity(P_SLOT->handle);
    const bool       IS_BOUND = ((0 == AFFINITY) || (1 == AFFINITY));

    for(uint8_t charIndex = 0; charIndex < TASK_MONITOR_NAME_LENGTH_20; charIndex++)
    {
        cp_task->arrName[charIndex] = P_SLOT->arrName[charIndex];
    }
    cp_task->core            = IS_BOUND ? (uint8_t)AFFINITY : TASK_MONITOR_CORE_ANY;
    cp_task->priority        = (uint8_t)uxTaskPriorityGet(P_SLOT->handle);
    cp_task->cycleCount      = CYCLE_COUNT;
    cp_task->averageCycle_us = (0 < CYCLE_COUNT) ? (uint32_t)(CYCLE_SUM_US / CYCLE_COUNT) : 0;
    //Ein haengender Task zeigt sich am laufenden Durchlauf
    cp_task->maxCycle_us     = (RUNNING_US > MAX_CYCLE_US) ? RUNNING_US : MAX_CYCLE_US;
    cp_task->stackFree_bytes = (uint32_t)uxTaskGetStackHighWaterMark(P_SLOT->handle);
}
