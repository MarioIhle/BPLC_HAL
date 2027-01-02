/**
 * @file    MCU11_buzzer.h
 * @brief   Passiver Buzzer der MCU11 ueber einen eigenen PWM-Kanal mit einstellbarer Frequenz.
 */
#ifndef MCU11_BUZZER_H
#define MCU11_BUZZER_H
//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
#include "Arduino.h"

#define MCU11_BUZZER_DEFAULT_HZ_1000    1000    ///< Gilt fuer alle Toene ohne eigene Frequenz

/**
 * @brief Richtet den PWM-Kanal ein, der Buzzer ist danach still.
 * @param PIN GPIO des Buzzers
 */
void mcu11Buzzer_begin(const uint8_t PIN);

/**
 * @brief Gibt einen Ton aus.
 * @param VALUE         Tastverhaeltnis 0-255, 0 = still
 * @param FREQUENCY_HZ  Frequenz, 0 = MCU11_BUZZER_DEFAULT_HZ_1000
 */
void mcu11Buzzer_write(const uint8_t VALUE, const uint16_t FREQUENCY_HZ);

#endif
