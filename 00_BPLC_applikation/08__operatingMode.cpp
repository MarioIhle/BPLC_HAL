/**
 * @file    08__operatingMode.cpp
 * @brief   Betriebsarten Diagnose und Simulation sowie Textzeilen vom Host.
 *
 *          - DIAGNOSE:   App steht, der Host schreibt Ausgaenge ("#DIAG OUT ..."), Eingaenge sind live.
 *                        Ohne Host-Daten fuer HOST_LOST_TIMEOUT_MS_5000 wechselt die BPLC nach STOP.
 *          - SIMULATION: App laeuft, alle Karten ausser der MCU11 sind virtuell. Der Host setzt
 *                        Eingaenge ("#VEC IN ..."), Ausgaenge werden nur gemeldet.
 *                        Die Kartenquelle wird im Flash gespeichert und gilt ab dem naechsten Start.
 *                        Das Build-Flag BPLC_VIRTUAL_EC erzwingt die Simulation (Desk-HIL).
 *
 *          Meldungen an den Host:
 *          - "#MODE <INIT|STOP|RUN|SAFE|DIAG|SIM> <REAL|VIRTUAL>"
 *          - "#IO ..." / "#IO END" (siehe BPLC_ecDiagnose.cpp)
 *          - IO-Stream (Kommando 0x16): alle IO_STREAM_INTERVAL_MS_50 nur geaenderte Kanaele als "#IOC ...",
 *            endet ohne Host nach HOST_LOST_TIMEOUT_MS_5000
 *          - "#DIAG OK <Zeile>" / "#DIAG ERR <Grund> <Zeile>"
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "BPLC.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define HOST_LOST_TIMEOUT_MS_5000   5000
#define IO_STREAM_INTERVAL_MS_50    50
#define FLASH_KEY_SIMULATION        "simulation"
#define HOST_LINE_PREFIX_VEC        "#VEC"
#define HOST_LINE_PREFIX_DIAG       "#DIAG"

static const char* const arrModeNames[APP_MODE__COUNT] =
{
    "INIT", "STOP", "RUN", "SAFE", "DIAG", "SIM"
};

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Liest die Kartenquelle aus dem Flash. Muss vor setupHardware() laufen,
 *         da die Karten dort echt oder virtuell angelegt werden.
 */
void BPLC::setupOperatingMode()
{
#ifdef BPLC_VIRTUAL_EC
    this->APP_APP.operatingMode.isSimulation = true;
    this->printLog("SIMULATION FORCED BY BUILD FLAG", __FILENAME__, __LINE__);
#else
    this->APP_APP.operatingMode.isSimulation = this->parameterFlash.getBool(FLASH_KEY_SIMULATION, false);
#endif
    if(this->APP_APP.operatingMode.isSimulation)
    {
        this->printLog("EXTENSION CARDS ARE VIRTUAL", __FILENAME__, __LINE__);
    }
    else
    {
        //Echte Karten, Normalbetrieb
    }
    this->hostPc.setKeepAliveInterval(HOST_LOST_TIMEOUT_MS_5000);
    this->APP_APP.operatingMode.isIoStreamEnabled = false;
    this->APP_APP.operatingMode.to_ioStream.setInterval(IO_STREAM_INTERVAL_MS_50, true);
}

/**
 * @brief  Verteilt Host-Textzeilen und ueberwacht den Host im Diagnosemodus.
 */
void BPLC::tickOperatingMode()
{
    if(this->hostPc.lineAvailable())
    {
        this->handleHostLine(this->hostPc.getLine());
    }
    else
    {
        //Keine Textzeile
    }

    const bool IS_DIAGNOSE  = (APP_MODE__DIAGNOSE == this->APP_APP.deviceMode);
    const bool IS_HOST_LOST = (!this->hostPc.available());
    if(IS_DIAGNOSE && IS_HOST_LOST)
    {
        //Kein Host mehr, Ausgaenge nicht unbeaufsichtigt lassen
        this->printLog("HOST LOST, LEAVE DIAGNOSE", __FILENAME__, __LINE__);
        this->setDeviceModeInternal(APP_MODE__STOP);
    }
    else
    {
        //Host aktiv oder nicht im Diagnosemodus
    }

    //Stream nur mit Host, sonst laeuft der Sendepuffer ohne Leser voll
    if(IS_HOST_LOST && this->APP_APP.operatingMode.isIoStreamEnabled)
    {
        this->setIoStream(false);
    }
    else
    {
        //Stream aus oder Host aktiv
    }

    const bool IS_STREAM_DUE = (this->APP_APP.operatingMode.isIoStreamEnabled && this->APP_APP.operatingMode.to_ioStream.checkAndReset());
    if(IS_STREAM_DUE)
    {
        if(nullptr != this->ecmForSlowSpeed)
        {
            this->ecmForSlowSpeed->printIoStates(true);
        }
        else
        {
            //Kein ECM angelegt
        }
        if(nullptr != this->ecmForHighSpeed)
        {
            this->ecmForHighSpeed->printIoStates(true);
        }
        else
        {
            //Kein schnelles ECM angelegt
        }
    }
    else
    {
        //Stream aus oder Abstand noch nicht erreicht
    }
}

/**
 * @brief  Speichert die Kartenquelle und startet neu, damit die Karten passend angelegt werden.
 *         Ist die Quelle schon passend, wird nur die Betriebsart gewechselt.
 * @param  IS_SIMULATION  TRUE fuer virtuelle Karten.
 */
void BPLC::requestSimulation(const bool IS_SIMULATION)
{
    const bool IS_SOURCE_MATCHING = (IS_SIMULATION == this->APP_APP.operatingMode.isSimulation);

    if(IS_SOURCE_MATCHING)
    {
        this->setDeviceModeInternal(IS_SIMULATION ? APP_MODE__SIMULATION : APP_MODE__RUN);
    }
    else
    {
#ifdef BPLC_VIRTUAL_EC
        //Build-Flag erzwingt virtuelle Karten, echte Karten sind nicht waehlbar
        this->printLog("SIMULATION FORCED BY BUILD FLAG, STAY IN SIMULATION", __FILENAME__, __LINE__);
        this->setDeviceModeInternal(APP_MODE__SIMULATION);
#else
        this->parameterFlash.putBool(FLASH_KEY_SIMULATION, IS_SIMULATION);
        this->printLog(IS_SIMULATION ? "SWITCH TO VIRTUAL CARDS, reboot..." : "SWITCH TO REAL CARDS, reboot...", __FILENAME__, __LINE__);
        this->setDeviceModeInternal(APP_MODE__STOP);
        this->triggerSoftReset();
#endif
    }
}

/**
 * @brief  Wertet eine Textzeile vom Host aus: "#VEC ..." fuer die virtuellen Karten,
 *         "#DIAG ..." fuer den Diagnosemodus.
 * @param  LINE  Zeile ohne Zeilenende.
 */
void BPLC::handleHostLine(const String LINE)
{
    const bool IS_VEC  = LINE.startsWith(HOST_LINE_PREFIX_VEC);
    const bool IS_DIAG = LINE.startsWith(HOST_LINE_PREFIX_DIAG);

    if(IS_VEC)
    {
        HAL_VIRTUAL::handleCommandLine(LINE);
    }
    else if(IS_DIAG)
    {
        sDiagnoseCommand_t command;
        diagnoseLogic_parseLine(LINE.c_str(), &command);

        eDiagnoseWriteResult_t writeResult = DIAGNOSE_WRITE_INVALID_LINE;
        const bool IS_COMMAND_VALID = (DIAGNOSE_COMMAND_WRITE_OUTPUT == command.command);
        const bool IS_DIAGNOSE      = (APP_MODE__DIAGNOSE == this->APP_APP.deviceMode);

        if(!IS_COMMAND_VALID)
        {
            writeResult = DIAGNOSE_WRITE_INVALID_LINE;
        }
        else if(!IS_DIAGNOSE)
        {
            writeResult = DIAGNOSE_WRITE_NOT_IN_DIAGNOSE;
        }
        else
        {
            writeResult = DIAGNOSE_WRITE_CARD_NOT_FOUND;
            if(nullptr != this->ecmForSlowSpeed)
            {
                writeResult = this->ecmForSlowSpeed->writeOutput(&command);
            }
            else
            {
                //Kein ECM angelegt
            }
            const bool IS_NOT_FOUND = (DIAGNOSE_WRITE_CARD_NOT_FOUND == writeResult);
            if(IS_NOT_FOUND && (nullptr != this->ecmForHighSpeed))
            {
                writeResult = this->ecmForHighSpeed->writeOutput(&command);
            }
            else
            {
                //Gefunden oder kein schnelles ECM
            }
        }

        if(DIAGNOSE_WRITE_OK == writeResult)
        {
            Serial.print("#DIAG OK " + LINE + "\r\n");
        }
        else
        {
            Serial.print("#DIAG ERR " + String(diagnoseLogic_getWriteResultName(writeResult)) + " " + LINE + "\r\n");
        }
    }
    else
    {
        Serial.print("#ERR UNKNOWN LINE " + LINE + "\r\n");
    }
}

/**
 * @brief  Setzt alle Ausgaenge der Erweiterungskarten auf 0, MCU11 ausgenommen.
 */
void BPLC::resetAllOutputs()
{
    if(nullptr != this->ecmForSlowSpeed)
    {
        this->ecmForSlowSpeed->resetAllOutputs();
    }
    else
    {
        //Kein ECM angelegt
    }
    if(nullptr != this->ecmForHighSpeed)
    {
        this->ecmForHighSpeed->resetAllOutputs();
    }
    else
    {
        //Kein schnelles ECM angelegt
    }
}

/**
 * @brief  Meldet Betriebsart und Kartenquelle in fester Form an den Host.
 */
void BPLC::printDeviceMode()
{
    const bool  IS_MODE_VALID = (APP_MODE__COUNT > this->APP_APP.deviceMode);
    const char* p_modeName    = IS_MODE_VALID ? arrModeNames[this->APP_APP.deviceMode] : "?";

    Serial.print("#MODE " + String(p_modeName) + (this->APP_APP.operatingMode.isSimulation ? " VIRTUAL\r\n" : " REAL\r\n"));
}

/**
 * @brief  Meldet alle Kanaele beider ECMs, Abschluss "#IO END".
 */
void BPLC::printIoStates()
{
    if(nullptr != this->ecmForSlowSpeed)
    {
        this->ecmForSlowSpeed->printIoStates(false);
    }
    else
    {
        //Kein ECM angelegt
    }
    if(nullptr != this->ecmForHighSpeed)
    {
        this->ecmForHighSpeed->printIoStates(false);
    }
    else
    {
        //Kein schnelles ECM angelegt
    }
    Serial.print("#IO END\r\n");
}

/**
 * @brief  Schaltet die laufende Meldung geaenderter Kanaele ("#IOC ...") ein oder aus.
 *         Beim Einschalten wird einmal der volle Stand gesendet, damit der Host vollstaendig ist.
 * @param  IS_ENABLED  TRUE zum Einschalten.
 */
void BPLC::setIoStream(const bool IS_ENABLED)
{
    this->APP_APP.operatingMode.isIoStreamEnabled = IS_ENABLED;
    if(IS_ENABLED)
    {
        this->printIoStates();
    }
    else
    {
        //Stream aus, keine weiteren Meldungen
    }
    Serial.print(IS_ENABLED ? "#IO STREAM ON\r\n" : "#IO STREAM OFF\r\n");
}
