/**
 * @file    Arduino.h
 * @brief   Minimaler Arduino-Ersatz fuer den PC-Test des Bedienencoders.
 */
#ifndef ARDUINO_STUB_H
#define ARDUINO_STUB_H

#include <stdint.h>
#include <string.h>

#define constrain(VALUE, LOW_LIMIT, HIGH_LIMIT) ((VALUE) < (LOW_LIMIT) ? (LOW_LIMIT) : ((VALUE) > (HIGH_LIMIT) ? (HIGH_LIMIT) : (VALUE)))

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
