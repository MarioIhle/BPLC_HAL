/**
 * @file    Arduino.h
 * @brief   Minimaler Arduino-Ersatz fuer den PC-Test des Positionsencoders.
 */
#ifndef ARDUINO_STUB_H
#define ARDUINO_STUB_H

#include <stdint.h>
#include <string.h>
/// Ersatz fuer Arduino String, der Test braucht nur Konstruktion aus Text
class String
{
    public:
    String(const char* const CP_TEXT){(void)CP_TEXT;}
};

/**
 * @brief Fake-Zeit des Tests.
 * @return aktuelle Testzeit in ms
 */
unsigned long millis();

#endif
