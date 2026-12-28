/**
 * @file    test_hmiEncoder.cpp
 * @brief   PC-Test des Bedienencoders: Rastungen, Hysterese, Puffer, Drehrichtung, Taster, Quadraturdecoder.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis (Standartlibs liegt neben BPLC_HAL):
 *          clang++ -std=c++14 -Wall -Wextra -Wconversion -Itest/test_native_hmiEncoder/stub
 *              -Itest/test_native_positionEncoder/stub -I03_BPLC_ioBaseTypes -I03_BPLC_ioBaseTypes/types -I13_HAL_DIN11
 *              -I../Standartlibs/digitalDebouncer -I../Standartlibs/SpecialFunctions
 *              test/test_native_hmiEncoder/test_hmiEncoder.cpp 13_HAL_DIN11/quadratureDecoder.cpp
 *              ../Standartlibs/digitalDebouncer/digitalDebouncer.cpp ../Standartlibs/SpecialFunctions/timeout.cpp
 *              -o test_hmiEncoder
 */
#include "hmiEncoder.h"
#include "quadratureDecoder.h"

#include <stdio.h>

#define SETTLE_MS_20        20      ///< laenger als die Entprellzeit des Tasters
#define JITTER_COUNT_20     20
#define STEPS_PER_CYCLE_4   4

static int              this_failCount  = 0;
static unsigned long    this_now_ms     = 1000;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

unsigned long millis() { return this_now_ms; }

/** @brief Uebergibt Zaehlschritte und Tasterpegel wie die HAL. */
static void this_feed(hmiEncoder* const cp_encoder, const int16_t COUNT_DELTA, const bool BUTTON_LEVEL)
{
    u_HAL_DATA_t data;
    memset(&data, 0, sizeof(data));
    data.encoderData.countDelta = COUNT_DELTA;
    data.encoderData.stateZ     = BUTTON_LEVEL;
    cp_encoder->setHalData(&data);
}

static void this_testDetents()
{
    hmiEncoder encoder;
    this_feed(&encoder, 3, true);
    M_CHECK(MOVEMENT__IDLE == encoder.getTurningDirection());
    this_feed(&encoder, 1, true);
    M_CHECK(MOVEMENT__RIGHT == encoder.getTurningDirection());
    M_CHECK(MOVEMENT__IDLE == encoder.getTurningDirection());
    this_feed(&encoder, -4, true);
    M_CHECK(MOVEMENT__LEFT == encoder.getTurningDirection());
}

static void this_testJitter()
{
    hmiEncoder encoder;
    for(uint8_t jitterIndex = 0; jitterIndex < JITTER_COUNT_20; jitterIndex++)
    {
        this_feed(&encoder, (int16_t)((0 == (jitterIndex % 2)) ? 3 : -3), true);
        M_CHECK(MOVEMENT__IDLE == encoder.getTurningDirection());
    }
}

static void this_testBufferSurvivesPolling()
{
    //Frueher loeschte der naechste HAL-Durchlauf einen nicht abgeholten Schritt
    hmiEncoder encoder;
    this_feed(&encoder, 12, true);
    this_feed(&encoder, 0, true);
    this_feed(&encoder, 0, true);
    M_CHECK(MOVEMENT__RIGHT == encoder.getTurningDirection());
    M_CHECK(MOVEMENT__RIGHT == encoder.getTurningDirection());
    M_CHECK(MOVEMENT__RIGHT == encoder.getTurningDirection());
    M_CHECK(MOVEMENT__IDLE == encoder.getTurningDirection());
}

static void this_testInverted()
{
    hmiEncoder encoder;
    encoder.invertTurningDirection();
    this_feed(&encoder, 4, true);
    M_CHECK(MOVEMENT__LEFT == encoder.getTurningDirection());
}

static void this_testLimit()
{
    hmiEncoder  encoder;
    uint16_t    detentCount = 0;
    this_feed(&encoder, (HMI_ENCODER_COUNTS_PER_DETENT_4 * (HMI_ENCODER_MAX_PENDING_DETENTS_100 + 50)), true);
    while(MOVEMENT__IDLE != encoder.getTurningDirection())
    {
        detentCount++;
    }
    M_CHECK(HMI_ENCODER_MAX_PENDING_DETENTS_100 == detentCount);
}

static void this_setButton(hmiEncoder* const cp_encoder, const bool LEVEL)
{
    for(uint8_t tickIndex = 0; tickIndex < SETTLE_MS_20; tickIndex++)
    {
        this_now_ms++;
        this_feed(cp_encoder, 0, LEVEL);
    }
}

static void this_testButton()
{
    static hmiEncoder encoder;
    this_setButton(&encoder, true);
    M_CHECK(!encoder.isButtonDown());
    this_setButton(&encoder, false);
    M_CHECK(encoder.isButtonDown());
    M_CHECK(encoder.buttonPressed());
    this_setButton(&encoder, true);
    M_CHECK(!encoder.isButtonDown());
}

static void this_testDecoder()
{
    static const bool ARR_FORWARD_A[STEPS_PER_CYCLE_4] = {true,  true, false, false};
    static const bool ARR_FORWARD_B[STEPS_PER_CYCLE_4] = {false, true, true,  false};
    sQuadratureDecoder_t decoder = {0, false};
    int                  count   = 0;

    M_CHECK(0 == quadratureDecoder_update(&decoder, false, false).countDelta);
    for(uint8_t stepIndex = 0; stepIndex < STEPS_PER_CYCLE_4; stepIndex++)
    {
        count += quadratureDecoder_update(&decoder, ARR_FORWARD_A[stepIndex], ARR_FORWARD_B[stepIndex]).countDelta;
    }
    M_CHECK(STEPS_PER_CYCLE_4 == count);
    M_CHECK(-1 == quadratureDecoder_update(&decoder, false, true).countDelta);
    const sQuadratureStep_t LOST_STEP = quadratureDecoder_update(&decoder, true, false);
    M_CHECK(LOST_STEP.stepLost && (0 == LOST_STEP.countDelta));
}

int main()
{
    this_testDetents();
    this_testJitter();
    this_testBufferSurvivesPolling();
    this_testInverted();
    this_testLimit();
    this_testButton();
    this_testDecoder();
    printf("%s, %d Fehler\n", (0 == this_failCount) ? "OK" : "FEHLER", this_failCount);
    return (0 == this_failCount) ? 0 : 1;
}
