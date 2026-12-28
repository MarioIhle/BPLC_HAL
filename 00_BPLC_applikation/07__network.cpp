#include"BPLC.h"

void comTask(void* taskParameter)
{
    nodeInterface* p_networkNode = (nodeInterface*) taskParameter;

    esp_task_wdt_add(NULL);    
    const uint8_t MONITOR_SLOT = taskMonitor_registerCurrentTask("comTask");

    while(true)
    {
        if(p_networkNode != nullptr)
        {
            esp_task_wdt_reset();  
            taskMonitor_markCycle(MONITOR_SLOT);
            p_networkNode->tick();
            //Eine Tick-Periode abgeben: bplcTask und loop() kommen sonst nur per Zeitscheibe dran
            vTaskDelay(1);
        }
        else
        {
            BPLC_logPrint log;         
            log.printResetReason("p_networkNode is nullptr", __FILENAME__, __LINE__);
            abort();      
        }
    }    
}
void BPLC::setupNetwork()
{    
    const bool ADDRESS_VALIDE = (this->APP_APP.settings.device.communication.deviceAddress != 0);
    
    if(ADDRESS_VALIDE)
    {
        const bool COM_NODE_ALREADY_DEFINED = (this->APP_COM.p_comNode != nullptr);

        if(COM_NODE_ALREADY_DEFINED)
        {
            this->printResetReason("COM_NODE_ALREADY_DEFINED", __FILENAME__, __LINE__);          
        }
        else
        {
            //Master Node erzeugen
            if(this->APP_APP.settings.device.communication.deviceAddress == MASTER_NODE_ADDRESS)
            {  
                this->printLog("Network setup as masterNode", __FILENAME__, __LINE__);
                this->APP_COM.p_comNode = new MasterNode;
                this->APP_COM.p_comNode->begin(1, &Serial2, 4);
            }
            //Slave Node erzeugen
            else
            {
                this->printLog("Network setup as slaveNode with address: " + String(this->APP_APP.settings.device.communication.deviceAddress), __FILENAME__, __LINE__);
                this->APP_COM.p_comNode = new SlaveNode;
                this->APP_COM.p_comNode->begin(this->APP_APP.settings.device.communication.deviceAddress, &Serial2, 4);
            }
            //Task erstellen 
            xTaskCreatePinnedToCore(comTask, "comTask", 4096, this->APP_COM.p_comNode, 1, NULL, 1); //Core 1, da Core 0 schon mit HardwareInterrupt belastet
            this->printLog("CREATE NEW COM TASK", __FILENAME__, __LINE__);           
        }
    }
}
void BPLC::mapPortToNetwork(portInterface_APP* P_PORT)
{    
    //Network setup
    if(this->APP_COM.p_comNode == nullptr)
    {                       
        this->systemErrorManager.setError(BPLC_ERROR__NETWORK_ADDRESS_NOT_DEFINED, __FILENAME__, __LINE__);
    }
    else 
    {
        this->APP_COM.p_comNode->mapPortToNetwork(P_PORT);
    }
    this->APP_APP.setup.to_setupDelay.reset();
}
/**
 * @brief Prueft, ob die eigene Netzwerknode mit dem Bus verbunden ist.
 * @return TRUE, wenn die Node verfuegbar ist (auch im Debugmodus), sonst FALSE.
 */
bool BPLC::networkConnected()
{
    bool isConnected = false;
    const bool COM_NODE_DEFINED = (nullptr != this->APP_COM.p_comNode);

    if(COM_NODE_DEFINED)
    {
        const e_COM_NODE_STATE_t NODE_STATE = this->APP_COM.p_comNode->getNodeState();
        isConnected = ((COM_NODE_STATE__AVAILABLE == NODE_STATE)
                    || (COM_NODE_STATE__AVAILABLE_DEBUG_MODE == NODE_STATE));
    }
    else
    {
        //Keine Netzwerknode angelegt, isConnected bleibt FALSE
    }
    return isConnected;
}
void BPLC::tickNetwork()
{
    if(this->APP_COM.p_comNode != nullptr)
    {                                       
        switch(this->APP_COM.p_comNode->getNodeState())
        {
            case COM_NODE_STATE__AVAILABLE:
                this->APP_HAL.LD2_COMMUNICATION_STATE.fade(500, 500);
            break;

            default:
            case COM_NODE_STATE__NO_SLAVE_AVAILABLE:   
            case COM_NODE_STATE__NOT_AVAILABLE:
                this->APP_HAL.LD2_COMMUNICATION_STATE.blinkContinious(1, 100, 100);
            break;

            case COM_NODE_STATE__TRYING_TO_ATTACH_TO_MASTER:
            case COM_NODE_STATE__RESYNC_PORTS:
                this->APP_HAL.LD2_COMMUNICATION_STATE.blinkContinious(1, 50, 50);
            break;               

            case COM_NODE_STATE__AVAILABLE_DEBUG_MODE:
                this->APP_HAL.LD2_COMMUNICATION_STATE.blinkContinious(1, 100, 1000);
                break;
        }     
        
        if(this->APP_COM.p_comNode->resetAllNodesRequested())
        {
            this->triggerSoftReset();
        }
    }
}

/**
 * @brief  Meldet Rolle und Zustand dieses Knotens, am Master zusaetzlich alle bekannten Slaves.
 *         "#NET <MASTER|SLAVE|OFF> <Adr> <Zustand>", "#NODE <Adr> <Zustand> <OhneAntwort>", "#NODE END".
 */
void BPLC::printNetworkNodes()
{
    static const char* const arrNodeStateNames[] =
    {
        "NOT_AVAILABLE", "ATTACHING", "RESYNC", "AVAILABLE", "DEBUG", "NO_SLAVE"
    };
    const uint8_t STATE_NAME_COUNT = (uint8_t)(sizeof(arrNodeStateNames) / sizeof(arrNodeStateNames[0]));
    nodeInterface* const P_NODE    = this->APP_COM.p_comNode;
    const uint8_t        ADDRESS   = this->APP_APP.settings.device.communication.deviceAddress;

    if(nullptr == P_NODE)
    {
        Serial.print("#NET OFF " + String(ADDRESS) + " NOT_AVAILABLE\r\n");
    }
    else
    {
        const uint8_t NODE_STATE   = (uint8_t)P_NODE->getNodeState();
        const char*   p_stateName  = (STATE_NAME_COUNT > NODE_STATE) ? arrNodeStateNames[NODE_STATE] : "?";
        const bool    IS_MASTER    = P_NODE->isMaster();
        Serial.print("#NET " + String(IS_MASTER ? "MASTER " : "SLAVE ") + String(ADDRESS) + " " + String(p_stateName) + "\r\n");

        if(IS_MASTER)
        {
            for(uint16_t slaveAddress = FIRST_POSSIBLE_SLAVE_ADRESS; slaveAddress <= LAST_POSSIBLE_SLAVE_ADRESS; slaveAddress++)
            {
                const uint8_t SLAVE_ADDRESS = (uint8_t)slaveAddress;
                const uint8_t SLAVE_STATE   = (uint8_t)P_NODE->getSlaveState(SLAVE_ADDRESS);
                const uint8_t MISSED_POLLS  = P_NODE->getSlaveMissedPolls(SLAVE_ADDRESS);
                //Nie gesehene Adressen weglassen, sonst 252 Zeilen je Abfrage
                const bool IS_KNOWN = ((COM_NODE_STATE__NOT_AVAILABLE != SLAVE_STATE) || (0 != MISSED_POLLS));
                if(IS_KNOWN)
                {
                    const char* p_slaveStateName = (STATE_NAME_COUNT > SLAVE_STATE) ? arrNodeStateNames[SLAVE_STATE] : "?";
                    Serial.print("#NODE " + String(SLAVE_ADDRESS) + " " + String(p_slaveStateName) + " " + String(MISSED_POLLS) + "\r\n");
                }
                else
                {
                    //Adresse nie angebunden
                }
            }
        }
        else
        {
            //Slaves kennen die anderen Knoten nicht
        }
    }
    Serial.print("#NODE END\r\n");
}
