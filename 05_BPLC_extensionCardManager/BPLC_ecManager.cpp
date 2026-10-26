#include "BPLC_ecManager.h"

#define ECM_TICK_LOCK_TIMEOUT_MS_100 100    ///< Maximale Wartezeit des ECM Tasks auf die Listensperre, deutlich unter dem Task Watchdog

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

//ECM task
typedef struct
{
    uint8_t                     taskDelay   = 0;
    bool                        wakeOnInt   = false;    ///< Task wird per INT geweckt (Echtzeit ECM)
    BPLC_extensionCardManager*  p_ecm       = nullptr;
}s_ECM_TASK_PARAMETER_t;

void ecmTask(void* taskParameter)
{
    disableCore0WDT();
    esp_task_wdt_init(1, true);                
    esp_task_wdt_add(NULL);   

    s_ECM_TASK_PARAMETER_t*     p_taskParameter = (s_ECM_TASK_PARAMETER_t *) taskParameter;
    if(p_taskParameter == nullptr)
    {
        abort();
    }
    BPLC_extensionCardManager*  p_ecm       = p_taskParameter->p_ecm;
    const uint8_t               TASK_DELAY  = p_taskParameter->taskDelay;
    const bool                  WAKE_ON_INT = p_taskParameter->wakeOnInt;
    delete p_taskParameter;


    while(true)
    {
        esp_task_wdt_reset();

        if(p_ecm != nullptr)
        {
            p_ecm->tick();
            if(WAKE_ON_INT)
            {
                //Wartet auf ein INT Ereignis, spaetestens TASK_DELAY ms fuer Ausgaenge und zyklische Karten
                p_ecm->waitForWork(TASK_DELAY);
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
    this->to_readInputsCooldown.setInterval(100);    //Bei meheren DIN Karten nur die Int Karte dauerhaft lesen, die langsame alle 100ms
    this->to_readInputs.setInterval(10);             //Wenn Interrupt errignis, dann 50ms Input Karten lesen
    this->lastIntEventCount = intLine_getEventCount();
    this->listMutex         = xSemaphoreCreateMutex();
    if(nullptr == this->listMutex)
    {
        this->printResetReason("ECM MUTEX NOT CREATED", __FILENAME__, __LINE__);
        abort();
    }
    else
    {
        //Mutex bereit
    }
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
    vSemaphoreDelete(this->listMutex);
}
void BPLC_extensionCardManager::begin(const uint8_t TASK_DELAY_TIME, const char* TASK_NAME, const bool WAKE_ON_INT)
{
    s_ECM_TASK_PARAMETER_t* p_taskParameter = new s_ECM_TASK_PARAMETER_t;
    p_taskParameter->p_ecm     = this;
    p_taskParameter->taskDelay = TASK_DELAY_TIME;
    p_taskParameter->wakeOnInt = WAKE_ON_INT;
    this->ECM_NAME          = String(TASK_NAME);

    TaskHandle_t taskHandle = nullptr;
    if(xTaskCreatePinnedToCore(ecmTask, TASK_NAME, 4096, p_taskParameter, 1, &taskHandle, 0) != pdPASS)
    {
        delete p_taskParameter;
        this->printLog("FAILED TO CREATE ECM TASK", __FILENAME__, __LINE__);
        return;
    }
    if(WAKE_ON_INT)
    {
        intLine_registerTask(taskHandle);
    }
    else
    {
        //Zyklischer Task, wertet INT nur ueber den Ereigniszaehler aus
    }
    this->printLog("CREATE NEW ECM TASK: " + String(TASK_NAME), __FILENAME__, __LINE__);
}
/**
 * @brief Blockiert den ECM Task, bis ein INT Ereignis eintrifft oder die Wartezeit ablaeuft.
 * Solange die INT Leitung LOW ist, liegen ungelesene Eingangsdaten an; dann wird nur kurz an
 * andere Tasks abgegeben und sofort weitergelesen.
 * @param MAX_WAIT_TIME_MS Maximale Wartezeit ohne INT Ereignis
 */
void BPLC_extensionCardManager::waitForWork(const uint32_t MAX_WAIT_TIME_MS)
{
    const bool INPUTS_PENDING = intLine_isActive();
    if(INPUTS_PENDING)
    {
        taskYIELD();
    }
    else
    {
        //Notification zaehlt mit, ein INT zwischen tick() und hier fuehrt zur sofortigen Rueckkehr
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(MAX_WAIT_TIME_MS));
    }
}
void BPLC_extensionCardManager::mapObjectToExtensionCard(IO_Interface* P_IO_OBJECT, const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_EC_CHANNEL_t CHANNEL)                                
{
    if(P_IO_OBJECT == nullptr)
    {
        this->printLog("CANNOT MAP NULL IO OBJECT", __FILENAME__, __LINE__);
        return;
    }
    //Mapping laeuft waehrend der ECM Task bereits tickt
    this->lock();
    extensionCard*  p_cardToMapChannelTo    = this->getExtensionCard(CARD, ADDR);
    const bool      CARD_NOT_KNOWN          = (p_cardToMapChannelTo == nullptr);

    //Karte noch nicht bekannt
    if(CARD_NOT_KNOWN)
    {
        this->printLog("TRY TO SETUP " + getEcName(CARD) +  "(" + String(ADDR + 1) + ")" , __FILENAME__, __LINE__);
        const bool EC_SUCCESFUL_INITIALIZED = this->addNewExtensionCardUnlocked(CARD, ADDR);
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
                switch(P_IO_OBJECT->getIoType())
                {
                    case IO_TYPE__DIGITAL_COUNTER:
                    case IO_TYPE__POSITION_ENCODER:
                    case IO_TYPE__RPM_SENS:
                        if(ADDR < DIN11_ADDRESS_COUNT)
                        {
                            this->ecCardNeedRealTimeProcessing[ADDR] = true;        //Diese EC als Echtzeitfähig makieren
                        }
                    break;
                }
            }
        }
    }
    else
    {
        String ECM_NAME = getEcName(CARD);
        this->printLog("OBJECT MAPPED TO " + ECM_NAME + " (" + String(ADDR + 1) + ") AT CHANNEL "+ String(CHANNEL) + " ->FAILED!", __FILENAME__, __LINE__);
    }
    this->unlock();
}

//EC Karten Handling
bool BPLC_extensionCardManager::addNewExtensionCard(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR)
{
    this->lock();
    const bool NEW_EC_ADDED = this->addNewExtensionCardUnlocked(CARD, ADDR);
    this->unlock();

    return NEW_EC_ADDED;
}
/**
 * @brief Erzeugt und initialisiert die HAL einer Karte und nimmt sie in die Liste auf.
 * Der Aufrufer muss den Listen Mutex halten.
 * @param CARD Kartentyp
 * @param ADDR BPLC Adresse der Karte
 * @return true, wenn die Karte neu aufgenommen wurde
 */
bool BPLC_extensionCardManager::addNewExtensionCardUnlocked(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR)
{
    bool        newEcAdded          = false;
    const bool  EC_NOT_CREATED_YET  = (this->getExtensionCard(CARD, ADDR) == nullptr);
    
    if(EC_NOT_CREATED_YET)
    {
        halInterface* p_newHalInterface;
        
        switch (CARD)
        {
            case EC__MCU11revA:
                p_newHalInterface = new HAL_MCU11_revA();
                break;

            case EC__MCU11revB:
            case EC__MCU11revC://Gleiches pinning, nur änderungen im Layout
                p_newHalInterface = new HAL_MCU11_revB();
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
    }
    else
    {
        this->printLog("EC ALREADY ADDED TO ECM", __FILENAME__, __LINE__);        
    }    
    return newEcAdded;
}
void BPLC_extensionCardManager::tick()
{
    //Begrenzt warten, damit eine laufende Karteninitialisierung den Task Watchdog nicht ausloest
    bool cardsAvailable = false;
    const bool IS_LOCKED = this->lock(pdMS_TO_TICKS(ECM_TICK_LOCK_TIMEOUT_MS_100));
    if(IS_LOCKED)
    {
        cardsAvailable = (nullptr != this->p_firstExtensionCard);
    }
    else
    {
        //Liste wird gerade geaendert, nicht lesen
    }

    if(cardsAvailable)
    {
        extensionCard*  p_extensionCardToTick       = this->p_firstExtensionCard;

        //Jede ECM merkt sich ihren eigenen Ereignisstand, damit keine Instanz der anderen ein Ereignis wegnimmt.
        //Der Pegel deckt Ereignisse ab, deren Flanke auf der verbundenen INT Leitung verdeckt wurde.
        const uint32_t  INT_EVENT_COUNT             = intLine_getEventCount();
        const bool      NEW_INT_EVENT               = (this->lastIntEventCount != INT_EVENT_COUNT);
        const bool      NEW_INPUTSTATES_AVAILABLE   = (NEW_INT_EVENT || intLine_isActive());
        const bool      COOL_DOWN_TIME_PASSED       = (this->to_readInputsCooldown.check());

        //Minimale Wartezeit für langsame DIN Cards abglaufen und neue Inputstates verfügbar
        if(COOL_DOWN_TIME_PASSED && NEW_INPUTSTATES_AVAILABLE)
        {
            this->lastIntEventCount = INT_EVENT_COUNT;
            this->to_readInputsCooldown.reset();
            this->to_readInputs.reset();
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
                        if(TICK_DIN_CARD)
                        {
                            p_halInterface->tick(false);                    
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
    if(IS_LOCKED)
    {
        this->unlock();
    }
    else
    {
        //Liste wird gerade geaendert, im naechsten Zyklus erneut versuchen
    }
}
/**
 * @brief Prueft, ob eine Karte in dieser ECM angelegt ist.
 * @param CARD Kartentyp
 * @param ADDR BPLC Adresse der Karte
 * @return true, wenn die Karte in der Liste dieser ECM steht
 */
bool BPLC_extensionCardManager::hasExtensionCard(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR)
{
    this->lock();
    const bool HAS_CARD = (nullptr != this->getExtensionCard(CARD, ADDR));
    this->unlock();

    return HAS_CARD;
}
/**
 * @brief Nimmt eine Karte aus der Liste, ohne sie zu loeschen; HAL und gemappte Kanaele bleiben erhalten.
 * Dient dem Umhaengen einer Karte in eine andere ECM.
 * @param CARD Kartentyp
 * @param ADDR BPLC Adresse der Karte
 * @param cp_needRealTimeProcessing Liefert den Echtzeit Status der Karte
 * @return Karte oder nullptr, wenn sie in dieser ECM nicht vorhanden ist
 */
extensionCard* BPLC_extensionCardManager::detachExtensionCard(const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, volatile bool* const cp_needRealTimeProcessing)
{
    this->lock();
    extensionCard*  p_card          = this->getExtensionCard(CARD, ADDR);
    const bool      IS_CARD_FOUND   = (nullptr != p_card);
    const bool      IS_ADDR_VALID   = (DIN11_ADDRESS_COUNT > ADDR);
    bool            needRealTime    = false;
    bool            isRemoved       = false;

    if(IS_CARD_FOUND)
    {
        isRemoved = this->removeExtensionCardFromList(p_card);
    }
    else
    {
        //Karte nicht in dieser ECM
    }

    if(isRemoved)
    {
        if(IS_ADDR_VALID)
        {
            needRealTime = this->ecCardNeedRealTimeProcessing[ADDR];
            this->ecCardNeedRealTimeProcessing[ADDR] = false;
        }
        else
        {
            //Adresse ohne Echtzeit Status
        }
        this->printLog(getEcName(CARD) + "(" + String(ADDR + 1) + ") DETACHED FROM " + (this->ECM_NAME), __FILENAME__, __LINE__);
    }
    else
    {
        p_card = nullptr;
    }
    this->unlock();

    if(nullptr != cp_needRealTimeProcessing)
    {
        *cp_needRealTimeProcessing = needRealTime;
    }
    else
    {
        //Aufrufer benoetigt den Status nicht
    }

    return p_card;
}
/**
 * @brief Haengt eine zuvor geloeste Karte in diese ECM ein.
 * @param P_CARD Karte aus detachExtensionCard
 * @param NEED_REAL_TIME_PROCESSING Echtzeit Status der Karte
 */
void BPLC_extensionCardManager::attachExtensionCard(extensionCard* const P_CARD, const bool NEED_REAL_TIME_PROCESSING)
{
    if(nullptr != P_CARD)
    {
        this->lock();
        const e_EC_ADDR_t   ADDR            = P_CARD->getAddr();
        const bool          IS_ADDR_VALID   = (DIN11_ADDRESS_COUNT > ADDR);

        P_CARD->setNext(nullptr);
        this->addExtensionCardToList(P_CARD);
        if(IS_ADDR_VALID && NEED_REAL_TIME_PROCESSING)
        {
            this->ecCardNeedRealTimeProcessing[ADDR] = true;
        }
        else
        {
            //Kein Echtzeit Status zu uebernehmen
        }
        this->printLog(getEcName(P_CARD->getCardType()) + "(" + String(ADDR + 1) + ") ATTACHED TO " + (this->ECM_NAME), __FILENAME__, __LINE__);
        this->unlock();
    }
    else
    {
        this->printLog("CANNOT ATTACH NULL CARD", __FILENAME__, __LINE__);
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
    if(this->p_firstExtensionCard == nullptr)
    {
        this->p_firstExtensionCard = CARD_TO_ADD;
    }
    else
    {
        CARD_TO_ADD->setNext(this->p_firstExtensionCard);
        this->p_firstExtensionCard = CARD_TO_ADD;
    }  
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
 * @brief Entfernt eine Karte aus der Liste, ohne sie zu loeschen. Der Aufrufer muss den Listen Mutex halten.
 * @param P_CARD Zu entfernende Karte
 * @return true, wenn die Karte in der Liste gefunden und entfernt wurde
 */
bool BPLC_extensionCardManager::removeExtensionCardFromList(extensionCard* const P_CARD)
{
    bool            isRemoved       = false;
    extensionCard*  p_previousCard  = nullptr;
    extensionCard*  p_searchedCard  = this->p_firstExtensionCard;

    while((nullptr != p_searchedCard) && (P_CARD != p_searchedCard))
    {
        p_previousCard = p_searchedCard;
        p_searchedCard = p_searchedCard->getNext();
    }

    const bool IS_CARD_FOUND = (nullptr != p_searchedCard);
    if(IS_CARD_FOUND)
    {
        const bool IS_FIRST_CARD = (nullptr == p_previousCard);
        if(IS_FIRST_CARD)
        {
            this->p_firstExtensionCard = p_searchedCard->getNext();
        }
        else
        {
            p_previousCard->setNext(p_searchedCard->getNext());
        }
        p_searchedCard->setNext(nullptr);
        isRemoved = true;
    }
    else
    {
        //Karte nicht in dieser Liste
    }

    return isRemoved;
}
/**
 * @brief Sperrt Kartenliste und Mapping gegen gleichzeitigen Zugriff durch den ECM Task.
 * @param MAX_WAIT_TICKS Maximale Wartezeit auf die Sperre
 * @return true, wenn die Sperre erhalten wurde
 */
bool BPLC_extensionCardManager::lock(const TickType_t MAX_WAIT_TICKS)
{
    return (pdTRUE == xSemaphoreTake(this->listMutex, MAX_WAIT_TICKS));
}
/**
 * @brief Gibt die Sperre aus lock() wieder frei.
 */
void BPLC_extensionCardManager::unlock()
{
    xSemaphoreGive(this->listMutex);
}
void BPLC_extensionCardManager::startCurrentTuningMot11(const e_EC_ADDR_t ADDR)
{
    this->lock();
    extensionCard* p_mot = this->getExtensionCard(EC__MOT11revA, ADDR);
    if(p_mot != nullptr)
    {
        p_mot->getHalInterface()->controlCommand(EC_COMMAND__MOT11_START_CURRENT_TUNING);
    }
    else
    {
        this->printLog("EC NOT DEFINED", __FILENAME__, __LINE__);
    }
    this->unlock();
}
void BPLC_extensionCardManager::enableECDebugOutput()
{
    this->lock();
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
    this->unlock();
}