#ifndef BPLC_h
#define BPLC_h
//------------------------------------------------------------
/**
 * @file BPLC.h
 * @author MIE 
 */
//-------------------------------------------------------------
#if __has_include("build_metadata.h")
#include "build_metadata.h"
#endif

#ifndef BPLC_HAL_VERSION
#define BPLC_HAL_VERSION "unknown"
#endif
#ifndef BERTANETPORTS_VERSION
#define BERTANETPORTS_VERSION "unknown"
#endif
#ifndef BPLC_HAL_COMMIT
#define BPLC_HAL_COMMIT "unknown"
#endif
#ifndef STANDARTLIBS_COMMIT
#define STANDARTLIBS_COMMIT "unknown"
#endif
#ifndef BERTANETPORTS_COMMIT
#define BERTANETPORTS_COMMIT "unknown"
#endif
//-------------------------------------------------------------
//INCLUDES
//-------------------------------------------------------------
#include "Arduino.h"
#include "SpecialFunctions.h"
#ifndef ARDUINO_AVR_NANO
#include <Preferences.h>
#include <esp_task_wdt.h>
//BPLC
#include "BPLC_errorHandler.h"
#include "BPLC_controlInterface.h"

//Hardware
#include "BPLC_ecManager.h"
#include "OLED_DISPLAY.h" 
#include "hmiMenu.h"
#include "hmiValues.h"
#include "hmiTone.h"
#include "deviceName.h"
#include "startupCheck.h"
//Network

#include "BertaNetNode.h"
#include "BertaPorts.h"
#include "BertaNetwork.h"
#endif
//-------------------------------------------------------------
//HARDWARE SPEZIFISCHE TYPES
//-------------------------------------------------------------
typedef enum
{
    vDIP_1,
    vDIP_2,
    vDIP_3,
    vDIP_4,
    vDIP_5,
    vDIP_6,
    vDIP_7,
    vDIP_8,

    vDIP_COUNT,
}e_V_DIP_t;

typedef enum
{    
    APP_MODE__INIT,
    APP_MODE__STOP,        
    APP_MODE__RUN,
    APP_MODE__SAFE_STATE,
    APP_MODE__DIAGNOSE,     //Hardware-Diagnose: App steht, echte Karten, Host schreibt Ausgaenge, Eingaenge live
    APP_MODE__SIMULATION,   //App laeuft auf virtuellen Karten, Host setzt Eingaenge

    APP_MODE__COUNT
}e_APP_MODE_t;


//-------------------------------------------------------------
//BPLC KLASSE
//-------------------------------------------------------------
#define HARDWARE_ERROR_BUFFER_SIZE 10
#define RUNTIME_ERRORS_MAX 3
#define RUNNTIME 1000

#define I2C_CLOCK_SPEED_400_KHZ 400000

class BPLC: BPLC_logPrint, CRC16Calculator
{
    public:
    //Setup des BPLC Systems
            BPLC                    ();
    void    begin                   ();      
    void    resetDeviceParameter    ();
    //Network PORT
    void    mapPortToNetwork        (portInterface_APP* P_PORT);
    //IO PORT
    void    mapIoObjectToExtensionCardChannel(IO_Interface* P_IO_OBJECT, const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_EC_CHANNEL_t CHANNEL);
    //Rountine aufruf
    void    tick                    ();    
    //Buzzer aus Applikation heraus nutzen
    void    beep                    (const uint8_t BEEPS, const int BEEP_INTERVAL);    
    //Dip Controll
    void    setVDip                 (const e_V_DIP_t DIP_NUM, const int16_t VALUE);
    int16_t getVDip                 (const e_V_DIP_t DIP_NUM);

    hmiEncoder*     getEncoder      (){return &this->APP_HAL.ENCODER;}
    /**
     * @brief  Zeigt einen Projektwert auf der Seite "Werte" des Onboard-Displays. Zyklisch aufrufen:
     *         nach 10 s ohne Auffrischung erscheint "---". Blockiert nicht.
     * @param  SLOT      Platz 0..7, bestimmt die Reihenfolge.
     * @param  CP_NAME   Name, hoechstens 12 Zeichen.
     * @param  VALUE     Wert, NAN wird als "---" angezeigt.
     * @param  DECIMALS  Nachkommastellen, hoechstens 3.
     * @param  CP_UNIT   Einheit, leer ohne Einheit. Wert und Einheit zusammen hoechstens 12 Zeichen.
     */
    void    setHmiValue             (const uint8_t SLOT, const char* const CP_NAME, const float VALUE, const uint8_t DECIMALS, const char* const CP_UNIT);
    /**
     * @brief  Zeigt einen Text auf der Seite "Werte", sonst wie setHmiValue().
     * @param  SLOT     Platz 0..7, bestimmt die Reihenfolge.
     * @param  CP_NAME  Name, hoechstens 12 Zeichen.
     * @param  CP_TEXT  Text, hoechstens 12 Zeichen.
     */
    void    setHmiText              (const uint8_t SLOT, const char* const CP_NAME, const char* const CP_TEXT);
    //Device Mode
    e_APP_MODE_t    getDeviceMode   (); 
    void            setDeviceMode   (const e_APP_MODE_t MODE);
    bool            runUserApp      ();
    void            observeNetwork  (){this->APP_APP.settings.device.communication.observeNetworkConnection = true;}
    //Simulation: Karten sind virtuell (in SIMULATION gebootet)
    bool            isSimulation    (){return this->APP_APP.operatingMode.isSimulation;}
    bool            networkConnected();
    
    private:
    //ControlPanel
    BPLC_controlInterface   hostPc;
    void                    tickControlPanel    ();
    void                    setupControlPanel   ();

    //APP_APP 
    void setupApplication();
    void triggerSoftReset();

    void            setDeviceModeInternal(const e_APP_MODE_t MODE);
    //Betriebsart: Diagnose, Simulation, Host-Textzeilen (08__operatingMode.cpp)
    void            setupOperatingMode  ();
    void            tickOperatingMode   ();
    void            requestBootMode     (const e_APP_MODE_t MODE);
    e_APP_MODE_t    loadBootMode        ();
    void            handleHostLine      (const String LINE);
    void            resetAllOutputs     ();
    void            printDeviceMode     ();
    void            printIoStates       ();
    void            setIoStream         (const bool IS_ENABLED);
    void            printErrorList      ();
    void            printNetworkNodes   ();
    void            printTaskLoad       ();
    //DeviceSettings
    Preferences     parameterFlash;
    void            setupParameterFlash ();
    void            saveDeviceSettings  ();
    bool            loadDeviceSettings  ();
    void            loadDefaultParameter();     
    void            loadDeviceName      ();
    void            handleNameLine      (const String LINE);
    
    struct
    {
        e_APP_MODE_t   deviceMode;
        char           arrDeviceName[DEVICE_NAME_LENGTH_14];   ///< Eigener Flash-Key, leer = kein Name
        int16_t        virtualDipSwitch[vDIP_COUNT]; 

        struct
        {
            e_APP_MODE_t bootMode;      ///< RUN, SIMULATION oder DIAGNOSE, aus dem Flash, gilt nach INIT
            bool    isSimulation;       ///< Karten virtuell (bootMode SIMULATION)
            bool    isHostLostHandled;  ///< Diagnose ohne Host: Ausgaenge schon auf 0 gesetzt
            bool    isIoStreamEnabled;  ///< Geaenderte Kanaele laufend an den Host melden
            Timeout to_ioStream;        ///< Abstand der Stream-Meldungen
        }operatingMode;

        struct 
        {
            Timeout to_resetDelay;
        }softReset;

        struct
        {
            bool    isWatched;          ///< loop() ist beim Task-Watchdog angemeldet
            uint8_t monitorSlot;        ///< Platz in der Laufzeitmessung
        }loopTask;
        
        struct
        {
            bool f_setupParameterFlash;
            bool f_bplcSetupDone;
            Timeout to_setupDelay;
        }setup;       
        
        union 
        {        
            struct 
            {            
                e_EC_TYPE_t  mcuCard;

                struct 
                {
                    char bplcHalVersion[32];

                    bool f_beepOnEncoderInput;
                    bool f_useBuzzer;
                    bool f_encoderInverted;   
                }application;   

                struct 
                {
                    uint8_t deviceAddress;  
                    bool    observeNetworkConnection;
                }communication;               

                struct 
                {          
                    bool oledAvailable;    
                    bool debugOutputEnabled; 
                }extensionCards;

            }device;               

            uint8_t flashData[sizeof(device)];
        }settings; 

    }APP_APP;       
    
    //APP_HMI
    void setupHMI           ();
    void tickHMI            ();
    void fillHmiPages       (sHmiMenuInput_t* const cp_input);
    void handleHmiEvent     (const sHmiMenuOutput_t* const CP_OUTPUT);
    int32_t getHmiEditValue (const eHmiPage_t PAGE, const uint8_t ROW);
    void applyHmiEditValue  (const eHmiPage_t PAGE, const uint8_t ROW);
    void showHmiPage        (const sHmiMenuInput_t* const CP_INPUT);
    void fillStatusPage     (sOledScreen_t* const cp_screen);
    void fillValuesPage     (sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY);
    void fillNetworkPage    (sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY);
    void fillErrorsPage     (sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY);
    void fillSystemPage     (sOledScreen_t* const cp_screen);
    void fillEditPage       (sOledScreen_t* const cp_screen, const eHmiPage_t PAGE, const int16_t FIRST_ENTRY, const uint8_t ENTRY_COUNT);
    bool isSlaveKnown       (const uint8_t ADDRESS);
    uint8_t getKnownSlaveCount();

    struct
    {
        sHmiMenu_t  menu;
        int32_t     editValue;          ///< Wert in Bearbeitung, gilt erst nach dem Bestaetigen
        uint8_t     lastErrorCount;     ///< Ein Anstieg weckt das Display
        Timeout     to_refresh;
    }APP_HMI;    
     
    //APP_SIGNAL: Startanzeige, Identifizieren, Tonfolgen (09__signals.cpp)
    void            setupSignals        ();
    void            tickSignals         ();
    bool            isSignalScreenActive();
    void            startIdentify       ();
    void            finishIdentify      ();
    void            tickStartup         (const bool IS_ABORT_REQUESTED);
    eStartupState_t getStartupState     (const eStartupModule_t MODULE);
    bool            isCardErrorSet      ();
    void            showStartupScreen   ();
    void            showSignalScreen    (const sOledScreen_t* const CP_SCREEN);
    void            returnToMenu        ();
    void            applyModeSignals    ();
    void            applyWarnTone       ();
    void            playTones           (const sHmiTone_t* const CP_TONES, const uint8_t TONE_COUNT, const uint8_t REPEAT_COUNT);
    void            playConfirmTones    ();
    void            stopTones           ();
    void            tickLinkTones       ();
    void            updateLinks         ();
    void            tickTones           ();

    struct
    {
        sStartupCheck_t     startup;
        bool                isIdentifyActive;
        uint32_t            identifyStart_ms;
        bool                wasButtonDown;      ///< Flanke des Tasters, der die Anzeige beendet
        sHmiTonePlayer_t    tonePlayer;
        uint32_t            linkCheck_ms;       ///< Letzte Abfrage der Busverbindungen
        uint16_t            shownFrequency_hz;  ///< Zuletzt an den Buzzer gegebene Frequenz
    }APP_SIGNAL;

    BPLC_moduleErrorHandler systemErrorManager;
    void setupErrorDetection ();
    void tickErrorDetection  ();
  
   
    struct  
    {   
        struct 
        {
            Timeout         to_runnntime;
            uint8_t         runtimeExeeded;
        }runntimeControl;   
        Timeout             to_communicationError;        
    }APP_ERROR;


    //APP_HAL
    BPLC_extensionCardManager*  ecmForSlowSpeed = nullptr;
    BPLC_extensionCardManager*  ecmForHighSpeed = nullptr; 
    void                        setupHardware   ();
    void                        setupHighSpeedEcm();
    void                        tickHardware    ();
     
    struct 
    {
        //Hal objecte zu allen möglichen Erweiterungskarten     
        hmiEncoder      ENCODER; 
        output          BUZZER;
        output          LD1_DEVICE_STATE;
        output          LD2_COMMUNICATION_STATE;
        output          LD3_ERROR_OUT;   
        output          OEN;   
    }APP_HAL;


    //BPLC_COM Netzwerk(BertaNetPorts)
    void setupNetwork   ();
    void tickNetwork    ();

    struct 
    {        
        nodeInterface*  p_comNode;        
    }APP_COM;  
};

static BPLC bplcBoard;

#endif