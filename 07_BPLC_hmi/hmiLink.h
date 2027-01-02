/**
 * @file    hmiLink.h
 * @brief   Erkennt neue und verlorene Busverbindungen fuer die Meldetoene, ohne Hardwarezugriff.
 *
 *          Der Master meldet jeden Slave unter dessen Adresse, ein Slave nur die Verbindung zum Master.
 */
#ifndef HMI_LINK_H
#define HMI_LINK_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define HMI_LINK_ADDRESS_COUNT_256  256u    ///< Jede Adresse eines uint8_t

typedef enum
{
    HMI_LINK_STATE_DOWN,
    HMI_LINK_STATE_UNCHANGED,   ///< Zwischenzustand wie Resync, der letzte Zustand gilt weiter
    HMI_LINK_STATE_UP,
} eHmiLinkState_t;

typedef enum
{
    HMI_LINK_EVENT_NONE,
    HMI_LINK_EVENT_CONNECTED,
    HMI_LINK_EVENT_LOST,
} eHmiLinkEvent_t;

typedef struct
{
    bool arrIsUp[HMI_LINK_ADDRESS_COUNT_256];
    bool isConnectedPending;
    bool isLostPending;
} sHmiLink_t;

/**
 * @brief  Setzt alle Verbindungen auf getrennt und verwirft offene Ereignisse.
 * @param  cp_link  Zustand.
 */
void hmiLink_init(volatile sHmiLink_t* const cp_link);

/**
 * @brief  Uebernimmt den Zustand einer Verbindung und merkt sich einen Wechsel.
 * @param  cp_link  Zustand.
 * @param  ADDRESS  Adresse der Gegenstelle.
 * @param  STATE    Aktueller Zustand.
 */
void hmiLink_update(volatile sHmiLink_t* const cp_link, const uint8_t ADDRESS, const eHmiLinkState_t STATE);

/**
 * @brief  Holt das naechste Ereignis ab. Gleiche Ereignisse sind zusammengefasst, ein Verlust kommt zuerst.
 * @param  cp_link  Zustand.
 * @return Ereignis oder HMI_LINK_EVENT_NONE.
 */
eHmiLinkEvent_t hmiLink_takeEvent(volatile sHmiLink_t* const cp_link);

/**
 * @brief  Verwirft offene Ereignisse, die Zustaende der Verbindungen bleiben.
 * @param  cp_link  Zustand.
 */
void hmiLink_discardEvents(volatile sHmiLink_t* const cp_link);

#ifdef __cplusplus
}
#endif

#endif
