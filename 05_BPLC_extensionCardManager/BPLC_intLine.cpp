//---------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------
#include "BPLC_intLine.h"
#include "SpecialFunctions.h"
#include "BPLC_logPrint.h"

//---------------------------------------------------
// B - privater Bereich
//---------------------------------------------------
#define INT_LINE_PIN_NOT_DEFINED 0xFF

typedef struct
{
    uint8_t                 pin;                ///< GPIO der INT Leitung
    volatile uint32_t       eventCount;         ///< Wird nur von der ISR erhoeht
    TaskHandle_t volatile   task;               ///< Bei INT zu weckender Task, nullptr = keiner
    struct
    {
        Timeout             to_stuckLow;        ///< Laeuft, solange die Leitung LOW ist
        bool                isStuckLogged;      ///< Dauerhaftes LOW wurde bereits geloggt
    }diagnosis;
}sIntLine_t;

static sIntLine_t this_intLine = {INT_LINE_PIN_NOT_DEFINED, 0, nullptr, {Timeout(), false}};

static void IRAM_ATTR this_isr();

//---------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------
void intLine_begin(const uint8_t PIN)
{
    this_intLine.pin = PIN;
    this_intLine.diagnosis.to_stuckLow.setInterval(INT_LINE_STUCK_LOW_TIMEOUT_MS_1000, false);
    this_intLine.diagnosis.to_stuckLow.stop();
    this_intLine.diagnosis.isStuckLogged = false;

    pinMode(PIN, INPUT_PULLUP);
    attachInterrupt(PIN, this_isr, FALLING);
}
uint32_t intLine_getEventCount()
{
    return this_intLine.eventCount;
}
bool intLine_isActive()
{
    bool isActive = false;

    const bool IS_PIN_DEFINED = (INT_LINE_PIN_NOT_DEFINED != this_intLine.pin);
    if(IS_PIN_DEFINED)
    {
        isActive = (LOW == digitalRead(this_intLine.pin));
    }
    else
    {
        //Keine MCU initialisiert, Leitung gilt als frei
    }

    return isActive;
}
bool intLine_registerTask(const TaskHandle_t TASK)
{
    const bool IS_TASK_VALID    = (nullptr != TASK);
    const bool IS_SLOT_FREE     = (nullptr == this_intLine.task);
    const bool IS_REGISTERED    = (IS_TASK_VALID && IS_SLOT_FREE);

    if(IS_REGISTERED)
    {
        this_intLine.task = TASK;
    }
    else
    {
        BPLC_logPrint log;
        log.printLog("INT LINE: TASK NOT REGISTERED", __FILENAME__, __LINE__);
    }

    return IS_REGISTERED;
}
void intLine_tick()
{
    const bool INT_LINE_ACTIVE = intLine_isActive();

    if(INT_LINE_ACTIVE)
    {
        const bool SUPERVISION_NOT_STARTED = (TIMEOUT_STATE__NOT_STATED == this_intLine.diagnosis.to_stuckLow.getState());
        if(SUPERVISION_NOT_STARTED)
        {
            this_intLine.diagnosis.to_stuckLow.reset();
        }
        else
        {
            //Ueberwachung laeuft bereits
        }
        //Bleibt die Leitung trotz Lesen LOW, wird ein PCF an der Leitung nicht gelesen
        const bool LOG_STUCK_LOW = (this_intLine.diagnosis.to_stuckLow.check() && (!this_intLine.diagnosis.isStuckLogged));
        if(LOG_STUCK_LOW)
        {
            BPLC_logPrint log;
            log.printLog("INT LINE LOW FOR > " + String(INT_LINE_STUCK_LOW_TIMEOUT_MS_1000) + "ms, PCF NOT READ?", __FILENAME__, __LINE__);
            this_intLine.diagnosis.isStuckLogged = true;
        }
        else
        {
            //Noch nicht abgelaufen oder bereits geloggt
        }
    }
    else
    {
        if(this_intLine.diagnosis.isStuckLogged)
        {
            BPLC_logPrint log;
            log.printLog("INT LINE RELEASED", __FILENAME__, __LINE__);
        }
        else
        {
            //Kein dauerhaftes LOW geloggt, nichts zu melden
        }
        this_intLine.diagnosis.to_stuckLow.stop();
        this_intLine.diagnosis.isStuckLogged = false;
    }
}

//---------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------
/**
 * @brief ISR der INT Leitung: zaehlt das Ereignis und weckt den registrierten Task.
 */
static void IRAM_ATTR this_isr()
{
    BaseType_t          higherPriorityTaskWoken = pdFALSE;
    const TaskHandle_t  TASK                    = this_intLine.task;

    this_intLine.eventCount++;

    if(nullptr != TASK)
    {
        vTaskNotifyGiveFromISR(TASK, &higherPriorityTaskWoken);
    }
    else
    {
        //Kein Echtzeit Task registriert
    }

    if(pdFALSE != higherPriorityTaskWoken)
    {
        portYIELD_FROM_ISR();
    }
    else
    {
        //Kein hoeher priorisierter Task geweckt
    }
}
