#ifndef BPLC_extensionCardManager_h
#define BPLC_extensionCardManager_h

//HAL´s
#include "HAL_MCU11.h"
#include "HAL_AIN11.h"
#include "HAL_DIN11.h"
#include "HAL_REL11.h"
#include "HAL_DO11.h"
#include "HAL_REL11.h"
#include "HAL_MOT11.h"
#include "HAL_TMP11.h"
#include "HAL_PPO11.h"
#include "HAL_NANO11.h"
#include "HAL_VIRTUAL.h"
#include "diagnoseLogic.h"
#include "taskMonitor.h"

#ifndef ARDUINO_AVR_NANO
#include <esp_task_wdt.h>
#endif
#define EC_IO_CHANNEL_MAX_8     8u      ///< Groesste Kanalzahl einer Karte (MCU11, DIN11, DO11, PPO11)
#define ECM_CORE_DIN_0          0       ///< Kern des schnellen DIN11-ECM, allein auf Kern 0 fuer gleichmaessiges Einlesen
#define ECM_CORE_GENERAL_1      1       ///< Kern des langsamen ECM, neben bplcTask/comTask/loop

typedef enum
{
    EC__NO_TYPE_DEFINED,

    EC__MCU11revA,
    EC__MCU11revB,
    EC__MCU11revC,   

    EC__AIN11revA,
    EC__DIN11revA,
    EC__DO11revA, 
    EC__REL11revA,
    EC__MOT11revA,
    EC__TMP11revA,
    EC__PPO11revA,
    EC__NANO11revA,  
    EC__FUSE11revA,  
    EC__FUSE12revA,

    EC__TYPE_COUNT,

}e_EC_TYPE_t;


class extensionCard
{    
    public:
                            extensionCard   (){this->cardType = EC__NO_TYPE_DEFINED; this->addr = EC_ADDR_NOT_DEFINED;  this->p_next = nullptr; this->p_hal = nullptr; memset(this->arrIoHash, 0, sizeof(this->arrIoHash));}
                            ~extensionCard  (){delete this->p_hal;}
    void                    setNext         (extensionCard* P_NEXT){this->p_next = P_NEXT;}
    extensionCard*          getNext         (){return this->p_next;}
    halInterface*           getHalInterface (){return this->p_hal;}
    void                    setHalInterface (halInterface* P_HAL_INTERFACE){this->p_hal = P_HAL_INTERFACE;}
    void                    setCardType     (const e_EC_TYPE_t CARD_TYPE){this->cardType = CARD_TYPE;}
    e_EC_TYPE_t             getCardType     (){return this->cardType;}
    void                    setAddr         (const e_EC_ADDR_t ADDR){this->addr = ADDR;}
    e_EC_ADDR_t             getAddr         (){return this->addr;}
    //IO-Stream: Pruefsumme der zuletzt gemeldeten Kanalzeile, um nur Aenderungen zu senden
    uint32_t*               getIoHashes     (){return this->arrIoHash;}


    private:
    extensionCard*          p_next;
    halInterface*           p_hal;
    e_EC_TYPE_t             cardType; 
    e_EC_ADDR_t             addr;
    uint32_t                arrIoHash[EC_IO_CHANNEL_MAX_8];
};


class BPLC_extensionCardManager: public BPLC_moduleErrorInterface, private BPLC_moduleErrorHandler, private BPLC_logPrint
{
    public:
                        BPLC_extensionCardManager           ();
                        ~BPLC_extensionCardManager          ();
    void                begin                               (const uint8_t TASK_DELAY_TIME, const char* TASK_NAME, const BaseType_t TASK_CORE);
    void                tick                                ();    
    void                mapObjectToExtensionCard            (IO_Interface* P_IO_OBJECT, const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_EC_CHANNEL_t CHANNEL);
    bool                addNewExtensionCard                 (const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR);
    //Karte zwischen zwei ECMs verschieben, nur waehrend des Setups (eine physische Karte gehoert genau einem ECM)
    bool                hasExtensionCard                    (const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR);
    extensionCard*      releaseExtensionCard                (const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR);
    void                adoptExtensionCard                  (extensionCard* const P_CARD);
    //Modul Error Interface   
    uint8_t             getModuleErrorCount                 ()                                                      {return this->getErrorCount();}
    e_BPLC_ERROR_t      getModuleErrorCode                  (uint8_t ERROR_NUMBER)                                  {return this->getError(ERROR_NUMBER)->errorCode;}
    void                resetAllModuleErrors                (String FILE, const uint16_t LINE)                      {this->resetAllErrors(FILE, LINE);}
    void                setSuperiorErrorHandlerForModule    (BPLC_moduleErrorHandler* P_SUPERIOR_ERROR_MANAGER)     
    {
        if(P_SUPERIOR_ERROR_MANAGER != nullptr)
        {
            this->setSuperiorErrorHandler(P_SUPERIOR_ERROR_MANAGER);
        }
    }
        //Mot11 spezial Call
    void                startCurrentTuningMot11             (const e_EC_ADDR_t ADDR);
    void                enableECDebugOutput                 ();
    void                printExtensionCards                 ();
    uint8_t             getExtensionCardCount               ();     //Ohne MCU11
    //Simulation: Karten ausser der MCU11 virtuell anlegen, nur vor dem ersten addNewExtensionCard wirksam
    void                setSimulation                       (const bool IS_SIMULATION){this->isSimulation = IS_SIMULATION;}
    //Diagnose und IO-Abfrage
    void                printIoStates                       (const bool ONLY_CHANGES);
    eDiagnoseWriteResult_t writeOutput                      (const sDiagnoseCommand_t* const CP_COMMAND);
    void                resetAllOutputs                     ();

    private:        
    //ExtensionCard List
    extensionCard*      p_firstExtensionCard;    
    void                addExtensionCardToList              (extensionCard* CARD_TO_ADD);
    extensionCard*      getExtensionCard                    (const e_EC_TYPE_t  SEARCHED_EXTENSION_CARD, const e_EC_ADDR_t ADDR);
    void                deleteExtensionCardFromList         (extensionCard* CARD_TO_DELETE_FROM_LIST);
    void                markRealTimeCard                    (const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_IO_TYPE_t IO_TYPE);
    SemaphoreHandle_t   listMutex = nullptr;                ///< Tick haelt ihn fuer den ganzen Durchlauf, Aendern der Kartenliste wartet darauf
    volatile bool       isListChangeRequested = false;      ///< Tick setzt aus, damit eine Listenaenderung den Mutex sicher bekommt
    void                lockListForChange                   ();
    void                unlockListAfterChange               ();

    //Einlesen der DIN-Karten nach Interrupt
    Timeout             to_readInputs;                  ///< Lesefenster, laeuft bis DIN_READ_WINDOW_MS_30 nach dem letzten Interrupt
    Timeout             to_safetyRead;                  ///< Abstand der Lesefenster ohne Interrupt
    uint32_t            lastIntEventCount = 0;          ///< Zuletzt von diesem ECM gesehener Stand des INT-Zaehlers
    bool                ecCardNeedRealTimeProcessing[DIN11_ADDRESS_COUNT];
    String              ECM_NAME;   //Kann mehrere Instanzen geben, für Debugging sehr hilfreich
    bool                isSimulation = false;
};
#endif