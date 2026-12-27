/**
 * @file    test_virtualEc.c
 * @brief   PC-Test der Logik virtueller Erweiterungskarten: Steuerzeilen, Grenzen, Startwerte, Impulse.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          gcc -std=c99 -Wall -Wextra -Wconversion -DBPLC_VIRTUAL_EC -I20_HAL_VIRTUAL
 *              test/test_native_virtualEc/test_virtualEc.c 20_HAL_VIRTUAL/virtualEcLogic.c -lm -o test_virtualEc
 */
#include "virtualEcLogic.h"

#include <stdio.h>

#define US_PER_MS_1000      1000u
#define TICK_US_5000        (5u * US_PER_MS_1000)   ///< Aufrufabstand des Kartentasks
#define TICKS_PER_S_200     200u

static int this_failCount = 0;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

static sVirtualEcCommandResult_t this_result;

/** Wertet eine Zeile aus und liefert die Befehlsart */
static eVirtualEcCommand_t this_parse(const char* const CP_LINE)
{
    virtualEcLogic_parseLine(CP_LINE, &this_result);
    return this_result.command;
}

/** Startwerte: Eingaenge 0, Temperaturen 20 °C */
static void test_defaults(void)
{
    virtualEcLogic_init();
    M_CHECK(0.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_DIN11, 1u, 1u, false));
    M_CHECK(VIRTUAL_EC_DEFAULT_TEMP_C == virtualEcLogic_getInput(VIRTUAL_EC_CARD_NANO11, 1u, 1u, true));
    M_CHECK(0u == virtualEcLogic_getPulses(VIRTUAL_EC_CARD_DIN11, 1u, 1u, TICK_US_5000));
}

/** Gueltige Zeilen werden uebernommen */
static void test_validLines(void)
{
    virtualEcLogic_init();
    M_CHECK(VIRTUAL_EC_COMMAND_SET_INPUT == this_parse("#VEC IN DIN11 1 4 1"));
    M_CHECK(VIRTUAL_EC_CARD_DIN11 == this_result.card);
    M_CHECK(1u == this_result.address);
    M_CHECK(4u == this_result.channel);
    M_CHECK(1.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_DIN11, 1u, 4u, false));
    //Andere Kanaele bleiben unberuehrt
    M_CHECK(0.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_DIN11, 1u, 3u, false));
    M_CHECK(0.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_DIN11, 2u, 4u, false));

    M_CHECK(VIRTUAL_EC_COMMAND_SET_INPUT == this_parse("#VEC IN NANO11 1 1 56.5"));
    M_CHECK(56.5f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_NANO11, 1u, 1u, true));
    //Gesetzte Temperatur 0 ersetzt den Startwert
    M_CHECK(VIRTUAL_EC_COMMAND_SET_INPUT == this_parse("#VEC IN NANO11 1 2 0"));
    M_CHECK(0.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_NANO11, 1u, 2u, true));
    M_CHECK(VIRTUAL_EC_COMMAND_SET_INPUT == this_parse("#VEC IN AIN11 1 2 -3"));
    M_CHECK(-3.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_AIN11, 1u, 2u, false));

    M_CHECK(VIRTUAL_EC_COMMAND_SET_FREQ == this_parse("#VEC HZ DIN11 1 1 215"));
    M_CHECK(VIRTUAL_EC_COMMAND_DUMP == this_parse("#VEC DUMP"));
    M_CHECK(VIRTUAL_EC_COMMAND_DUMP == this_parse("#VEC DUMP\r"));
    M_CHECK(VIRTUAL_EC_COMMAND_SET_INPUT == this_parse("#VEC IN REL11 8 8 1\r"));
}

/** Fehlerhafte Zeilen aendern nichts */
static void test_invalidLines(void)
{
    virtualEcLogic_init();
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse(NULL));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse(""));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC FOO DIN11 1 1 1"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC IN XYZ11 1 1 1"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC IN DIN11 0 1 1"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC IN DIN11 9 1 1"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC IN DIN11 1 0 1"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC IN DIN11 1 9 1"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC IN DIN11 1 1"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC IN DIN11 1 1 abc"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC HZ DIN11 1 1 -5"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("#VEC HZ DIN11 1 1 20000"));
    M_CHECK(VIRTUAL_EC_COMMAND_INVALID == this_parse("$VEC IN DIN11 1 1 1"));
    M_CHECK(0.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_DIN11, 1u, 1u, false));
    //Ungueltige Abfragen liefern 0
    M_CHECK(0.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_COUNT, 1u, 1u, false));
    M_CHECK(0.0f == virtualEcLogic_getInput(VIRTUAL_EC_CARD_DIN11, 0u, 1u, false));
    M_CHECK(0u == virtualEcLogic_getPulses(VIRTUAL_EC_CARD_DIN11, 1u, 9u, TICK_US_5000));
    //Ohne Ergebnisspeicher kein Absturz
    virtualEcLogic_parseLine("#VEC DUMP", NULL);
}

/** 215 Hz ueber 1 s in 5-ms-Schritten ergeben 215 Impulse, Reste gehen nicht verloren */
static void test_pulses(void)
{
    virtualEcLogic_init();
    M_CHECK(VIRTUAL_EC_COMMAND_SET_FREQ == this_parse("#VEC HZ DIN11 1 1 215"));

    uint32_t pulseSum = 0;
    for(uint32_t tickIndex = 0; tickIndex < TICKS_PER_S_200; tickIndex++)
    {
        pulseSum += virtualEcLogic_getPulses(VIRTUAL_EC_CARD_DIN11, 1u, 1u, TICK_US_5000);
    }
    M_CHECK((214u <= pulseSum) && (216u >= pulseSum));

    //Frequenz 0 stoppt die Impulse
    M_CHECK(VIRTUAL_EC_COMMAND_SET_FREQ == this_parse("#VEC HZ DIN11 1 1 0"));
    M_CHECK(0u == virtualEcLogic_getPulses(VIRTUAL_EC_CARD_DIN11, 1u, 1u, TICK_US_5000));

    //Langer Aufrufabstand wird begrenzt
    M_CHECK(VIRTUAL_EC_COMMAND_SET_FREQ == this_parse("#VEC HZ DIN11 1 1 1000"));
    M_CHECK(VIRTUAL_EC_PULSES_PER_TICK_MAX == virtualEcLogic_getPulses(VIRTUAL_EC_CARD_DIN11, 1u, 1u, 1000000u));
}

static void test_cardNames(void)
{
    M_CHECK('R' == virtualEcLogic_getCardName(VIRTUAL_EC_CARD_REL11)[0]);
    M_CHECK('N' == virtualEcLogic_getCardName(VIRTUAL_EC_CARD_NANO11)[0]);
    M_CHECK('?' == virtualEcLogic_getCardName(VIRTUAL_EC_CARD_COUNT)[0]);
}

int main(void)
{
    test_defaults();
    test_validLines();
    test_invalidLines();
    test_pulses();
    test_cardNames();

    if(0 == this_failCount)
    {
        printf("OK: alle Tests bestanden\n");
    }
    else
    {
        printf("%d Tests fehlgeschlagen\n", this_failCount);
    }
    return (0 == this_failCount) ? 0 : 1;
}
