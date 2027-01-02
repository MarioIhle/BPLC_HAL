/**
 * @file    hmiTone.h
 * @brief   Spielt Tonfolgen fuer den passiven Buzzer ab, ohne Hardwarezugriff und ohne zu blockieren.
 */
#ifndef HMI_TONE_H
#define HMI_TONE_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define HMI_TONE_PAUSE_HZ_0     0u      ///< Frequenz einer Pause

typedef struct
{
    uint16_t frequency_hz;      ///< HMI_TONE_PAUSE_HZ_0 = Stille
    uint16_t duration_ms;
} sHmiTone_t;

typedef struct
{
    const sHmiTone_t*   p_tones;            ///< Muss waehrend des Abspielens gueltig bleiben
    uint8_t             toneCount;
    uint8_t             toneIndex;
    uint8_t             remainingRepeats;   ///< Weitere Durchlaeufe nach dem laufenden
    uint32_t            toneStart_ms;
    bool                isActive;
} sHmiTonePlayer_t;

/**
 * @brief  Startet eine Tonfolge, eine laufende wird ersetzt.
 * @param  cp_player     Zustand.
 * @param  CP_TONES      Toene, muessen statisch sein.
 * @param  TONE_COUNT    Anzahl Toene.
 * @param  REPEAT_COUNT  Anzahl Durchlaeufe, mindestens 1.
 * @param  NOW_MS        Aktuelle Zeit.
 */
void hmiTone_start(volatile sHmiTonePlayer_t* const cp_player, const sHmiTone_t* const CP_TONES, const uint8_t TONE_COUNT, const uint8_t REPEAT_COUNT, const uint32_t NOW_MS);

/**
 * @brief  Schaltet nach Ablauf der Dauer zum naechsten Ton weiter.
 * @param  cp_player  Zustand.
 * @param  NOW_MS     Aktuelle Zeit.
 */
void hmiTone_tick(volatile sHmiTonePlayer_t* const cp_player, const uint32_t NOW_MS);

/**
 * @brief  Liefert die Frequenz des laufenden Tons.
 * @param  CP_PLAYER  Zustand.
 * @return Frequenz in Hz, HMI_TONE_PAUSE_HZ_0 bei Pause oder Ende.
 */
uint16_t hmiTone_getFrequency(const sHmiTonePlayer_t* const CP_PLAYER);

#ifdef __cplusplus
}
#endif

#endif
