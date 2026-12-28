//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
#include "MCU11_pcntEncoder.h"
#include "driver/pcnt.h"

//---------------------------------------------------
// B - privater Bereich
//---------------------------------------------------
#define MCU11_PCNT_UNIT                     PCNT_UNIT_7     ///< Letzte Einheit, Bibliotheken belegen ueblicherweise ab Einheit 0
#define MCU11_PCNT_COUNTER_LIMIT_30000      30000           ///< Zaehler springt bei +/- Grenze auf 0
#define MCU11_PCNT_FILTER_APB_CYCLES_1023   1023    ///< Glitch Filter, 1023 / 80MHz = ca. 12.8us, unterdrueckt auch die ca. 80ns Einbrueche an GPIO36/39 (ESP32 Errata)

typedef struct
{
    int16_t lastCounterValue;   ///< Zaehlerstand der letzten Abfrage
    bool    isInitialized;      ///< PCNT Einheit erfolgreich konfiguriert
}sMcu11PcntEncoder_t;

static sMcu11PcntEncoder_t this_pcntEncoder = {0, false};

//---------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------
bool mcu11PcntEncoder_begin(const uint8_t PIN_A, const uint8_t PIN_B)
{
    pcnt_config_t channelConfig;
    memset(&channelConfig, 0, sizeof(pcnt_config_t));

    //Kanal 0 zaehlt die Flanken von A, B bestimmt die Richtung
    channelConfig.pulse_gpio_num    = PIN_A;
    channelConfig.ctrl_gpio_num     = PIN_B;
    channelConfig.channel           = PCNT_CHANNEL_0;
    channelConfig.unit              = MCU11_PCNT_UNIT;
    channelConfig.pos_mode          = PCNT_COUNT_DEC;
    channelConfig.neg_mode          = PCNT_COUNT_INC;
    channelConfig.lctrl_mode        = PCNT_MODE_REVERSE;
    channelConfig.hctrl_mode        = PCNT_MODE_KEEP;
    channelConfig.counter_h_lim     = MCU11_PCNT_COUNTER_LIMIT_30000;
    channelConfig.counter_l_lim     = -MCU11_PCNT_COUNTER_LIMIT_30000;
    const bool IS_CHANNEL_A_CONFIGURED = (ESP_OK == pcnt_unit_config(&channelConfig));

    //Kanal 1 zaehlt die Flanken von B, A bestimmt die Richtung
    channelConfig.pulse_gpio_num    = PIN_B;
    channelConfig.ctrl_gpio_num     = PIN_A;
    channelConfig.channel           = PCNT_CHANNEL_1;
    channelConfig.pos_mode          = PCNT_COUNT_INC;
    channelConfig.neg_mode          = PCNT_COUNT_DEC;
    const bool IS_CHANNEL_B_CONFIGURED = (ESP_OK == pcnt_unit_config(&channelConfig));

    const bool IS_FILTER_SET        = ((ESP_OK == pcnt_set_filter_value(MCU11_PCNT_UNIT, MCU11_PCNT_FILTER_APB_CYCLES_1023))
                                    && (ESP_OK == pcnt_filter_enable(MCU11_PCNT_UNIT)));
    //Grenzvergleich aktivieren, damit der Zaehler an den Grenzen auf 0 springt; ein Interrupt wird nicht benoetigt
    const bool IS_LIMIT_SET         = ((ESP_OK == pcnt_event_enable(MCU11_PCNT_UNIT, PCNT_EVT_H_LIM))
                                    && (ESP_OK == pcnt_event_enable(MCU11_PCNT_UNIT, PCNT_EVT_L_LIM)));
    const bool IS_COUNTER_STARTED   = ((ESP_OK == pcnt_counter_pause(MCU11_PCNT_UNIT))
                                    && (ESP_OK == pcnt_counter_clear(MCU11_PCNT_UNIT))
                                    && (ESP_OK == pcnt_counter_resume(MCU11_PCNT_UNIT)));

    this_pcntEncoder.lastCounterValue   = 0;
    this_pcntEncoder.isInitialized      = (IS_CHANNEL_A_CONFIGURED && IS_CHANNEL_B_CONFIGURED && IS_FILTER_SET && IS_LIMIT_SET && IS_COUNTER_STARTED);

    return this_pcntEncoder.isInitialized;
}
int16_t mcu11PcntEncoder_getCountDelta()
{
    int16_t countDelta = 0;

    if(this_pcntEncoder.isInitialized)
    {
        int16_t     counterValue    = 0;
        const bool  IS_READ         = (ESP_OK == pcnt_get_counter_value(MCU11_PCNT_UNIT, &counterValue));

        if(IS_READ)
        {
            //Der Zaehler springt an beiden Grenzen auf 0, daher wird die Differenz modulo Grenze gerechnet.
            //Das kommt ohne Ueberlauf-ISR aus und ist korrekt, solange je Abfrage weniger als eine halbe Grenze gezaehlt wird.
            const int32_t HALF_LIMIT    = (MCU11_PCNT_COUNTER_LIMIT_30000 / 2);
            int32_t       rawDelta      = ((int32_t)counterValue - (int32_t)this_pcntEncoder.lastCounterValue);

            if(HALF_LIMIT < rawDelta)
            {
                rawDelta -= MCU11_PCNT_COUNTER_LIMIT_30000;
            }
            else if(-HALF_LIMIT > rawDelta)
            {
                rawDelta += MCU11_PCNT_COUNTER_LIMIT_30000;
            }
            else
            {
                //Kein Sprung an einer Grenze
            }

            countDelta                          = (int16_t)rawDelta;
            this_pcntEncoder.lastCounterValue   = counterValue;
        }
        else
        {
            //Lesefehler, Schritte bleiben im Zaehler und werden bei der naechsten Abfrage geliefert
        }
    }
    else
    {
        //PCNT nicht verfuegbar, keine Schritte
    }

    return countDelta;
}
