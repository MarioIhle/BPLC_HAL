/**
 * @file    test_positionEncoder.cpp
 * @brief   PC-Test des Positionsencoders: Richtung, Ueberlauf an 0, Z Index, Gradumrechnung.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis (Standartlibs liegt neben BPLC_HAL):
 *          clang++ -std=c++14 -Wall -Wextra -Wconversion -Itest/test_native_positionEncoder/stub
 *              -I03_BPLC_ioBaseTypes -I03_BPLC_ioBaseTypes/types
 *              -I../Standartlibs/digitalDebouncer -I../Standartlibs/SpecialFunctions
 *              test/test_native_positionEncoder/test_positionEncoder.cpp
 *              ../Standartlibs/digitalDebouncer/digitalDebouncer.cpp ../Standartlibs/SpecialFunctions/timeout.cpp
 *              -o test_positionEncoder
 */
#include "positionEncoder.h"

#include <stdio.h>

#define PULSES_PER_REV_100      100
#define COUNTS_PER_REV_400      400
#define SETTLE_MS_3             3       ///< laenger als die Entprellzeit von 2 ms
#define STEPS_PER_CYCLE_4       4
#define HALF_REV_COUNTS_200     200
#define DEGREE_180              180
#define DEGREE_90               90
#define QUARTER_REV_COUNTS_100  100

static int              this_failCount  = 0;
static unsigned long    this_now_ms     = 1000;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

unsigned long millis() { return this_now_ms; }

//Vorwaertsfolge ab 00 (A eilt B voraus): 10 -> 11 -> 01 -> 00
static const bool ARR_FORWARD_A[STEPS_PER_CYCLE_4] = {true,  true, false, false};
static const bool ARR_FORWARD_B[STEPS_PER_CYCLE_4] = {false, true, true,  false};

/**
 * @brief Legt einen Spurzustand an und haelt ihn, bis der Entpreller ihn uebernommen hat.
 */
static void this_apply(positionEncoder* const cp_encoder, const bool STATE_A, const bool STATE_B, const bool STATE_Z)
{
    u_HAL_DATA_t data;
    memset(&data, 0, sizeof(u_HAL_DATA_t));
    data.encoderData.stateA = STATE_A;
    data.encoderData.stateB = STATE_B;
    data.encoderData.stateZ = STATE_Z;
    cp_encoder->setHalData(&data);
    this_now_ms += SETTLE_MS_3;
    //Entpreller: erster Aufruf startet, zweiter schaltet um, dritter uebernimmt den Pegel
    cp_encoder->setHalData(&data);
    cp_encoder->setHalData(&data);
}

/**
 * @brief Dreht um eine Anzahl Striche vorwaerts (positiv) oder rueckwaerts (negativ).
 */
static void this_turn(positionEncoder* const cp_encoder, const int PULSES)
{
    const bool IS_FORWARD = (0 < PULSES);
    const int  PULSE_COUNT = IS_FORWARD ? PULSES : -PULSES;
    for(int pulseIndex = 0; pulseIndex < PULSE_COUNT; pulseIndex++)
    {
        for(int stepIndex = 0; stepIndex < STEPS_PER_CYCLE_4; stepIndex++)
        {
            //Rueckwaerts: Vorwaertsfolge rueckwaerts ablaufen, Startzustand 00 ist letzter Eintrag
            const int SEQUENCE_INDEX = IS_FORWARD ? stepIndex : ((STEPS_PER_CYCLE_4 - 2 - stepIndex + STEPS_PER_CYCLE_4) % STEPS_PER_CYCLE_4);
            this_apply(cp_encoder, ARR_FORWARD_A[SEQUENCE_INDEX], ARR_FORWARD_B[SEQUENCE_INDEX], false);
        }
    }
}

/**
 * @brief Erzeugt einen Z Impuls an der aktuellen Position (A/B = 00).
 */
static void this_zIndex(positionEncoder* const cp_encoder)
{
    this_apply(cp_encoder, false, false, true);
    this_apply(cp_encoder, false, false, false);
}

static void this_testInvalidWithoutZ(void)
{
    //static: digitalInput/digitalDebouncer initialisieren nicht alle Felder, auf dem Geraet liegen die Objekte global
    static positionEncoder encoder(PULSES_PER_REV_100);
    this_apply(&encoder, false, false, false);
    this_turn(&encoder, 10);
    M_CHECK(0 == encoder.getPositionIncrement());
    M_CHECK(0 == encoder.getPositionInDegree());
}

static void this_testForwardBackward(void)
{
    //static: digitalInput/digitalDebouncer initialisieren nicht alle Felder, auf dem Geraet liegen die Objekte global
    static positionEncoder encoder(PULSES_PER_REV_100);
    this_apply(&encoder, false, false, false);
    this_zIndex(&encoder);
    M_CHECK(0 == encoder.getPositionIncrement());

    this_turn(&encoder, 1);
    M_CHECK(STEPS_PER_CYCLE_4 == encoder.getPositionIncrement());

    this_turn(&encoder, -1);
    M_CHECK(0 == encoder.getPositionIncrement());

    this_turn(&encoder, 25);
    M_CHECK(QUARTER_REV_COUNTS_100 == encoder.getPositionIncrement());
    M_CHECK(DEGREE_90 == encoder.getPositionInDegree());
}

static void this_testWrapBelowZero(void)
{
    //static: digitalInput/digitalDebouncer initialisieren nicht alle Felder, auf dem Geraet liegen die Objekte global
    static positionEncoder encoder(PULSES_PER_REV_100);
    this_apply(&encoder, false, false, false);
    this_zIndex(&encoder);

    this_turn(&encoder, -1);
    M_CHECK((COUNTS_PER_REV_400 - STEPS_PER_CYCLE_4) == encoder.getPositionIncrement());
    M_CHECK(356 == encoder.getPositionInDegree());
}

static void this_testRevolution(void)
{
    //static: digitalInput/digitalDebouncer initialisieren nicht alle Felder, auf dem Geraet liegen die Objekte global
    static positionEncoder encoder(PULSES_PER_REV_100);
    this_apply(&encoder, false, false, false);
    this_zIndex(&encoder);

    this_turn(&encoder, PULSES_PER_REV_100 / 2);
    M_CHECK(HALF_REV_COUNTS_200 == encoder.getPositionIncrement());
    M_CHECK(DEGREE_180 == encoder.getPositionInDegree());

    this_turn(&encoder, PULSES_PER_REV_100 / 2);
    M_CHECK(0 == encoder.getPositionIncrement());
    M_CHECK(0 == encoder.getPositionInDegree());
}

static void this_testZResetsPosition(void)
{
    //static: digitalInput/digitalDebouncer initialisieren nicht alle Felder, auf dem Geraet liegen die Objekte global
    static positionEncoder encoder(PULSES_PER_REV_100);
    this_apply(&encoder, false, false, false);
    this_zIndex(&encoder);
    this_turn(&encoder, 30);
    M_CHECK(120 == encoder.getPositionIncrement());

    this_zIndex(&encoder);
    M_CHECK(0 == encoder.getPositionIncrement());
}

static void this_testDoubleChangeIgnored(void)
{
    //static: digitalInput/digitalDebouncer initialisieren nicht alle Felder, auf dem Geraet liegen die Objekte global
    static positionEncoder encoder(PULSES_PER_REV_100);
    this_apply(&encoder, false, false, false);
    this_zIndex(&encoder);

    //00 -> 11: beide Spuren gleichzeitig, Richtung unbekannt
    this_apply(&encoder, true, true, false);
    M_CHECK(0 == encoder.getPositionIncrement());
    this_apply(&encoder, false, false, false);
    M_CHECK(0 == encoder.getPositionIncrement());
}

static void this_testBounceIgnored(void)
{
    //static: digitalInput/digitalDebouncer initialisieren nicht alle Felder, auf dem Geraet liegen die Objekte global
    static positionEncoder encoder(PULSES_PER_REV_100);
    this_apply(&encoder, false, false, false);
    this_zIndex(&encoder);

    //A prellt kuerzer als die Entprellzeit: kein Schritt
    u_HAL_DATA_t data;
    memset(&data, 0, sizeof(u_HAL_DATA_t));
    data.encoderData.stateA = true;
    encoder.setHalData(&data);
    this_now_ms += 1;
    data.encoderData.stateA = false;
    encoder.setHalData(&data);
    this_now_ms += SETTLE_MS_3;
    encoder.setHalData(&data);
    encoder.setHalData(&data);
    M_CHECK(0 == encoder.getPositionIncrement());
}

int main(void)
{
    this_testInvalidWithoutZ();
    this_testForwardBackward();
    this_testWrapBelowZero();
    this_testRevolution();
    this_testZResetsPosition();
    this_testDoubleChangeIgnored();
    this_testBounceIgnored();

    if(0 == this_failCount)
    {
        printf("alle Tests bestanden\n");
    }
    else
    {
        printf("%d Fehler\n", this_failCount);
    }
    return (0 == this_failCount) ? 0 : 1;
}
