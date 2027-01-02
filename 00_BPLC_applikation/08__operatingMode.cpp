/**
 * @file    08__operatingMode.cpp
 * @brief   Betriebsarten Hardware-Diagnose und Simulation sowie Textzeilen vom Host.
 *
 *          - RUN, SIMULATION und DIAGNOSE sind Startbetriebsarten. Die gewaehlte wird im Flash
 *            gespeichert, ein Wechsel startet die BPLC neu, nach INIT gilt die gespeicherte.
 *            STOP und SAFE_STATE werden nicht gespeichert.
 *          - DIAGNOSE (Hardware-Diagnose): App steht, immer echte Karten, der Host schreibt
 *                        Ausgaenge ("#DIAG OUT ..."), Eingaenge sind live. Ohne Host-Daten fuer
 *                        HOST_LOST_TIMEOUT_MS_5000 gehen alle Ausgaenge auf 0, die Betriebsart bleibt.
 *          - SIMULATION: App laeuft, alle Karten ausser der MCU11 sind virtuell. Der Host setzt
 *                        Eingaenge ("#VEC IN ..."), Ausgaenge werden nur gemeldet.
 *                        Das Build-Flag BPLC_VIRTUAL_EC erzwingt die Simulation (Desk-HIL),
 *                        die Hardware-Diagnose ist dort nicht verfuegbar.
 *
 *          Meldungen an den Host:
 *          - "#MODE <INIT|STOP|RUN|SAFE|DIAG|SIM> <REAL|VIRTUAL> <RUN|SIM|DIAG>" (letztes Feld: Startbetriebsart)
 *          - "#IO ..." / "#IO END" (siehe BPLC_ecDiagnose.cpp)
 *          - IO-Stream (Kommando 0x16): alle IO_STREAM_INTERVAL_MS_50 nur geaenderte Kanaele als "#IOC ...",
 *            endet ohne Host nach HOST_LOST_TIMEOUT_MS_5000
 *          - "#DIAG OK <Zeile>" / "#DIAG ERR <Grund> <Zeile>"
 *          - "#NAME OK <Text>" / "#NAME ERR <Grund>" auf "#NAME <Text>" (Geraetename, siehe deviceName.h)
 *          - Fehlerliste (Kommando 0x0D): "#ERR <Code> <Zeit_ms> <Datei> <Zeile> <Text>", Abschluss "#ERR END"
 *          - Tasklaufzeiten (Kommando 0x0E): "#TASK <Name> <Kern|-> <Prio> <Durchlaeufe> <Mittel_us> <Max_us> <StackFrei_Byte>",
 *            Werte seit der letzten Abfrage, Abschluss "#TASK END"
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
#define FLASH_KEY_BOOT_MODE         "bootMode"
#define FLASH_KEY_SIMULATION        "simulation"    ///< Bis 2.8.0: Kartenquelle als BOOL, nur noch gelesen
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
 * @brief  Liest die Startbetriebsart aus dem Flash. Muss vor setupHardware() laufen,
 *         da die Karten dort echt oder virtuell angelegt werden.
 */
void BPLC::setupOperatingMode()
{
#ifdef BPLC_VIRTUAL_EC
    this->APP_APP.operatingMode.bootMode = APP_MODE__SIMULATION;
    this->printLog("SIMULATION FORCED BY BUILD FLAG", __FILENAME__, __LINE__);
#else
    this->APP_APP.operatingMode.bootMode = this->loadBootMode();
#endif
    this->APP_APP.operatingMode.isSimulation      = (APP_MODE__SIMULATION == this->APP_APP.operatingMode.bootMode);
    this->APP_APP.operatingMode.isHostLostHandled = false;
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

    const bool IS_DIAGNOSE         = (APP_MODE__DIAGNOSE == this->APP_APP.deviceMode);
    const bool IS_HOST_LOST        = (!this->hostPc.available());
    const bool IS_HOST_LOST_NEW    = (IS_DIAGNOSE && IS_HOST_LOST && (!this->APP_APP.operatingMode.isHostLostHandled));
    if(IS_HOST_LOST_NEW)
    {
        //Ausgaenge nicht unbeaufsichtigt lassen; die Diagnose bleibt, bis RUN oder SIMULATION gewaehlt wird
        this->printLog("HOST LOST, ALL OUTPUTS OFF", __FILENAME__, __LINE__);
        this->resetAllOutputs();
        this->APP_APP.operatingMode.isHostLostHandled = true;
    }
    else if(!IS_HOST_LOST)
    {
        this->APP_APP.operatingMode.isHostLostHandled = false;
    }
    else
    {
        //Host weiter weg, Ausgaenge bereits auf 0 oder nicht in der Diagnose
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
 * @brief  Waehlt eine Startbetriebsart (RUN, SIMULATION, DIAGNOSE). Weicht sie von der
 *         gespeicherten ab, wird sie gespeichert und die BPLC startet darin neu, damit die
 *         Karten passend angelegt werden. Sonst wird nur die Betriebsart gewechselt.
 * @param  MODE  APP_MODE__RUN, APP_MODE__SIMULATION oder APP_MODE__DIAGNOSE.
 */
void BPLC::requestBootMode(const e_APP_MODE_t MODE)
{
    const bool IS_BOOT_MODE = ((APP_MODE__RUN == MODE) || (APP_MODE__SIMULATION == MODE) || (APP_MODE__DIAGNOSE == MODE));
    const bool IS_SAME_BOOT = (MODE == this->APP_APP.operatingMode.bootMode);

    if(!IS_BOOT_MODE)
    {
        this->printLog("NO BOOT MODE, IGNORED", __FILENAME__, __LINE__);
    }
    else if(IS_SAME_BOOT)
    {
        this->setDeviceModeInternal(MODE);
    }
    else
    {
#ifdef BPLC_VIRTUAL_EC
        //Build-Flag erzwingt virtuelle Karten, echte Karten und Hardware-Diagnose sind nicht waehlbar
        if(APP_MODE__DIAGNOSE == MODE)
        {
            this->printLog("HW DIAGNOSE NOT AVAILABLE, VIRTUAL EC BUILD", __FILENAME__, __LINE__);
        }
        else
        {
            this->printLog("SIMULATION FORCED BY BUILD FLAG, STAY IN SIMULATION", __FILENAME__, __LINE__);
        }
        this->setDeviceModeInternal(APP_MODE__SIMULATION);
#else
        const bool  IS_MODE_VALID = (APP_MODE__COUNT > MODE);
        const char* p_modeName    = IS_MODE_VALID ? arrModeNames[MODE] : "?";
        this->parameterFlash.putUChar(FLASH_KEY_BOOT_MODE, (uint8_t)MODE);
        this->printLog("SWITCH TO " + String(p_modeName) + ", reboot...", __FILENAME__, __LINE__);
        this->setDeviceModeInternal(APP_MODE__STOP);
        this->triggerSoftReset();
#endif
    }
}

/**
 * @brief  Liest die gespeicherte Startbetriebsart. Ohne Eintrag gilt die Kartenquelle bis 2.8.0,
 *         damit eine BPLC aus der Simulation nach dem Update wieder in der Simulation startet.
 * @return APP_MODE__RUN, APP_MODE__SIMULATION oder APP_MODE__DIAGNOSE.
 */
e_APP_MODE_t BPLC::loadBootMode()
{
    e_APP_MODE_t bootMode = APP_MODE__RUN;
    const bool IS_STORED = this->parameterFlash.isKey(FLASH_KEY_BOOT_MODE);

    if(IS_STORED)
    {
        const e_APP_MODE_t STORED_MODE = (e_APP_MODE_t)this->parameterFlash.getUChar(FLASH_KEY_BOOT_MODE, (uint8_t)APP_MODE__RUN);
        const bool IS_VALID = ((APP_MODE__RUN == STORED_MODE) || (APP_MODE__SIMULATION == STORED_MODE) || (APP_MODE__DIAGNOSE == STORED_MODE));
        if(IS_VALID)
        {
            bootMode = STORED_MODE;
        }
        else
        {
            //Ungueltiger Eintrag, Normalbetrieb
        }
    }
    else if(this->parameterFlash.getBool(FLASH_KEY_SIMULATION, false))
    {
        bootMode = APP_MODE__SIMULATION;
    }
    else
    {
        //Kein Eintrag, Normalbetrieb
    }
    return bootMode;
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
    else if(deviceName_isNameLine(LINE.c_str()))
    {
        this->handleNameLine(LINE);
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
 * @brief  Meldet Betriebsart, Kartenquelle und Startbetriebsart in fester Form an den Host.
 */
void BPLC::printDeviceMode()
{
    const bool  IS_MODE_VALID = (APP_MODE__COUNT > this->APP_APP.deviceMode);
    const char* p_modeName    = IS_MODE_VALID ? arrModeNames[this->APP_APP.deviceMode] : "?";
    const bool  IS_BOOT_VALID = (APP_MODE__COUNT > this->APP_APP.operatingMode.bootMode);
    const char* p_bootName    = IS_BOOT_VALID ? arrModeNames[this->APP_APP.operatingMode.bootMode] : "?";
    const char* p_sourceName  = this->APP_APP.operatingMode.isSimulation ? "VIRTUAL" : "REAL";

    Serial.print("#MODE " + String(p_modeName) + " " + String(p_sourceName) + " " + String(p_bootName) + "\r\n");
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

/**
 * @brief  Meldet alle gesetzten Systemfehler in fester Form, Abschluss "#ERR END".
 */
void BPLC::printErrorList()
{
    ERROR_errorText errorText;
    const uint8_t   ERROR_COUNT = this->systemErrorManager.getErrorCount();

    for(uint8_t errorIndex = 0; errorIndex < ERROR_COUNT; errorIndex++)
    {
        const s_error_t* const P_ERROR = this->systemErrorManager.getError(errorIndex);
        Serial.print("#ERR " + String((uint8_t)P_ERROR->errorCode) + " " + String((uint32_t)P_ERROR->timestamp) + " "
                     + P_ERROR->file + " " + String(P_ERROR->line) + " " + errorText.getErrorCodeText(P_ERROR->errorCode) + "\r\n");
    }
    Serial.print("#ERR END\r\n");
}

/**
 * @brief  Meldet die Zykluszeiten der Tasks seit der letzten Abfrage, Abschluss "#TASK END".
 */
void BPLC::printTaskLoad()
{
    sTaskMonitorReport_t report;
    taskMonitor_getReport(&report);

    for(uint8_t taskIndex = 0; taskIndex < report.taskCount; taskIndex++)
    {
        const sTaskMonitorTask_t* const P_TASK = &report.arrTasks[taskIndex];
        const bool   IS_BOUND  = (TASK_MONITOR_CORE_ANY != P_TASK->core);
        const String CORE_TEXT = IS_BOUND ? String(P_TASK->core) : String("-");
        Serial.print("#TASK " + String(P_TASK->arrName) + " " + CORE_TEXT + " " + String(P_TASK->priority) + " "
                     + String(P_TASK->cycleCount) + " " + String(P_TASK->averageCycle_us) + " " + String(P_TASK->maxCycle_us) + " "
                     + String(P_TASK->stackFree_bytes) + "\r\n");
    }
    Serial.print("#TASK END\r\n");
}
