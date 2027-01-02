/**
 * @file    hmiTone.c
 * @brief   Tonfolgen fuer den Buzzer, siehe hmiTone.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "hmiTone.h"

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void hmiTone_start(volatile sHmiTonePlayer_t* const cp_player, const sHmiTone_t* const CP_TONES, const uint8_t TONE_COUNT, const uint8_t REPEAT_COUNT, const uint32_t NOW_MS)
{
    cp_player->p_tones          = CP_TONES;
    cp_player->toneCount        = TONE_COUNT;
    cp_player->toneIndex        = 0;
    cp_player->remainingRepeats = (0 < REPEAT_COUNT) ? (uint8_t)(REPEAT_COUNT - 1u) : 0u;
    cp_player->toneStart_ms     = NOW_MS;
    cp_player->isActive         = (0 < TONE_COUNT);
}

void hmiTone_tick(volatile sHmiTonePlayer_t* const cp_player, const uint32_t NOW_MS)
{
    bool isToneOver = false;

    if(cp_player->isActive)
    {
        const uint32_t ELAPSED_MS = (NOW_MS - cp_player->toneStart_ms);
        isToneOver = (cp_player->p_tones[cp_player->toneIndex].duration_ms <= ELAPSED_MS);
    }
    else
    {
        //Keine Tonfolge
    }

    if(isToneOver)
    {
        cp_player->toneStart_ms = NOW_MS;
        cp_player->toneIndex    = (uint8_t)(cp_player->toneIndex + 1u);

        const bool IS_SEQUENCE_OVER = (cp_player->toneCount <= cp_player->toneIndex);
        if(IS_SEQUENCE_OVER && (0 < cp_player->remainingRepeats))
        {
            cp_player->toneIndex        = 0;
            cp_player->remainingRepeats = (uint8_t)(cp_player->remainingRepeats - 1u);
        }
        else
        {
            cp_player->isActive = (!IS_SEQUENCE_OVER);
        }
    }
    else
    {
        //Ton laeuft weiter
    }
}

uint16_t hmiTone_getFrequency(const sHmiTonePlayer_t* const CP_PLAYER)
{
    return CP_PLAYER->isActive ? CP_PLAYER->p_tones[CP_PLAYER->toneIndex].frequency_hz : (uint16_t)HMI_TONE_PAUSE_HZ_0;
}
