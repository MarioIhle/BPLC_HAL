/**
 * @file    test_hmiTone.c
 * @brief   PC-Test der Tonfolgen: Reihenfolge, Pausen, Wiederholung, Ende.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          gcc -std=c99 -Wall -Wextra -Wconversion -I07_BPLC_hmi
 *              test/test_native_hmiTone/test_hmiTone.c 07_BPLC_hmi/hmiTone.c -o test_hmiTone
 */
#include "hmiTone.h"

#include <stdio.h>

static int this_failCount = 0;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

static const sHmiTone_t this_arrTones[] = {{1500, 100}, {2000, 50}, {HMI_TONE_PAUSE_HZ_0, 50}};

static void this_testSequence(const uint32_t START_MS)
{
    sHmiTonePlayer_t player = {0};
    hmiTone_start(&player, this_arrTones, 3, 2, START_MS);

    for(uint32_t round_ms = 0; round_ms < 400u; round_ms += 200u)
    {
        hmiTone_tick(&player, START_MS + round_ms);
        M_CHECK(1500 == hmiTone_getFrequency(&player));
        hmiTone_tick(&player, START_MS + round_ms + 99u);
        M_CHECK(1500 == hmiTone_getFrequency(&player));
        hmiTone_tick(&player, START_MS + round_ms + 100u);
        M_CHECK(2000 == hmiTone_getFrequency(&player));
        hmiTone_tick(&player, START_MS + round_ms + 150u);
        M_CHECK(HMI_TONE_PAUSE_HZ_0 == hmiTone_getFrequency(&player));
        M_CHECK(player.isActive);
    }
    hmiTone_tick(&player, START_MS + 400u);
    M_CHECK(!player.isActive);
    M_CHECK(HMI_TONE_PAUSE_HZ_0 == hmiTone_getFrequency(&player));
}

int main(void)
{
    sHmiTonePlayer_t idlePlayer = {0};
    hmiTone_tick(&idlePlayer, 5);
    M_CHECK(HMI_TONE_PAUSE_HZ_0 == hmiTone_getFrequency(&idlePlayer));

    this_testSequence(1000u);
    this_testSequence(UINT32_MAX - 120u);   //Ueberlauf von millis()
    printf("%s\n", (0 == this_failCount) ? "hmiTone: alle Tests OK" : "hmiTone: FEHLER");
    return this_failCount;
}
