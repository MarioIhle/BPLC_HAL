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
    
    struct
    {
        e_APP_MODE_t   deviceMode;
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
    void editDeviceMode     (const bool ENCODER_BUTTON_PRESSED, const e_MOVEMENT_t ENCODER_DIRETION);
    void hardwareErrorOut   (const bool ENCODER_BUTTON_PRESSED, const e_MOVEMENT_t ENCODER_DIRETION);
    void displaySettings    (const bool ENCODER_BUTTON_PRESSED, const e_MOVEMENT_t ENCODER_DIRETION);
    void handle_vDip        (const bool ENCODER_BUTTON_PRESSED, const e_MOVEMENT_t ENCODER_DIRETION);

    struct
    {        
        int16_t     temp_ParameterStorage;         
    }APP_HMI;    
     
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
        OLED_MCU11      oled;     
        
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