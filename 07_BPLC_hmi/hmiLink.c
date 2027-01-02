/**
 * @file    hmiLink.c
 * @brief   Erkennung neuer und verlorener Busverbindungen, siehe hmiLink.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "hmiLink.h"

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void hmiLink_init(volatile sHmiLink_t* const cp_link)
{
    for(uint16_t addressIndex = 0; addressIndex < HMI_LINK_ADDRESS_COUNT_256; addressIndex++)
    {
        cp_link->arrIsUp[addressIndex] = false;
    }
    hmiLink_discardEvents(cp_link);
}

void hmiLink_update(volatile sHmiLink_t* const cp_link, const uint8_t ADDRESS, const eHmiLinkState_t STATE)
{
    const bool WAS_UP       = cp_link->arrIsUp[ADDRESS];
    const bool IS_CONNECTED = ((HMI_LINK_STATE_UP == STATE) && (!WAS_UP));
    const bool IS_LOST      = ((HMI_LINK_STATE_DOWN == STATE) && WAS_UP);

    if(IS_CONNECTED)
    {
        cp_link->arrIsUp[ADDRESS]   = true;
        cp_link->isConnectedPending = true;
    }
    else if(IS_LOST)
    {
        cp_link->arrIsUp[ADDRESS]   = false;
        cp_link->isLostPending      = true;
    }
    else
    {
        //Kein Wechsel
    }
}

eHmiLinkEvent_t hmiLink_takeEvent(volatile sHmiLink_t* const cp_link)
{
    eHmiLinkEvent_t event = HMI_LINK_EVENT_NONE;

    if(cp_link->isLostPending)
    {
        cp_link->isLostPending = false;
        event = HMI_LINK_EVENT_LOST;
    }
    else if(cp_link->isConnectedPending)
    {
        cp_link->isConnectedPending = false;
        event = HMI_LINK_EVENT_CONNECTED;
    }
    else
    {
        //Kein Ereignis
    }
    return event;
}

void hmiLink_discardEvents(volatile sHmiLink_t* const cp_link)
{
    cp_link->isConnectedPending = false;
    cp_link->isLostPending      = false;
}
