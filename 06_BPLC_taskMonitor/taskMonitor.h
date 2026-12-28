/**
 * @file    taskMonitor.h
 * @brief   Laufzeitmessung der BPLC-Tasks fuer das Config-Tool.
 *
 *          Jeder ueberwachte Task meldet sich einmal an und ruft je Durchlauf taskMonitor_markCycle() auf.
 *          Gemessen wird die Zykluszeit (Abstand zweier Durchlaeufe), Unterbrechungen eingeschlossen.
 *          Massstab ist der Task-Watchdog: ein Zyklus nahe dessen Timeout fuehrt zum Neustart.
 */
#ifndef TASK_MONITOR_H
#define TASK_MONITOR_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define TASK_MONITOR_SLOT_COUNT_8       8u      ///< Anzahl ueberwachbarer Tasks
#define TASK_MONITOR_SLOT_NONE          0xFFu   ///< Kein Platz frei oder nicht angemeldet
#define TASK_MONITOR_NAME_LENGTH_20     20u     ///< Laengster Taskname inklusive Endezeichen
#define TASK_MONITOR_CORE_ANY           0xFFu   ///< Task an keinen Kern gebunden

/** Werte eines Tasks seit der letzten Abfrage */
typedef struct
{
    char        arrName[TASK_MONITOR_NAME_LENGTH_20];
    uint8_t     core;               ///< 0, 1 oder TASK_MONITOR_CORE_ANY
    uint8_t     priority;
    uint32_t    cycleCount;         ///< Durchlaeufe seit der letzten Abfrage
    uint32_t    averageCycle_us;    ///< Mittlere Zykluszeit, 0 ohne Durchlauf
    uint32_t    maxCycle_us;        ///< Laengste Zykluszeit, schliesst den laufenden Durchlauf ein
    uint32_t    stackFree_bytes;    ///< Kleinster freier Stack seit Taskstart
} sTaskMonitorTask_t;

/** Ergebnis einer Abfrage */
typedef struct
{
    uint8_t             taskCount;
    sTaskMonitorTask_t  arrTasks[TASK_MONITOR_SLOT_COUNT_8];
} sTaskMonitorReport_t;

/**
 * @brief  Meldet den aufrufenden Task zur Messung an. Aus dem Task selbst aufrufen.
 * @param  CP_NAME  Anzeigename, wird kopiert.
 * @return Platz des Tasks fuer taskMonitor_markCycle(), TASK_MONITOR_SLOT_NONE wenn voll.
 */
uint8_t taskMonitor_registerCurrentTask(const char* const CP_NAME);

/**
 * @brief  Markiert den Beginn eines Durchlaufs. Einmal je Schleifendurchlauf aufrufen.
 * @param  SLOT  Platz aus taskMonitor_registerCurrentTask(), TASK_MONITOR_SLOT_NONE wird ignoriert.
 */
void taskMonitor_markCycle(const uint8_t SLOT);

/**
 * @brief  Liefert die Werte seit der letzten Abfrage und startet einen neuen Messabschnitt.
 * @param  cp_report  Ergebnis.
 */
void taskMonitor_getReport(volatile sTaskMonitorReport_t* const cp_report);

#ifdef __cplusplus
}
#endif

#endif
