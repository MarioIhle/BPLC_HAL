#ifndef BPLC_INT_LINE_H
#define BPLC_INT_LINE_H
//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
/**
 * @file BPLC_intLine.h
 * @author MIE
 * @brief Gemeinsame INT Leitung der PCF8574 Erweiterungskarten.
 * Die INT Ausgaenge sind als Open Drain verbunden. Die ISR zaehlt fallende Flanken und weckt
 * den registrierten Echtzeit Task. Da bei einer verbundenen Leitung Flanken verdeckt werden koennen,
 * gilt zusaetzlich der Pegel: Solange die Leitung LOW ist, liegen ungelesene Eingangsdaten an.
 */
//---------------------------------------------------
#include "Arduino.h"

#define INT_LINE_STUCK_LOW_TIMEOUT_MS_1000  1000    ///< Ab dieser Dauer gilt die Leitung als dauerhaft LOW

/**
 * @brief Konfiguriert den INT Pin und aktiviert die ISR.
 * @param PIN GPIO der INT Leitung
 */
void        intLine_begin           (const uint8_t PIN);

/**
 * @brief Liefert die Anzahl der bisher erkannten INT Ereignisse.
 * Der Zaehler wird nie zurueckgesetzt, jeder Nutzer merkt sich seinen zuletzt verarbeiteten Stand.
 * @return Ereigniszaehler
 */
uint32_t    intLine_getEventCount   ();

/**
 * @brief Prueft, ob die INT Leitung aktuell LOW ist.
 * @return true, wenn mindestens ein PCF ungelesene Daten meldet
 */
bool        intLine_isActive        ();

/**
 * @brief Registriert den Task, der bei jedem INT Ereignis per Task Notification geweckt wird.
 * Es kann nur ein Task registriert werden, vorgesehen ist die Echtzeit ECM.
 * @param TASK Handle des zu weckenden Tasks
 * @return true, wenn der Task registriert wurde
 */
bool        intLine_registerTask    (const TaskHandle_t TASK);

/**
 * @brief Diagnose: meldet einmalig, wenn die Leitung dauerhaft LOW bleibt, und wenn sie wieder frei ist.
 */
void        intLine_tick            ();

#endif
