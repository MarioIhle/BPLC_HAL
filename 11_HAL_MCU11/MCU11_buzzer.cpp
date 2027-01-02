/**
 * @file    MCU11_buzzer.cpp
 * @brief   Passiver Buzzer der MCU11, siehe MCU11_buzzer.h.
 */
//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
#include "MCU11_buzzer.h"

//---------------------------------------------------
// B - privater Bereich
//---------------------------------------------------
//analogWrite() vergibt Kanaele ab 15 abwaerts. Kanal 0 hat einen anderen Timer, die LEDs behalten so ihre Frequenz
#define BUZZER_PWM_CHANNEL_0        0
#define BUZZER_PWM_RESOLUTION_BIT_8 8

typedef struct
{
    uint16_t frequency_hz;      ///< Zuletzt eingestellte Frequenz
}sMcu11Buzzer_t;

static sMcu11Buzzer_t this_buzzer = {MCU11_BUZZER_DEFAULT_HZ_1000};

//---------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------
void mcu11Buzzer_begin(const uint8_t PIN)
{
    this_buzzer.frequency_hz = MCU11_BUZZER_DEFAULT_HZ_1000;
    (void)ledcSetup(BUZZER_PWM_CHANNEL_0, MCU11_BUZZER_DEFAULT_HZ_1000, BUZZER_PWM_RESOLUTION_BIT_8);
    ledcWrite(BUZZER_PWM_CHANNEL_0, 0);
    ledcAttachPin(PIN, BUZZER_PWM_CHANNEL_0);
}

void mcu11Buzzer_write(const uint8_t VALUE, const uint16_t FREQUENCY_HZ)
{
    const uint16_t  TARGET_HZ           = (0 == FREQUENCY_HZ) ? (uint16_t)MCU11_BUZZER_DEFAULT_HZ_1000 : FREQUENCY_HZ;
    const bool      IS_CHANGE_NEEDED    = ((0 != VALUE) && (TARGET_HZ != this_buzzer.frequency_hz));

    if(IS_CHANGE_NEEDED)
    {
        (void)ledcSetup(BUZZER_PWM_CHANNEL_0, TARGET_HZ, BUZZER_PWM_RESOLUTION_BIT_8);
        this_buzzer.frequency_hz = TARGET_HZ;
    }
    else
    {
        //Still oder Frequenz schon eingestellt
    }
    ledcWrite(BUZZER_PWM_CHANNEL_0, VALUE);
}
