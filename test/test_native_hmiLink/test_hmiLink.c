/**
 * @file    test_hmiLink.c
 * @brief   PC-Test der Verbindungserkennung: Wechsel, Resync, Zusammenfassen, Vorrang, Verwerfen.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          gcc -std=c99 -Wall -Wextra -Wconversion -I07_BPLC_hmi
 *              test/test_native_hmiLink/test_hmiLink.c 07_BPLC_hmi/hmiLink.c -o test_hmiLink
 */
#include "hmiLink.h"

#include <stdio.h>

#define MASTER_ADDRESS_1    1u
#define SLAVE_ADDRESS_2     2u
#define SLAVE_ADDRESS_3     3u
#define LAST_ADDRESS_255    255u

static int this_failCount = 0;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

static void this_testSlave(void)
{
    sHmiLink_t link;
    hmiLink_init(&link);

    //Anmelden und erster Abgleich sind noch keine Verbindung
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_DOWN);
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_UNCHANGED);
    M_CHECK(HMI_LINK_EVENT_NONE == hmiLink_takeEvent(&link));

    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_UP);
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_UP);
    M_CHECK(HMI_LINK_EVENT_CONNECTED == hmiLink_takeEvent(&link));
    M_CHECK(HMI_LINK_EVENT_NONE == hmiLink_takeEvent(&link));

    //Ein Resync im Betrieb bleibt still
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_UNCHANGED);
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_UP);
    M_CHECK(HMI_LINK_EVENT_NONE == hmiLink_takeEvent(&link));

    //Verlust aus dem Resync heraus
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_UNCHANGED);
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_DOWN);
    hmiLink_update(&link, MASTER_ADDRESS_1, HMI_LINK_STATE_DOWN);
    M_CHECK(HMI_LINK_EVENT_LOST == hmiLink_takeEvent(&link));
    M_CHECK(HMI_LINK_EVENT_NONE == hmiLink_takeEvent(&link));
}

static void this_testMaster(void)
{
    sHmiLink_t link;
    hmiLink_init(&link);

    //Mehrere Slaves auf einmal ergeben ein Ereignis
    hmiLink_update(&link, SLAVE_ADDRESS_2, HMI_LINK_STATE_UP);
    hmiLink_update(&link, SLAVE_ADDRESS_3, HMI_LINK_STATE_UP);
    hmiLink_update(&link, LAST_ADDRESS_255, HMI_LINK_STATE_UP);
    M_CHECK(HMI_LINK_EVENT_CONNECTED == hmiLink_takeEvent(&link));
    M_CHECK(HMI_LINK_EVENT_NONE == hmiLink_takeEvent(&link));

    //Ein einzelner Ausfall zaehlt, auch wenn andere verbunden bleiben
    hmiLink_update(&link, SLAVE_ADDRESS_3, HMI_LINK_STATE_DOWN);
    hmiLink_update(&link, SLAVE_ADDRESS_2, HMI_LINK_STATE_UP);
    M_CHECK(HMI_LINK_EVENT_LOST == hmiLink_takeEvent(&link));
    M_CHECK(HMI_LINK_EVENT_NONE == hmiLink_takeEvent(&link));

    //Verlust zuerst, die neue Verbindung geht nicht verloren
    hmiLink_update(&link, SLAVE_ADDRESS_3, HMI_LINK_STATE_UP);
    hmiLink_update(&link, SLAVE_ADDRESS_2, HMI_LINK_STATE_DOWN);
    M_CHECK(HMI_LINK_EVENT_LOST == hmiLink_takeEvent(&link));
    M_CHECK(HMI_LINK_EVENT_CONNECTED == hmiLink_takeEvent(&link));
}

static void this_testDiscard(void)
{
    sHmiLink_t link;
    hmiLink_init(&link);

    hmiLink_update(&link, SLAVE_ADDRESS_2, HMI_LINK_STATE_UP);
    hmiLink_discardEvents(&link);
    hmiLink_update(&link, SLAVE_ADDRESS_2, HMI_LINK_STATE_UP);
    M_CHECK(HMI_LINK_EVENT_NONE == hmiLink_takeEvent(&link));

    //Der Zustand blieb erhalten, der Verlust wird erkannt
    hmiLink_update(&link, SLAVE_ADDRESS_2, HMI_LINK_STATE_DOWN);
    M_CHECK(HMI_LINK_EVENT_LOST == hmiLink_takeEvent(&link));
}

int main(void)
{
    this_testSlave();
    this_testMaster();
    this_testDiscard();
    printf((0 == this_failCount) ? "hmiLink: alle Tests OK\n" : "hmiLink: FEHLER\n");
    return this_failCount;
}
