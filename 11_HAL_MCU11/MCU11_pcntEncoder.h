#ifndef MCU11_PCNT_ENCODER_H
#define MCU11_PCNT_ENCODER_H
//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
/**
 * @file MCU11_pcntEncoder.h
 * @author MIE
 * @brief Onboard Encoder der MCU11 ueber den ESP32 Pulse Counter (PCNT).
 * Die Quadratur wird vierfach in Hardware ausgewertet, es gehen keine Schritte verloren,
 * solange zwischen zwei Abfragen weniger als eine halbe Zaehlergrenze gezaehlt wird.
 * Positive Zaehlrichtung: Spur A eilt Spur B voraus.
 */
//---------------------------------------------------
#include "Arduino.h"

/**
 * @brief Konfiguriert eine PCNT Einheit mit zwei Kanaelen fuer die Vierfachauswertung.
 * @param PIN_A GPIO der Spur A
 * @param PIN_B GPIO der Spur B
 * @return true, wenn die Einheit konfiguriert wurde
 */
bool    mcu11PcntEncoder_begin          (const uint8_t PIN_A, const uint8_t PIN_B);

/**
 * @brief Liefert die Zaehlschritte seit dem letzten Aufruf.
 * @return Zaehlschritte, positiv wenn Spur A voreilt, 0 wenn nicht initialisiert
 */
int16_t mcu11PcntEncoder_getCountDelta  ();

#endif
