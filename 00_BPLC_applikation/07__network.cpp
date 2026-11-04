#include"BPLC.h"

void comTask(void* taskParameter)
{
    nodeInterface* p_networkNode = (nodeInterface*) taskParameter;

    esp_task_wdt_init(2, true);                
    esp_task_wdt_add(NULL);    

    while(true)
    {
        if(p_networkNode != nullptr)
        {
            esp_task_wdt_reset();  
            p_networkNode->tick();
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