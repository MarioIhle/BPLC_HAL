/**
 * @file    test_taskMonitor.c
 * @brief   PC-Test der Laufzeitmessung: Zykluszeiten, laufender Durchlauf, volle Liste.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          gcc -std=c99 -Wall -Wextra -Wconversion -Itest/test_native_taskMonitor/stub -I06_BPLC_taskMonitor
 *              test/test_native_taskMonitor/test_taskMonitor.c 06_BPLC_taskMonitor/taskMonitor.c -o test_taskMonitor
 */
#include "taskMonitor.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

#define CYCLE_US_1000           1000
#define LONG_CYCLE_US_5000      5000
#define CYCLE_COUNT_10          10
#define LONG_CYCLE_INDEX_4      4
#define RUNNING_US_100000       100000
#define STACK_FREE_1234         1234u

static int          this_failCount  = 0;
static int64_t      this_now_us     = 1000;
static int          this_taskHandle = 1;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

int64_t esp_timer_get_time(void) { return this_now_us; }
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return &this_taskHandle; }
BaseType_t xTaskGetAffinity(TaskHandle_t TASK) { (void)TASK; return 1; }
UBaseType_t uxTaskPriorityGet(TaskHandle_t TASK) { (void)TASK; return 1u; }
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t TASK) { (void)TASK; return STACK_FREE_1234; }

static sTaskMonitorReport_t this_report;

static void this_testCycles(void)
{
    const uint8_t SLOT = taskMonitor_registerCurrentTask("comTask");
    M_CHECK(0u == SLOT);

    taskMonitor_getReport(&this_report);
    M_CHECK(1u == this_report.taskCount);

    for(int cycleIndex = 0; cycleIndex < CYCLE_COUNT_10; cycleIndex++)
    {
        this_now_us += (LONG_CYCLE_INDEX_4 == cycleIndex) ? LONG_CYCLE_US_5000 : CYCLE_US_1000;
        taskMonitor_markCycle(SLOT);
    }
    taskMonitor_getReport(&this_report);
    M_CHECK(0 == strcmp("comTask", this_report.arrTasks[0].arrName));
    M_CHECK(1u == this_report.arrTasks[0].core);
    M_CHECK(CYCLE_COUNT_10 == this_report.arrTasks[0].cycleCount);
    M_CHECK(1400u == this_report.arrTasks[0].averageCycle_us);
    M_CHECK(5000u == this_report.arrTasks[0].maxCycle_us);
    M_CHECK(STACK_FREE_1234 == this_report.arrTasks[0].stackFree_bytes);

    //Ohne neuen Durchlauf: laufender Zyklus ist das Maximum, Mittelwert entfaellt
    this_now_us += RUNNING_US_100000;
    taskMonitor_getReport(&this_report);
    M_CHECK(0u == this_report.arrTasks[0].cycleCount);
    M_CHECK(0u == this_report.arrTasks[0].averageCycle_us);
    M_CHECK(RUNNING_US_100000 == this_report.arrTasks[0].maxCycle_us);
}

static void this_testFullList(void)
{
    for(uint8_t slotIndex = 1; slotIndex < TASK_MONITOR_SLOT_COUNT_8; slotIndex++)
    {
        M_CHECK(slotIndex == taskMonitor_registerCurrentTask("task"));
    }
    M_CHECK(TASK_MONITOR_SLOT_NONE == taskMonitor_registerCurrentTask("zuViel"));
    taskMonitor_markCycle(TASK_MONITOR_SLOT_NONE);
    //Ohne Ziel darf nichts passieren
    taskMonitor_getReport(NULL);
}

int main(void)
{
    this_testCycles();
    this_testFullList();

    if(0 == this_failCount)
    {
        printf("taskMonitor: alle Tests bestanden\n");
    }
    else
    {
        printf("taskMonitor: %d Fehler\n", this_failCount);
    }
    return this_failCount;
}
