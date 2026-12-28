//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
#include "quadratureDecoder.h"

//---------------------------------------------------
// B - privater Bereich
//---------------------------------------------------
#define QUADRATURE_STEP_LOST        2   ///< Tabellenwert fuer einen Uebergang mit unbekannter Richtung
#define QUADRATURE_TRANSITION_COUNT 16  ///< 4 alte x 4 neue AB Zustaende

/**
 * @brief Uebergangstabelle, Index = (alter AB Zustand << 2) | neuer AB Zustand.
 */
static const int8_t QUADRATURE_TRANSITIONS[QUADRATURE_TRANSITION_COUNT] =
{
    0,                      -1,                     1,                      QUADRATURE_STEP_LOST,
    1,                      0,                      QUADRATURE_STEP_LOST,   -1,
    -1,                     QUADRATURE_STEP_LOST,   0,                      1,
    QUADRATURE_STEP_LOST,   1,                      -1,                     0
};

//---------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------
void quadratureDecoder_reset(volatile sQuadratureDecoder_t* const cp_decoder)
{
    if(nullptr != cp_decoder)
    {
        cp_decoder->lastState       = 0;
        cp_decoder->isInitialized   = false;
    }
    else
    {
        //Kein Decoder uebergeben
    }
}
sQuadratureStep_t quadratureDecoder_update(volatile sQuadratureDecoder_t* const cp_decoder, const bool STATE_A, const bool STATE_B)
{
    sQuadratureStep_t step = {0, false};

    if(nullptr != cp_decoder)
    {
        const uint8_t NEW_STATE = (uint8_t)(((STATE_A ? 1 : 0) << 1) | (STATE_B ? 1 : 0));

        if(cp_decoder->isInitialized)
        {
            const int8_t TRANSITION = QUADRATURE_TRANSITIONS[(uint8_t)(cp_decoder->lastState << 2) | NEW_STATE];

            if(QUADRATURE_STEP_LOST == TRANSITION)
            {
                step.stepLost = true;
            }
            else
            {
                step.countDelta = TRANSITION;
            }
        }
        else
        {
            //Erste Abtastung: nur Startzustand uebernehmen
            cp_decoder->isInitialized = true;
        }
        cp_decoder->lastState = NEW_STATE;
    }
    else
    {
        //Kein Decoder uebergeben, kein Schritt
    }

    return step;
}
