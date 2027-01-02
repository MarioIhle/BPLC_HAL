#include "BPLC_ecManager.h"

//Einlesen der DIN-Karten nach Interrupt
#define DIN_READ_WINDOW_MS_30       30  //Lesen bis so lange nach dem letzten Interrupt, Entpreller braucht mehrere Durchlaeufe
#define DIN_SAFETY_READ_MS_100      100 //Lesefenster auch ohne Interrupt, korrigiert verlorene INT-Ereignisse
#define IDLE_YIELD_INTERVAL_MS_100  100 //ECM ohne Pause gibt so oft eine Tick-Periode an den Idle-Task ab

//Für Log Prints
String getEcName(e_EC_TYPE_t EC_TYPE)
{
    switch(EC_TYPE)
    {          
        case EC__MCU11revA:
            return "MCU11revA";
            break;
        case EC__MCU11revB:
            return "MCU11revB";
            break;

        case EC__MCU11revC:
            return "MCU11revC";
            break;

        case EC__AIN11revA:
            return "AIN11revA";
            break;

        case EC__DIN11revA:
            return "DIN11revA";
            break;

        case EC__DO11revA:
            return "DO11revA";
            break;

        case EC__REL11revA:
            return "REL11revA";
            break;

        case EC__MOT11revA:
            return "MOT11revA";
            break;

        case EC__TMP11revA:
            return "TMP11revA";
            break;

        case EC__PPO11revA:
            return "PPO11revA";
            break;

        case EC__NANO11revA:
            return "NANO11revA";
            break;

        case EC__FUSE11revA:
            return "FUSE11revA";
            break;

        case EC__FUSE12revA:
            return "FUSE12revA";
            break;         

            default:
            return "TEXTS NEED UPDATE";
            break;
    }
}

/**
 * @brief Ordnet einem Kartentyp die virtuelle Karte zu.
 * @param CARD Kartentyp der Anwendung
 * @return Virtuelle Karte, VIRTUAL_EC_CARD_COUNT fuer MCU11 und nicht nachgebildete Karten
 */
static eVirtualEcCard_t getVirtualEcCard(const e_EC_TYPE_t CARD)
{
    eVirtualEcCard_t virtualCard = VIRTUAL_EC_CARD_COUNT;

    switch(CARD)
    {
        case EC__AIN11revA:
            virtualCard = VIRTUAL_EC_CARD_AIN11;
            break;
        case EC__DIN11revA:
            virtualCard = VIRTUAL_EC_CARD_DIN11;
            break;
        case EC__DO11revA:
            virtualCard = VIRTUAL_EC_CARD_DO11;
            break;
        case EC__REL11revA:
            virtualCard = VIRTUAL_EC_CARD_REL11;
            break;
        case EC__MOT11revA:
            virtualCard = VIRTUAL_EC_CARD_MOT11;
            break;
        case EC__TMP11revA:
            virtualCard = VIRTUAL_EC_CARD_TMP11;
            break;
        case EC__PPO11revA:
            virtualCard = VIRTUAL_EC_CARD_PPO11;
            break;
        case EC__NANO11revA:
            virtualCard = VIRTUAL_EC_CARD_NANO11;
            break;
        default:
            //MCU11 bleibt echt, FUSE-Karten werden nicht nachgebildet
            break;
    }
    return virtualCard;
}

//ECM task
typedef struct
{
    uint8_t                     taskDelay = 0;
    BPLC_extensionCardManager*  p_ecm     = nullptr;
}s_ECM_TASK_PARAMETER_t;

void ecmTask(void* taskParameter)
{
    esp_task_wdt_add(NULL);   

    s_ECM_TASK_PARAMETER_t*     p_taskParameter = (s_ECM_TASK_PARAMETER_t *) taskParameter;
    if(p_taskParameter == nullptr)
    {
        abort();
    }
    BPLC_extensionCardManager*  p_ecm       = p_taskParameter->p_ecm;
    const uint8_t               TASK_DELAY  = p_taskParameter->taskDelay;
    const uint8_t               MONITOR_SLOT = taskMonitor_registerCurrentTask(pcTaskGetName(NULL));
    delete p_taskParameter;

    //Task ohne Pause: gibt regelmaessig eine Tick-Periode ab, damit der Idle-Watchdog von Kern 0 laufen kann
    Timeout to_idleYield(IDLE_YIELD_INTERVAL_MS_100, true);

    while(true)
    {
        esp_task_wdt_reset();
        taskMonitor_markCycle(MONITOR_SLOT);

        if(p_ecm != nullptr)
        {            
            p_ecm->tick();
            const bool IS_YIELD_DUE = ((0 == TASK_DELAY) && to_idleYield.checkAndReset());
            if(IS_YIELD_DUE)
            {
                vTaskDelay(1);
            }
            else
            {
                delay(TASK_DELAY);
            }
        }
        else
        {
            BPLC_logPrint log;
            log.printResetReason("p_ECM is nullptr", __FILENAME__, __LINE__);
            abort();
        }
        
    }
}

//Public Interface
BPLC_extensionCardManager::BPLC_extensionCardManager()
{
    this->p_firstExtensionCard = nullptr;
    for(uint8_t address = 0; address < DIN11_ADDRESS_COUNT; address++)
    {
        this->ecCardNeedRealTimeProcessing[address] = false;
    }
    this->to_readInputs.setInterval(DIN_READ_WINDOW_MS_30);
    this->to_safetyRead.setInterval(DIN_SAFETY_READ_MS_100);
    this->listMutex = xSemaphoreCreateMutex();
}
BPLC_extensionCardManager::~BPLC_extensionCardManager()
{
    this->resetAllErrors(__FILENAME__, __LINE__);
    while(this->p_firstExtensionCard != nullptr)
    {
        extensionCard* p_cardToDelete = this->p_firstExtensionCard;
        this->p_firstExtensionCard = p_cardToDelete->getNext();
        delete p_cardToDelete;
    }
}
/**
 * @brief Legt den Task des ECM an.
 * @param TASK_DELAY_TIME Pause je Durchlauf in ms, 0 = ohne Pause (DIN11)
 * @param TASK_NAME       Name des Tasks
 * @param TASK_CORE       Kern des Tasks, ECM_CORE_DIN_0 oder ECM_CORE_GENERAL_1
 */
void BPLC_extensionCardManager::begin(const uint8_t TASK_DELAY_TIME, const char* TASK_NAME, const BaseType_t TASK_CORE)
{
    s_ECM_TASK_PARAMETER_t* p_taskParameter = new s_ECM_TASK_PARAMETER_t;
    p_taskParameter->p_ecm     = this;
    p_taskParameter->taskDelay = TASK_DELAY_TIME;
    this->ECM_NAME          = String(TASK_NAME);

    if(xTaskCreatePinnedToCore(ecmTask, TASK_NAME, 4096, p_taskParameter, 1, NULL, TASK_CORE) != pdPASS)
    {
        delete p_taskParameter;
        this->printLog("FAILED TO CREATE ECM TASK", __FILENAME__, __LINE__);
        return;
    }
    this->printLog("CREATE NEW ECM TASK: " + String(TASK_NAME), __FILENAME__, __LINE__);
}
void BPLC_extensionCardManager::mapObjectToExtensionCard(IO_Interface* P_IO_OBJECT, const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_EC_CHANNEL_t CHANNEL)                                
{
    if(P_IO_OBJECT == nullptr)
    {
        this->printLog("CANNOT MAP NULL IO OBJECT", __FILENAME__, __LINE__);
        return;
    }
    extensionCard*  p_cardToMapChannelTo    = this->getExtensionCard(CARD, ADDR);  
    const bool      CARD_NOT_KNOWN          = (p_cardToMapChannelTo == nullptr);
 
    //Karte noch nicht bekannt
    if(CARD_NOT_KNOWN)
    {
        this->printLog("TRY TO SETUP " + getEcName(CARD) +  "(" + String(ADDR + 1) + ")" , __FILENAME__, __LINE__);
        const bool EC_SUCCESFUL_INITIALIZED = this->addNewExtensionCard(CARD, ADDR);   
        if(EC_SUCCESFUL_INITIALIZED)
        {
            p_cardToMapChannelTo = this->getExtensionCard(CARD, ADDR);  
        }        
    }
    const bool NEW_CARD_NOW_AVAILABLE = (p_cardToMapChannelTo != nullptr);
    
    if(NEW_CARD_NOW_AVAILABLE)
    {
        const bool OBJECT_SUCCESSFULY_MAPPED_TO_CHANNEL = (!p_cardToMapChannelTo->getHalInterface()->mapObjectToChannel(P_IO_OBJECT, CHANNEL));  
    
        if(OBJECT_SUCCESSFULY_MAPPED_TO_CHANNEL)
        {
            const bool EXTENSION_CARD_COULD_NEED_REALTIME_PROCESSING = (CARD == EC__DIN11revA);  
            //Debug Ausgabe
            switch (CARD)
            {   //Bei MCU uninterressant, da immer die gleichen Ports belegt werden
                case EC__MCU11revA:
                case EC__MCU11revB:
                case EC__MCU11revC:
                    break;
                
                default:
                    String ECM_NAME = getEcName(CARD);
                    this->printLog("OBJECT MAPPED TO " + ECM_NAME + " (" + String(ADDR + 1) + ") AT CHANNEL "+ String(CHANNEL) + " ->SUCCESSFUL!", __FILENAME__, __LINE__);          
                    break;
            }
            if(EXTENSION_CARD_COULD_NEED_REALTIME_PROCESSING)
            {
                this->markRealTimeCard(CARD, ADDR, P_IO_OBJECT->getIoType());
            }
            else
            {
                //Nur DIN11 wird bei jedem Interrupt gelesen
            }
        }
    }
    else
    {
        String ECM_NAME = getEcName(CARD);
        this->printLog("OBJECT MAPPED TO " + ECM_NAME + " (" + String(ADDR + 1) + ") AT CHANNEL "+ String(CHANNEL) + " ->FAILED!", __FILENAME__, __LINE__);          
    } 
}  

//Übergreifend für alle ECM instanzen: zaehlt die ISR der MCU11, jedes ECM vergleicht mit seinem letzten Stand
static volatile uint32_t intEventCount = 0;
//Karten, deren Initialisierung fehlgeschlagen ist, gemeinsam fuer alle ECM: sonst legt jeder weitere Kanal die Karte
//erneut an und derselbe Fehler fuellt die Fehlerliste
static bool this_arrIsInitFailed[EC__TYPE_COUNT][EC_ADDR_NOT_DEFINED] = {};
//EC Karten Handling
bool BPLC_extensionCardManager::addNewExtensionCard(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR)
{
    bool        newEcAdded          = false;   
    const bool  EC_NOT_CREATED_YET  = (this->getExtensionCard(CARD, ADDR) == nullptr);
    const bool  IS_CARD_IN_RANGE    = ((EC__TYPE_COUNT > CARD) && (EC_ADDR_NOT_DEFINED > ADDR));
    const bool  HAS_INIT_FAILED     = (IS_CARD_IN_RANGE && this_arrIsInitFailed[CARD][ADDR]);
    
    if(HAS_INIT_FAILED)
    {
        this->printLog(getEcName(CARD) + "(" + String(ADDR + 1) + ") NOT AVAILABLE, INIT FAILED BEFORE", __FILENAME__, __LINE__);
    }
    else if(EC_NOT_CREATED_YET)
    {
        halInterface* p_newHalInterface;

        //Simulation: jede Karte ausser der MCU11 virtuell, auch wenn sie vorhanden ist
        const eVirtualEcCard_t VIRTUAL_CARD = getVirtualEcCard(CARD);
        if(this->isSimulation && (VIRTUAL_EC_CARD_COUNT != VIRTUAL_CARD))
        {
            p_newHalInterface = new HAL_VIRTUAL(VIRTUAL_CARD);
        }
        else
        {
        switch (CARD)
        {
            case EC__MCU11revA:
                p_newHalInterface = new HAL_MCU11_revA(&intEventCount);  
                break;

            case EC__MCU11revB:    
            case EC__MCU11revC://Gleiches pinning, nur änderungen im Layout 
                p_newHalInterface = new HAL_MCU11_revB(&intEventCount);               
                break;   

            case EC__AIN11revA:          
                p_newHalInterface = new HAL_AIN11();    
                break; 
       
            case EC__DIN11revA:              
                p_newHalInterface = new HAL_DIN11(); 
                break;                         
  
            case EC__DO11revA:        
                p_newHalInterface = new HAL_DO11();    
                break;                 

            case EC__REL11revA:                
                p_newHalInterface = new HAL_REL11();
                break;

            case EC__MOT11revA:                
                p_newHalInterface = new HAL_MOT11();                                                        
                break;
   
            case EC__TMP11revA:                
                p_newHalInterface = new HAL_TMP11();                                                                         
                break;

            case EC__PPO11revA:                
                p_newHalInterface = new HAL_PPO11();                                                                         
                break;

            case EC__NANO11revA:
                p_newHalInterface = new HAL_NANO11();                                                                         
                break;
                
            default:
            case EC__NO_TYPE_DEFINED:
                this->printResetReason("CARD NOT KNOWN", __FILENAME__, __LINE__);
                abort();
                break;
        }
        }

        //System Error Manager an Hal moduleErrorManager übergeben
        p_newHalInterface->setSuperiorErrorHandlerForModule(this->getSuperiorErrorHandler());
        //Hal initialisieren                 
        const bool HAL_SUCCESSFUL_INITIALIZED = p_newHalInterface->init(ADDR); 

        if(HAL_SUCCESSFUL_INITIALIZED)
        {            
            //Neues extensionCard Objekt erzeugen und in Liste aufnehmen
            extensionCard* p_extensionCard = new extensionCard();

            //Interface für neu erzeugte Hal an extensionCard objekt übergeben
            p_extensionCard->setHalInterface(p_newHalInterface);
            p_extensionCard->setCardType(CARD);  
            p_extensionCard->setAddr(ADDR); 
            this->addExtensionCardToList(p_extensionCard);  
            newEcAdded = true;

            this->printLog(getEcName(CARD) + "(" + String(ADDR + 1) + ") ADDED TO " + (this->ECM_NAME), __FILENAME__, __LINE__);
        }
        else if(IS_CARD_IN_RANGE)
        {
            //Die Karte hat ihren Fehler selbst gemeldet, neuer Versuch erst nach einem Neustart
            this_arrIsInitFailed[CARD][ADDR] = true;
        }
        else
        {
            //Ungueltige Adresse, die Karte hat den Fehler gemeldet
        }
    }
    else
    {
        this->printLog("EC ALREADY ADDED TO ECM", __FILENAME__, __LINE__);        
    }    
    return newEcAdded;
}
void BPLC_extensionCardManager::tick()
{
    //Ganzer Durchlauf unter Sperre: eine Karte darf nicht waehrend des Ticks in ein anderes ECM wandern.
    //Wartet eine Listenaenderung, setzt dieser Tick aus, sonst holt sich der 0-ms-Task den Mutex sofort wieder.
    const bool IS_LIST_FREE = ((!this->isListChangeRequested) && (pdTRUE == xSemaphoreTake(this->listMutex, 0)));
    if(!IS_LIST_FREE)
    {
        //Liste wird gerade geaendert, naechster Durchlauf
    }
    else if(this->p_firstExtensionCard!= nullptr)
    {
        extensionCard*  p_extensionCardToTick       = this->p_firstExtensionCard;     

        //Kopie, da die ISR den Zaehler jederzeit erhoehen kann
        const uint32_t  INT_EVENT_COUNT             = intEventCount;
        const bool      NEW_INPUTSTATES_AVAILABLE   = (INT_EVENT_COUNT != this->lastIntEventCount);
        const bool      SAFETY_READ_DUE             = this->to_safetyRead.check();
        this->lastIntEventCount = INT_EVENT_COUNT;

        //Jeder neue Interrupt verlaengert das Lesefenster, damit der Entpreller nach dem letzten Prellen fertig wird
        if(NEW_INPUTSTATES_AVAILABLE || SAFETY_READ_DUE)
        {
            this->to_readInputs.reset();
            this->to_safetyRead.reset();
        }
        else
        {
            //Kein Anlass, laufendes Fenster bleibt bestehen
        }
        //Inputs lesen bis Timeout abgelaufen
        const bool TIME_TO_READ_INPUTS = (!this->to_readInputs.check());
               
        while(p_extensionCardToTick != nullptr)
        {
            halInterface*       p_halInterface                  = p_extensionCardToTick->getHalInterface();
            const bool          HAL_OK                          = (p_halInterface->getModuleErrorCount() == 0);   
            const e_EC_ADDR_t   EC_ADDR                         = p_extensionCardToTick->getAddr();
            const bool          CARD_NEED_REAL_TIME_PROCESSING  = (EC_ADDR < DIN11_ADDRESS_COUNT)
                                                                && this->ecCardNeedRealTimeProcessing[EC_ADDR];

            const bool          TICK_DIN_CARD                   =  (TIME_TO_READ_INPUTS 
                                                                || (CARD_NEED_REAL_TIME_PROCESSING && NEW_INPUTSTATES_AVAILABLE));
            if(HAL_OK)
            {
                switch(p_extensionCardToTick->getCardType())
                {
                    case EC__DIN11revA:
                        //Virtuelle DIN11 haben keinen Interrupt und werden immer getickt
                        if(this->isSimulation || TICK_DIN_CARD)
                        {
                            p_halInterface->tick(false);
                        }
                        else
                        {
                            //Keine neuen Eingangsdaten angezeigt
                        }
                    break;

                    default:
                        p_halInterface->tick(TICK_DIN_CARD);
                    break;
                }      
            }      
            p_extensionCardToTick = p_extensionCardToTick->getNext();      
        }    
    }
    else
    {
        //Keine Karten angelegt
    }
    if(IS_LIST_FREE)
    {
        xSemaphoreGive(this->listMutex);
    }
    else
    {
        //Mutex nicht genommen
    }
}

//Listen Handling
extensionCard* BPLC_extensionCardManager::getExtensionCard(const e_EC_TYPE_t SEARCHED_EXTENSION_CARD, const e_EC_ADDR_t ADDR)
{
    extensionCard* p_searchedCard = this->p_firstExtensionCard;

    while (p_searchedCard != nullptr)
    {
        if(p_searchedCard->getCardType() == SEARCHED_EXTENSION_CARD && p_searchedCard->getAddr() == ADDR)
        {
            return p_searchedCard;
        }
        p_searchedCard = p_searchedCard->getNext();
    }

    return nullptr;
}
void BPLC_extensionCardManager::addExtensionCardToList(extensionCard* CARD_TO_ADD)
{    
    this->lockListForChange();
    CARD_TO_ADD->setNext(this->p_firstExtensionCard);
    this->p_firstExtensionCard = CARD_TO_ADD;
    this->unlockListAfterChange();
}

/**
 * @brief  Sperrt die Kartenliste fuer eine Aenderung, wartet auf das Ende eines laufenden Ticks.
 */
void BPLC_extensionCardManager::lockListForChange()
{
    this->isListChangeRequested = true;
    xSemaphoreTake(this->listMutex, portMAX_DELAY);
}

/**
 * @brief  Gibt die Kartenliste nach einer Aenderung wieder fuer den Tick frei.
 */
void BPLC_extensionCardManager::unlockListAfterChange()
{
    xSemaphoreGive(this->listMutex);
    this->isListChangeRequested = false;
}
void BPLC_extensionCardManager::deleteExtensionCardFromList(extensionCard* CARD_TO_DELETE_FROM_LIST)
{    
    if(this->p_firstExtensionCard != nullptr)
    {
        extensionCard* p_searchedCard           = this->p_firstExtensionCard;
        extensionCard* p_cardBeforeSearchedCard = this->p_firstExtensionCard;   

        while(p_searchedCard != nullptr && p_searchedCard != CARD_TO_DELETE_FROM_LIST)
        {
            //Falls der nächste Port der gesuchte Port ist, pointer auf aktuellen speichern.         
            if(p_searchedCard->getNext() == CARD_TO_DELETE_FROM_LIST)
            {
                p_cardBeforeSearchedCard = p_searchedCard;
            }
            p_searchedCard = p_searchedCard->getNext();
        }
        if(p_searchedCard != nullptr)
        {
            //Falls erste Karte, dann nur nächste Karte auf den Anfang vorziehen
            if(CARD_TO_DELETE_FROM_LIST == this->p_firstExtensionCard)
            {   
                this->p_firstExtensionCard = p_searchedCard->getNext();
            }
            else
            {   //Lücke schließen      
                p_cardBeforeSearchedCard->setNext(p_searchedCard->getNext());        
            }   
            this->printLog(getEcName(CARD_TO_DELETE_FROM_LIST->getCardType()) + " ADDR:" + String(CARD_TO_DELETE_FROM_LIST->getAddr()) + " DELETED FROM ECM LIST", __FILENAME__, __LINE__);
            delete p_searchedCard;
        }
    }       
}
/**
 * @brief  Prueft, ob dieses ECM die Karte fuehrt.
 * @param  CARD  Kartentyp.
 * @param  ADDR  Kartenadresse.
 * @return TRUE, wenn die Karte in der Liste steht.
 */
bool BPLC_extensionCardManager::hasExtensionCard(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR)
{
    return (nullptr != this->getExtensionCard(CARD, ADDR));
}

/**
 * @brief  Haengt eine Karte aus der Liste aus, ohne sie zu loeschen. HAL und gemappte Kanaele
 *         bleiben erhalten, damit ein anderes ECM die Karte mit adoptExtensionCard() uebernimmt.
 *         Nur waehrend des Setups aufrufen.
 * @param  CARD  Kartentyp.
 * @param  ADDR  Kartenadresse.
 * @return Ausgehaengte Karte, nullptr wenn nicht vorhanden.
 */
extensionCard* BPLC_extensionCardManager::releaseExtensionCard(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR)
{
    extensionCard* const P_CARD = this->getExtensionCard(CARD, ADDR);

    if(nullptr != P_CARD)
    {
        this->lockListForChange();
        if(P_CARD == this->p_firstExtensionCard)
        {
            this->p_firstExtensionCard = P_CARD->getNext();
        }
        else
        {
            extensionCard* p_previousCard = this->p_firstExtensionCard;
            while((nullptr != p_previousCard) && (P_CARD != p_previousCard->getNext()))
            {
                p_previousCard = p_previousCard->getNext();
            }
            if(nullptr != p_previousCard)
            {
                p_previousCard->setNext(P_CARD->getNext());
            }
            else
            {
                //Kann nicht auftreten, die Karte wurde in dieser Liste gefunden
            }
        }
        P_CARD->setNext(nullptr);
        this->unlockListAfterChange();
        if((ADDR < DIN11_ADDRESS_COUNT) && (EC__DIN11revA == CARD))
        {
            this->ecCardNeedRealTimeProcessing[ADDR] = false;
        }
        else
        {
            //Keine Echtzeitmarkierung
        }
        this->printLog(getEcName(CARD) + "(" + String(ADDR + 1) + ") RELEASED FROM " + this->ECM_NAME, __FILENAME__, __LINE__);
    }
    else
    {
        //Karte nicht in diesem ECM
    }
    return P_CARD;
}

/**
 * @brief  Uebernimmt eine mit releaseExtensionCard() ausgehaengte Karte mit allen gemappten Kanaelen.
 * @param  P_CARD  Ausgehaengte Karte, nullptr wird ignoriert.
 */
void BPLC_extensionCardManager::adoptExtensionCard(extensionCard* const P_CARD)
{
    if(nullptr != P_CARD)
    {
        const e_EC_TYPE_t CARD = P_CARD->getCardType();
        const e_EC_ADDR_t ADDR = P_CARD->getAddr();
        halInterface* const P_HAL = P_CARD->getHalInterface();

        //Echtzeitmarkierung aus den bereits gemappten Kanaelen uebernehmen
        for(uint8_t channelIndex = 0; channelIndex < P_HAL->getChannelCount(); channelIndex++)
        {
            IO_Interface* const P_IO_OBJECT = P_HAL->getChannelObject(channelIndex);
            if((nullptr != P_IO_OBJECT) && (EC__DIN11revA == CARD))
            {
                this->markRealTimeCard(CARD, ADDR, P_IO_OBJECT->getIoType());
            }
            else
            {
                //Freier Kanal oder keine DIN11
            }
        }
        this->addExtensionCardToList(P_CARD);
        this->printLog(getEcName(CARD) + "(" + String(ADDR + 1) + ") MOVED TO " + this->ECM_NAME, __FILENAME__, __LINE__);
    }
    else
    {
        //Keine Karte uebergeben
    }
}

/**
 * @brief  Markiert eine DIN11 fuer das Lesen bei jedem Interrupt, wenn der Kanal schnell ist.
 * @param  CARD     Kartentyp.
 * @param  ADDR     Kartenadresse.
 * @param  IO_TYPE  IO-Typ des gemappten Kanals.
 */
void BPLC_extensionCardManager::markRealTimeCard(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_IO_TYPE_t IO_TYPE)
{
    const bool IS_FAST_TYPE = ((IO_TYPE__DIGITAL_COUNTER == IO_TYPE) || (IO_TYPE__POSITION_ENCODER == IO_TYPE) || (IO_TYPE__RPM_SENS == IO_TYPE));
    const bool IS_DIN_CARD  = ((EC__DIN11revA == CARD) && (DIN11_ADDRESS_COUNT > ADDR));

    if(IS_FAST_TYPE && IS_DIN_CARD)
    {
        this->ecCardNeedRealTimeProcessing[ADDR] = true;
    }
    else
    {
        //Normaler Kanal, Lesen im Lesefenster genuegt
    }
}

void BPLC_extensionCardManager::startCurrentTuningMot11(const e_EC_ADDR_t ADDR)
{
    extensionCard* p_mot = this->getExtensionCard(EC__MOT11revA, ADDR);
    if(p_mot != nullptr)
    {
        p_mot->getHalInterface()->controlCommand(EC_COMMAND__MOT11_START_CURRENT_TUNING);
    }
    else
    {
        this->printLog("EC NOT DEFINED", __FILENAME__, __LINE__);
    }
}
void BPLC_extensionCardManager::enableECDebugOutput()
{
    if(this->p_firstExtensionCard!= nullptr)
    {
        extensionCard*  p_extensionCardToTick = this->p_firstExtensionCard;     

        while(p_extensionCardToTick != nullptr)
        {
            halInterface* p_halInterface = p_extensionCardToTick->getHalInterface();
            p_halInterface->controlCommand(EC_COMMAND__ENABLE_DEBUG_OUTPUT);
            p_extensionCardToTick = p_extensionCardToTick->getNext();
        }
    }
}
/**
 * @brief  Zaehlt die angelegten Erweiterungskarten dieses ECM, die MCU11 zaehlt nicht mit.
 * @return Anzahl Karten.
 */
uint8_t BPLC_extensionCardManager::getExtensionCardCount()
{
    uint8_t         cardCount   = 0;
    extensionCard*  p_card      = this->p_firstExtensionCard;

    while(nullptr != p_card)
    {
        //Die MCU11-Typen stehen in e_EC_TYPE_t vor allen Erweiterungskarten
        cardCount = (uint8_t)(cardCount + ((EC__MCU11revC < p_card->getCardType()) ? 1 : 0));
        p_card    = p_card->getNext();
    }
    return cardCount;
}
/**
 * @brief  Gibt alle Karten dieses ECM maschinenlesbar aus, je Karte eine Zeile
 *         "#EC <Karte> <Adr> <ECM> <Fehleranzahl>". Die Adresse beginnt wie auf der Karte bei 1.
 */
void BPLC_extensionCardManager::printExtensionCards()
{
    extensionCard* p_card = this->p_firstExtensionCard;

    while(nullptr != p_card)
    {
        const uint8_t ERROR_COUNT = p_card->getHalInterface()->getModuleErrorCount();

        Serial.println("#EC " + getEcName(p_card->getCardType()) + " " + String(p_card->getAddr() + 1) + " "
                       + this->ECM_NAME + " " + String(ERROR_COUNT));
        p_card = p_card->getNext();
    }
}