#ifndef QUADRATURE_DECODER_H
#define QUADRATURE_DECODER_H
//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
/**
 * @file quadratureDecoder.h
 * @author MIE
 * @brief Vierfachauswertung eines Quadratur Encoders aus abgetasteten Spurpegeln.
 * Die Auswertung erfolgt ueber den Uebergang vom alten zum neuen AB Zustand. Haben sich zwischen
 * zwei Abtastungen beide Spuren geaendert, ist die Richtung unbekannt; der Uebergang wird als
 * verlorener Schritt gemeldet und nicht gezaehlt.
 * Positive Zaehlrichtung: Spur A eilt Spur B voraus.
 */
//---------------------------------------------------
#include "Arduino.h"

typedef struct
{
    uint8_t lastState;      ///< Zuletzt abgetasteter AB Zustand, (A << 1) | B
    bool    isInitialized;  ///< Erster Zustand wurde uebernommen
}sQuadratureDecoder_t;

typedef struct
{
    int8_t  countDelta;     ///< -1, 0 oder +1
    bool    stepLost;       ///< Beide Spuren haben sich geaendert, Richtung unbekannt
}sQuadratureStep_t;

/**
 * @brief Setzt den Decoder zurueck; die naechste Abtastung wird ohne Zaehlung als Startzustand uebernommen.
 * @param cp_decoder Decoderzustand
 */
void                quadratureDecoder_reset     (volatile sQuadratureDecoder_t* const cp_decoder);

/**
 * @brief Wertet eine Abtastung der Spuren A und B aus.
 * @param cp_decoder Decoderzustand, wird fortgeschrieben
 * @param STATE_A Pegel der Spur A
 * @param STATE_B Pegel der Spur B
 * @return Zaehlschritt und Kennzeichen fuer einen verlorenen Schritt
 */
sQuadratureStep_t   quadratureDecoder_update    (volatile sQuadratureDecoder_t* const cp_decoder, const bool STATE_A, const bool STATE_B);

#endif
