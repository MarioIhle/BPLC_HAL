/**
 * @file    09__signals.cpp
 * @brief   Startanzeige, Identifizieren und Tonfolgen des Buzzers.
 *
 *          Laeuft im bplcTask und blockiert nicht. Solange Startanzeige oder Identifizieren laufen, gehoert ihnen
 *          das Onboard-Display, ein Druck auf den Encoder beendet sie.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "BPLC.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#include "hmiLink.h"

#define TONE_C6_HZ_1047             1047
#define TONE_E6_HZ_1319             1319
#define TONE_G6_HZ_1568             1568
#define TONE_C7_HZ_2093             2093
#define TONE_FAULT_HZ_400           400
#define TONE_MODULE_MS_200          200     ///< Kuerzer als STARTUP_STEP_MS_300
#define TONE_APP_MS_500             500     ///< Schlusston, kuerzer als STARTUP_RESULT_MS_1500
#define TONE_FAULT_MS_600           600     ///< Kuerzer als STARTUP_STEP_FAULT_MS_800
#define TONE_IDENTIFY_MS_150        150
#define TONE_IDENTIFY_PAUSE_MS_700  700     ///< Zweiklang und Pause ergeben 1 s, im Takt von LD1
#define TONE_CONNECTED_MS_100       100
#define TONE_LOST_MS_200            200     ///< Laenger als beim Verbinden, damit der Verlust auffaellt
#define LINK_CHECK_MS_100           100
#define TONE_VOLUME_VALUE_150       150     ///< PWM-Wert wie bei den uebrigen Pieptoenen
#define IDENTIFY_COUNT_5            5
#define IDENTIFY_BLINK_MS_500       500
#define IDENTIFY_DURATION_MS_5000   5000
#define IDENTIFY_ROW_NAME_2         2
#define IDENTIFY_ROW_ADDRESS_3      3
#define WARN_BEEP_COUNT_3           3
#define WARN_BEEP_MS_100            100
#define WARN_PAUSE_MS_30000         30000
#define SINGLE_TONE_1               1
#define PLAY_ONCE_1                 1
#define DEFAULT_DISPLAY_NAME        "BPLC"

static const sHmiTone_t this_arrModuleTones[STARTUP_MODULE_COUNT] =
{
    {TONE_C6_HZ_1047, TONE_MODULE_MS_200},
    {TONE_E6_HZ_1319, TONE_MODULE_MS_200},
    {TONE_G6_HZ_1568, TONE_MODULE_MS_200},
    {TONE_C7_HZ_2093, TONE_APP_MS_500},
};
static const sHmiTone_t this_arrFaultTone[] = {{TONE_FAULT_HZ_400, TONE_FAULT_MS_600}};
static const sHmiTone_t this_arrIdentifyTones[] =
{
    {TONE_G6_HZ_1568, TONE_IDENTIFY_MS_150},
    {TONE_C7_HZ_2093, TONE_IDENTIFY_MS_150},
    {HMI_TONE_PAUSE_HZ_0, TONE_IDENTIFY_PAUSE_MS_700},
};

//Derselbe Zweiklang wie beim Identifizieren, ohne Pause: die Tonfolge gibt den Buzzer sofort wieder frei
static const sHmiTone_t this_arrConfirmTones[] =
{
    {TONE_G6_HZ_1568, TONE_IDENTIFY_MS_150},
    {TONE_C7_HZ_2093, TONE_IDENTIFY_MS_150},
};

//Aufsteigend = verbunden, absteigend = Verbindung verloren
static const sHmiTone_t this_arrConnectedTones[] =
{
    {TONE_C6_HZ_1047, TONE_CONNECTED_MS_100},
    {TONE_E6_HZ_1319, TONE_CONNECTED_MS_100},
    {TONE_G6_HZ_1568, TONE_CONNECTED_MS_100},
};
static const sHmiTone_t this_arrLostTones[] =
{
    {TONE_G6_HZ_1568, TONE_LOST_MS_200},
    {TONE_E6_HZ_1319, TONE_LOST_MS_200},
    {TONE_C6_HZ_1047, TONE_LOST_MS_200},
};

static const char* const this_arrModuleNames[STARTUP_MODULE_COUNT] = {"HAL", "Karten", "COM", "APP"};
static const char* const this_arrOffTexts[STARTUP_MODULE_COUNT]    = {"aus", "keine", "aus", "steht"};
static const char* const this_arrFaultTexts[STARTUP_MODULE_COUNT]  = {"FEHLER", "FEHLER", "kein Bus", "FEHLER"};

//Nicht in APP_SIGNAL: BPLC.h legt in jeder einbindenden Datei ein eigenes bplcBoard an, das kostet den Speicher mehrfach
static sHmiLink_t this_link;    ///< Busverbindungen fuer die Meldetoene

static const char*      this_getStateText   (const uint8_t MODULE, const eStartupState_t STATE);
static eHmiLinkState_t  this_getLinkState   (const e_COM_NODE_STATE_t NODE_STATE);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Startet die Startanzeige. Vor dem Anlegen des bplcTask aufrufen.
 */
void BPLC::setupSignals()
{
    startupCheck_init(&this->APP_SIGNAL.startup, millis());
    this->APP_SIGNAL.isIdentifyActive   = false;
    this->APP_SIGNAL.identifyStart_ms   = 0;
    this->APP_SIGNAL.shownFrequency_hz  = HMI_TONE_PAUSE_HZ_0;
    hmiLink_init(&this_link);
    this->APP_SIGNAL.linkCheck_ms       = millis();
    //Vor dem ersten Einlesen meldet der Taster "gedrueckt": erst nach einem Loslassen gilt ein Druck
    this->APP_SIGNAL.wasButtonDown      = true;
}

/**
 * @brief  Fuehrt Startanzeige, Identifizieren und Tonfolge weiter.
 */
void BPLC::tickSignals()
{
    if(this->isSignalScreenActive())
    {
        const bool IS_BUTTON_DOWN   = this->APP_HAL.ENCODER.isButtonDown();
        const bool IS_PRESSED       = (IS_BUTTON_DOWN && (!this->APP_SIGNAL.wasButtonDown));
        this->APP_SIGNAL.wasButtonDown = IS_BUTTON_DOWN;
        //Drehungen waehrend der Anzeige verwerfen, sonst blaettert das Menue danach
        (void)this->APP_HAL.ENCODER.getTurningDirection();

        if(this->APP_SIGNAL.isIdentifyActive)
        {
            const bool IS_OVER = (IDENTIFY_DURATION_MS_5000 <= (uint32_t)(millis() - this->APP_SIGNAL.identifyStart_ms));
            if(IS_OVER || IS_PRESSED)
            {
                this->finishIdentify();
            }
            else
            {
                //Anzeige laeuft
            }
        }
        else
        {
            this->tickStartup(IS_PRESSED);
        }
    }
    else
    {
        //Das Display gehoert dem Menue
    }
    this->tickLinkTones();
    this->tickTones();
}

/**
 * @brief  Prueft, ob Startanzeige oder Identifizieren das Display belegen.
 * @return TRUE, solange das Menue nicht zeichnen darf.
 */
bool BPLC::isSignalScreenActive()
{
    return (this->APP_SIGNAL.startup.isActive || this->APP_SIGNAL.isIdentifyActive);
}

/**
 * @brief  Macht die Platine erkennbar: LD1 blinkt, Zweiklang (nur bei aktivem Buzzer), Name und Adresse gross im Display.
 */
void BPLC::startIdentify()
{
    sOledScreen_t screen;
    memset(&screen, 0, sizeof(screen));

    this->APP_SIGNAL.startup.isActive   = false;
    this->APP_SIGNAL.isIdentifyActive   = true;
    this->APP_SIGNAL.identifyStart_ms   = millis();
    //Ein schon gehaltener Taster beendet die Anzeige nicht
    this->APP_SIGNAL.wasButtonDown      = true;

    this->APP_HAL.LD1_DEVICE_STATE.blinkOnce(IDENTIFY_COUNT_5, IDENTIFY_BLINK_MS_500);
    this->playTones(this_arrIdentifyTones, (uint8_t)(sizeof(this_arrIdentifyTones) / sizeof(this_arrIdentifyTones[0])), IDENTIFY_COUNT_5);

    const bool HAS_NAME = ('\0' != this->APP_APP.arrDeviceName[0]);
    screen.isDisplayOn  = true;
    screen.selectedRow  = 0;    //Heller Balken, damit die Anzeige auffaellt
    snprintf(screen.arrTitle, sizeof(screen.arrTitle), "%s", HAS_NAME ? this->APP_APP.arrDeviceName : DEFAULT_DISPLAY_NAME);
    snprintf(screen.arrHeadline, sizeof(screen.arrHeadline), "HIER!");
    snprintf(screen.arrRows[IDENTIFY_ROW_NAME_2].arrLeft, sizeof(screen.arrRows[0].arrLeft), "Name");
    snprintf(screen.arrRows[IDENTIFY_ROW_NAME_2].arrRight, sizeof(screen.arrRows[0].arrRight), "%s", HAS_NAME ? this->APP_APP.arrDeviceName : "---");
    snprintf(screen.arrRows[IDENTIFY_ROW_ADDRESS_3].arrLeft, sizeof(screen.arrRows[0].arrLeft), "Adresse");
    snprintf(screen.arrRows[IDENTIFY_ROW_ADDRESS_3].arrRight, sizeof(screen.arrRows[0].arrRight), "%u", this->APP_APP.settings.device.communication.deviceAddress);
    this->showSignalScreen(&screen);
}

/**
 * @brief  Beendet das Identifizieren und stellt LED, Warnton und Menue wieder her.
 */
void BPLC::finishIdentify()
{
    this->APP_SIGNAL.isIdentifyActive = false;
    this->stopTones();

    const bool IS_RESET_RUNNING = (TIMEOUT_STATE__NOT_STATED != this->APP_APP.softReset.to_resetDelay.getState());
    if(!IS_RESET_RUNNING)
    {
        //Das Blinken zuerst beenden, sonst lehnt der Ausgang das neue Muster ab
        this->APP_HAL.LD1_DEVICE_STATE.reset();
        this->applyModeSignals();
    }
    else
    {
        //Blinken und Ton des Neustarts weiterlaufen lassen
    }
    this->returnToMenu();
}

/**
 * @brief  Wertet die Startanzeige aus, spielt den Ton des naechsten Moduls und aktualisiert das Display.
 * @param  IS_ABORT_REQUESTED  Anzeige sofort beenden.
 */
void BPLC::tickStartup(const bool IS_ABORT_REQUESTED)
{
    const bool          IS_INIT = (APP_MODE__INIT == this->APP_APP.deviceMode);
    sStartupInput_t     input;
    sStartupOutput_t    output;
    memset(&input, 0, sizeof(input));

    input.now_ms            = millis();
    //INIT kann enden, bevor das Projekt seine Karten zuordnet: erst der erste Aufruf aus loop() zeigt, dass setup() fertig ist.
    //Kommt er nie, zeigt die Anzeige nach der Wartezeit trotzdem ein Ergebnis
    const bool IS_LOOP_RUNNING = this->APP_APP.loopTask.isWatched;
    const bool IS_WAIT_OVER    = (STARTUP_TIMEOUT_MS_10000 <= input.now_ms);
    input.isSetupFinished   = ((!IS_INIT) && (IS_LOOP_RUNNING || IS_WAIT_OVER));
    input.isAbortRequested  = IS_ABORT_REQUESTED;
    for(uint8_t moduleIndex = 0; moduleIndex < STARTUP_MODULE_COUNT; moduleIndex++)
    {
        const bool IS_READABLE = (input.isSetupFinished || (STARTUP_MODULE_HAL == moduleIndex));
        input.arrObserved[moduleIndex] = IS_READABLE ? this->getStartupState((eStartupModule_t)moduleIndex) : STARTUP_STATE_WAITING;
    }
    startupCheck_tick(&this->APP_SIGNAL.startup, &input, &output);

    if(output.isFinished)
    {
        if(IS_ABORT_REQUESTED)
        {
            this->stopTones();
        }
        else
        {
            //Letzter Ton ist schon verklungen
        }
        //Der Warnton im SAFE_STATE war bis hier zurueckgestellt
        this->applyModeSignals();
        this->returnToMenu();
    }
    else if(output.isResultNew)
    {
        this->printLog("STARTUP " + String(this_arrModuleNames[output.module]) + ": " + String(this_getStateText(output.module, output.state)), __FILENAME__, __LINE__);
        if(STARTUP_STATE_OK == output.state)
        {
            this->playTones(&this_arrModuleTones[output.module], SINGLE_TONE_1, PLAY_ONCE_1);
        }
        else if(STARTUP_STATE_FAULT == output.state)
        {
            this->playTones(this_arrFaultTone, SINGLE_TONE_1, PLAY_ONCE_1);
        }
        else
        {
            //Nicht vorhanden oder nicht aktiv, kein Ton
        }
        this->showStartupScreen();
    }
    else
    {
        //Kein neues Ergebnis
    }
}

/**
 * @brief  Liefert den aktuellen Zustand eines Moduls fuer die Startanzeige.
 * @param  MODULE  Modul.
 * @return Zustand, STARTUP_STATE_WAITING solange das Modul noch nicht bereit ist.
 */
eStartupState_t BPLC::getStartupState(const eStartupModule_t MODULE)
{
    eStartupState_t state = STARTUP_STATE_WAITING;

    switch(MODULE)
    {
        case STARTUP_MODULE_HAL:
        {
            const bool IS_MCU_RUNNING = ((nullptr != this->ecmForSlowSpeed)
                                      && this->ecmForSlowSpeed->hasExtensionCard(this->APP_APP.settings.device.mcuCard, EC_ADDR_1));
            state = IS_MCU_RUNNING ? STARTUP_STATE_OK : STARTUP_STATE_FAULT;
        }
        break;

        case STARTUP_MODULE_CARDS:
        {
            const uint8_t SLOW_COUNT = (nullptr != this->ecmForSlowSpeed) ? this->ecmForSlowSpeed->getExtensionCardCount() : 0;
            const uint8_t FAST_COUNT = (nullptr != this->ecmForHighSpeed) ? this->ecmForHighSpeed->getExtensionCardCount() : 0;
            if(this->isCardErrorSet())
            {
                state = STARTUP_STATE_FAULT;
            }
            else
            {
                state = (0 < (SLOW_COUNT + FAST_COUNT)) ? STARTUP_STATE_OK : STARTUP_STATE_OFF;
            }
        }
        break;

        case STARTUP_MODULE_COM:
            if(nullptr == this->APP_COM.p_comNode)
            {
                state = STARTUP_STATE_OFF;
            }
            else
            {
                state = this->networkConnected() ? STARTUP_STATE_OK : STARTUP_STATE_WAITING;
            }
        break;

        case STARTUP_MODULE_APP:
        {
            const bool IS_MODE_RUNNING = ((APP_MODE__RUN == this->APP_APP.deviceMode) || (APP_MODE__SIMULATION == this->APP_APP.deviceMode));
            if(APP_MODE__SAFE_STATE == this->APP_APP.deviceMode)
            {
                state = STARTUP_STATE_FAULT;
            }
            else if(IS_MODE_RUNNING)
            {
                //Erst wenn loop() die Freigabe abfragt, laeuft die Projektlogik wirklich
                state = this->APP_APP.loopTask.isWatched ? STARTUP_STATE_OK : STARTUP_STATE_WAITING;
            }
            else
            {
                state = STARTUP_STATE_OFF;
            }
        }
        break;

        case STARTUP_MODULE_COUNT:
        default:
            //Kein Modul
        break;
    }
    return state;
}

/**
 * @brief  Prueft, ob ein Fehler einer Erweiterungskarte gesetzt ist.
 * @return TRUE auch fuer Karten, deren Initialisierung fehlschlug und die deshalb in keiner Liste stehen.
 */
bool BPLC::isCardErrorSet()
{
    const uint8_t   ERROR_COUNT = this->systemErrorManager.getErrorCount();
    uint8_t         errorIndex  = 0;
    bool            isSet       = false;

    while((ERROR_COUNT > errorIndex) && (!isSet))
    {
        const e_BPLC_ERROR_t ERROR_CODE = this->systemErrorManager.getError(errorIndex)->errorCode;
        //Die Kartenfehler stehen in e_BPLC_ERROR_t hinter den Fehlern von BPLC, MCU11 und Knoten
        isSet = ((BPLC_NODE_ERROR__SLAVE_DATA_TO_BIG < ERROR_CODE) || (ECM_ERROR__EC_NOT_DEFINED == ERROR_CODE));
        errorIndex++;
    }
    return isSet;
}

/**
 * @brief  Zeigt die Ergebnisse der Module im Display.
 */
void BPLC::showStartupScreen()
{
    const bool      HAS_NAME = ('\0' != this->APP_APP.arrDeviceName[0]);
    sOledScreen_t   screen;
    memset(&screen, 0, sizeof(screen));

    screen.isDisplayOn = true;
    screen.selectedRow = OLED_ROW_NONE;
    snprintf(screen.arrTitle, sizeof(screen.arrTitle), "%s", HAS_NAME ? this->APP_APP.arrDeviceName : DEFAULT_DISPLAY_NAME);
    snprintf(screen.arrInfo, sizeof(screen.arrInfo), "Start");
    for(uint8_t moduleIndex = 0; moduleIndex < STARTUP_MODULE_COUNT; moduleIndex++)
    {
        const eStartupState_t STATE = this->APP_SIGNAL.startup.arrStates[moduleIndex];
        snprintf(screen.arrRows[moduleIndex].arrLeft, sizeof(screen.arrRows[0].arrLeft), "%s", this_arrModuleNames[moduleIndex]);
        snprintf(screen.arrRows[moduleIndex].arrRight, sizeof(screen.arrRows[0].arrRight), "%s", this_getStateText(moduleIndex, STATE));
    }
    this->showSignalScreen(&screen);
}

/**
 * @brief  Uebergibt ein Bild an das Display, falls vorhanden.
 * @param  CP_SCREEN  Bildinhalt.
 */
void BPLC::showSignalScreen(const sOledScreen_t* const CP_SCREEN)
{
    if(this->APP_APP.settings.device.extensionCards.oledAvailable)
    {
        oledDisplay_show(CP_SCREEN);
    }
    else
    {
        //Ohne Display bleiben LED und Ton
    }
}

/**
 * @brief  Gibt das Display an das Menue zurueck, die vorherige Seite erscheint sofort.
 */
void BPLC::returnToMenu()
{
    //Der Druck, der die Anzeige beendet hat, darf im Menue nichts ausloesen
    this->APP_HMI.menu.button.wasDown       = true;
    this->APP_HMI.menu.button.isConsumed    = true;
    this->APP_HMI.to_refresh.now();
}

/**
 * @brief  Zeigt die Betriebsart an LD1, im SAFE_STATE zusaetzlich mit dem Warnton.
 */
void BPLC::applyModeSignals()
{
    switch(this->APP_APP.deviceMode)
    {
        case APP_MODE__STOP:
            this->APP_HAL.LD1_DEVICE_STATE.blinkContinious(1, 500, 500);
        break;

        case APP_MODE__RUN:
            this->APP_HAL.LD1_DEVICE_STATE.fade(500, 500);
        break;

        case APP_MODE__DIAGNOSE:
            this->APP_HAL.LD1_DEVICE_STATE.blinkContinious(2, 150, 1000);
        break;

        case APP_MODE__SIMULATION:
            this->APP_HAL.LD1_DEVICE_STATE.fade(1500, 1500);
        break;

        case APP_MODE__INIT:
            //Noch keine Betriebsart
        break;

        case APP_MODE__SAFE_STATE:
        default:
            this->APP_HAL.LD1_DEVICE_STATE.blinkContinious(1, 100, 100);
            this->applyWarnTone();
        break;
    }
}

/**
 * @brief  Startet im SAFE_STATE den wiederkehrenden Warnton, sobald keine Tonfolge und keine Anzeige mehr laeuft.
 */
void BPLC::applyWarnTone()
{
    const bool IS_SAFE_STATE    = (APP_MODE__SAFE_STATE == this->APP_APP.deviceMode);
    const bool IS_BUZZER_FREE   = ((!this->isSignalScreenActive()) && (!this->APP_SIGNAL.tonePlayer.isActive));
    if(IS_SAFE_STATE && IS_BUZZER_FREE)
    {
        this->APP_HAL.BUZZER.blinkContinious(WARN_BEEP_COUNT_3, WARN_BEEP_MS_100, WARN_PAUSE_MS_30000);
    }
    else
    {
        //Kein Warnton noetig, oder er folgt nach Tonfolge und Anzeige
    }
}

/**
 * @brief  Startet eine Tonfolge, nur bei aktivem Buzzer.
 * @param  CP_TONES      Toene, muessen statisch sein.
 * @param  TONE_COUNT    Anzahl Toene.
 * @param  REPEAT_COUNT  Anzahl Durchlaeufe.
 */
void BPLC::playTones(const sHmiTone_t* const CP_TONES, const uint8_t TONE_COUNT, const uint8_t REPEAT_COUNT)
{
    if(this->APP_APP.settings.device.application.f_useBuzzer)
    {
        hmiTone_start(&this->APP_SIGNAL.tonePlayer, CP_TONES, TONE_COUNT, REPEAT_COUNT, millis());
        //Auch derselbe Ton wie zuvor wird neu ausgegeben
        this->APP_SIGNAL.shownFrequency_hz = HMI_TONE_PAUSE_HZ_0;
    }
    else
    {
        //Buzzer in den Einstellungen abgeschaltet
    }
}

/**
 * @brief  Bestaetigt eine uebernommene Eingabe mit einem Zweiklang, nur bei aktivem Buzzer.
 */
void BPLC::playConfirmTones()
{
    this->playTones(this_arrConfirmTones, (uint8_t)(sizeof(this_arrConfirmTones) / sizeof(this_arrConfirmTones[0])), PLAY_ONCE_1);
}

/**
 * @brief  Bricht eine laufende Tonfolge ab.
 */
void BPLC::stopTones()
{
    this->APP_SIGNAL.tonePlayer.isActive = false;
    this->tickTones();
}

/**
 * @brief  Meldet neue und verlorene Busverbindungen mit einer Tonfolge.
 */
void BPLC::tickLinkTones()
{
    const bool IS_CHECK_DUE = (LINK_CHECK_MS_100 <= (uint32_t)(millis() - this->APP_SIGNAL.linkCheck_ms));
    if(IS_CHECK_DUE)
    {
        this->APP_SIGNAL.linkCheck_ms = millis();
        this->updateLinks();
    }
    else
    {
        //Naechste Abfrage noch nicht faellig
    }

    const bool IS_SILENT = ((!this->APP_APP.settings.device.application.f_useBuzzer) || this->APP_SIGNAL.startup.isActive);
    if(IS_SILENT)
    {
        //Beim Start meldet der COM-Ton die Verbindung. Ohne Buzzer nichts aufheben, sonst ertoent es beim Einschalten
        hmiLink_discardEvents(&this_link);
    }
    else if(!this->APP_SIGNAL.tonePlayer.isActive)
    {
        const eHmiLinkEvent_t EVENT = hmiLink_takeEvent(&this_link);
        if(HMI_LINK_EVENT_LOST == EVENT)
        {
            this->playTones(this_arrLostTones, (uint8_t)(sizeof(this_arrLostTones) / sizeof(this_arrLostTones[0])), PLAY_ONCE_1);
        }
        else if(HMI_LINK_EVENT_CONNECTED == EVENT)
        {
            this->playTones(this_arrConnectedTones, (uint8_t)(sizeof(this_arrConnectedTones) / sizeof(this_arrConnectedTones[0])), PLAY_ONCE_1);
        }
        else
        {
            //Keine Aenderung am Bus
        }
    }
    else
    {
        //Laufende Tonfolge ausspielen lassen, das Ereignis bleibt gemerkt
    }
}

/**
 * @brief  Liest die Busverbindungen: am Master alle Slaves, am Slave die Verbindung zum Master.
 */
void BPLC::updateLinks()
{
    nodeInterface* const P_NODE = this->APP_COM.p_comNode;

    if(nullptr == P_NODE)
    {
        //Netzwerk nicht benutzt
    }
    else if(P_NODE->isMaster())
    {
        for(uint16_t slaveAddress = FIRST_POSSIBLE_SLAVE_ADRESS; slaveAddress <= LAST_POSSIBLE_SLAVE_ADRESS; slaveAddress++)
        {
            hmiLink_update(&this_link, (uint8_t)slaveAddress, this_getLinkState(P_NODE->getSlaveState((uint8_t)slaveAddress)));
        }
    }
    else
    {
        hmiLink_update(&this_link, MASTER_NODE_ADDRESS, this_getLinkState(P_NODE->getNodeState()));
    }
}

/**
 * @brief  Gibt den laufenden Ton an den Buzzer, geschrieben wird nur bei einem Wechsel.
 */
void BPLC::tickTones()
{
    hmiTone_tick(&this->APP_SIGNAL.tonePlayer, millis());
    const uint16_t FREQUENCY_HZ = hmiTone_getFrequency(&this->APP_SIGNAL.tonePlayer);

    if(FREQUENCY_HZ != this->APP_SIGNAL.shownFrequency_hz)
    {
        const bool IS_SILENT = (HMI_TONE_PAUSE_HZ_0 == FREQUENCY_HZ);
        //Still: Frequenz 0 stellt zugleich die Standardfrequenz fuer die uebrigen Pieptoene wieder ein
        this->APP_HAL.BUZZER.setFrequency(FREQUENCY_HZ);
        this->APP_HAL.BUZZER.forceValue(IS_SILENT ? 0 : TONE_VOLUME_VALUE_150);
        this->APP_SIGNAL.shownFrequency_hz = FREQUENCY_HZ;
        //Die Tonfolge hat den Warnton beendet
        this->applyWarnTone();
    }
    else
    {
        //Ton unveraendert
    }
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Liefert den Anzeigetext eines Ergebnisses.
 * @param  MODULE  Modul.
 * @param  STATE   Ergebnis.
 * @return Text, hoechstens 13 Zeichen.
 */
static const char* this_getStateText(const uint8_t MODULE, const eStartupState_t STATE)
{
    const char* p_text = "...";

    switch(STATE)
    {
        case STARTUP_STATE_OK:      p_text = "OK";                          break;
        case STARTUP_STATE_OFF:     p_text = this_arrOffTexts[MODULE];      break;
        case STARTUP_STATE_FAULT:   p_text = this_arrFaultTexts[MODULE];    break;
        case STARTUP_STATE_WAITING:
        default:
            //Noch kein Ergebnis
        break;
    }
    return p_text;
}

/**
 * @brief  Uebersetzt den Zustand eines Knotens in den Zustand der Verbindung.
 * @param  NODE_STATE  Zustand des Knotens.
 * @return Zustand der Verbindung.
 */
static eHmiLinkState_t this_getLinkState(const e_COM_NODE_STATE_t NODE_STATE)
{
    eHmiLinkState_t state = HMI_LINK_STATE_DOWN;

    switch(NODE_STATE)
    {
        case COM_NODE_STATE__AVAILABLE:
        case COM_NODE_STATE__AVAILABLE_DEBUG_MODE:
            state = HMI_LINK_STATE_UP;
        break;

        case COM_NODE_STATE__RESYNC_PORTS:
            //Der Knoten wird weiter abgefragt und gleicht nur seine Ports ab
            state = HMI_LINK_STATE_UNCHANGED;
        break;

        case COM_NODE_STATE__NOT_AVAILABLE:
        case COM_NODE_STATE__NO_SLAVE_AVAILABLE:
        case COM_NODE_STATE__TRYING_TO_ATTACH_TO_MASTER:
        default:
            //Nicht verbunden
        break;
    }
    return state;
}
