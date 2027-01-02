#include "BPLC.h"

#define TASK_WDT_TIMEOUT_S_2        2       ///< Gemeinsamer Task-Watchdog aller BPLC-Tasks und der loop()

void bplcTask(void* taskParameter)
{  
   esp_task_wdt_add(NULL);      
   const uint8_t MONITOR_SLOT = taskMonitor_registerCurrentTask("bplcTask");

   BPLC* P_APP = (BPLC*)taskParameter;             

  while(1)
  {
      esp_task_wdt_reset();
      taskMonitor_markCycle(MONITOR_SLOT);

      if(P_APP != nullptr) 
      {
         P_APP->tick();              
      }
      else
      {
         BPLC_logPrint log;         
         log.printResetReason("p_BPLC is nullptr", __FILENAME__, __LINE__);
         abort();
      }
      delay(5);
   }
}    

BPLC::BPLC()
{   
   memset(&this->APP_APP, 0, sizeof(this->APP_APP));
   this->APP_APP.deviceMode = APP_MODE__INIT;
}
void BPLC::begin()
{   
   //Einmal fuer alle Tasks: jeder Task meldet sich nur noch an
   esp_task_wdt_init(TASK_WDT_TIMEOUT_S_2, true);
   Serial.begin(115200);
   this->printLog("SETUP BPLC SYSTEM", __FILENAME__, __LINE__);
   this->setDeviceMode(APP_MODE__INIT);

   //Device Parameter aus Flash laden  
   this->setupParameterFlash();
   //this->parameterFlash.clear(); //Flash Parameter löschen 
   const bool PARAMETER_NOK = (!this->loadDeviceSettings());   

   if(PARAMETER_NOK)
   {
      //Auf Kommando warten, anschließend reset durchführen
      this->parameterFlash.clear();      
      memset(this->APP_APP.settings.flashData, 0, sizeof(this->APP_APP.settings.flashData));
      this->printLog("CLEAR FLASH!", __FILENAME__, __LINE__);      
   }   

   const bool NEW_BPLC_HAL_VERSION = strncmp(this->APP_APP.settings.device.application.bplcHalVersion, BPLC_HAL_VERSION, sizeof(this->APP_APP.settings.device.application.bplcHalVersion)) != 0;
   
   if(NEW_BPLC_HAL_VERSION)
   {
      memset(this->APP_APP.settings.device.application.bplcHalVersion, 0, sizeof(this->APP_APP.settings.device.application.bplcHalVersion));
      strncpy(this->APP_APP.settings.device.application.bplcHalVersion, BPLC_HAL_VERSION, sizeof(this->APP_APP.settings.device.application.bplcHalVersion) - 1);
      this->printLog("NEW BPLC_HAL VERSION DETECTED!", __FILENAME__, __LINE__);
      this->saveDeviceSettings();
   }

   this->loadDeviceName();

   //Kartenquelle vor setupHardware lesen, dort werden die Karten echt oder virtuell angelegt
   this->setupOperatingMode();

   //Module initialisieren   
   this->setupSignals();
   this->setupApplication();      
   this->setupHMI();   
   this->setupHardware();      
   this->setupNetwork();  
   this->setupErrorDetection();
   this->setupControlPanel();

   //Fehlerprüfung bevor System startet
   this->APP_APP.setup.f_bplcSetupDone = true;

   if(this->systemErrorManager.noErrorSet())
   {
      this->printLog("BPLC SYSTEM INIT SUCCESSFUL", __FILENAME__, __LINE__);
      //this->setDeviceModeInternal(APP_MODE__RUN);
   }
   else
   {
      this->printLog("BPLC SYSTEM INIT FAILED", __FILENAME__, __LINE__);
      this->setDeviceModeInternal(APP_MODE__SAFE_STATE);
   }      
}
void BPLC::resetDeviceParameter()
{
   this->setupParameterFlash();
   this->parameterFlash.clear();
   this->printResetReason("RESET FLASH PARAMETER", __FILENAME__, __LINE__);
   ESP.restart();
}
void BPLC::setupApplication()
{   
   BPLC* P_APP = this;
   xTaskCreatePinnedToCore(bplcTask, "bplcTask", 4096, P_APP, 1, nullptr, 1);
   Wire.begin();   
   this->APP_APP.softReset.to_resetDelay.setInterval(1500, false);
   this->APP_APP.setup.to_setupDelay.setInterval(500, true);
}
/**
 * @brief  Aus loop() aufzurufen: Freigabe der Projektlogik. Ueberwacht zugleich die loop() mit dem Task-Watchdog.
 *         Kein Idle-Watchdog auf Kern 1: der Master wartet in BertaNetPorts aktiv auf Antworten, der Idle-Task
 *         kaeme dort nicht sicher alle 2 s dran. Jeder Task auf Kern 1 wird stattdessen einzeln ueberwacht.
 * @return TRUE in RUN und SIMULATION.
 */
bool BPLC::runUserApp()
{     
   //Erst beim ersten Aufruf: setup() darf laenger als der Watchdog dauern
   if(!this->APP_APP.loopTask.isWatched)
   {
      this->APP_APP.loopTask.isWatched   = true;
      this->APP_APP.loopTask.monitorSlot = taskMonitor_registerCurrentTask("loop");
      enableLoopWDT();
   }
   else
   {
      //Schon eingerichtet
   }
   taskMonitor_markCycle(this->APP_APP.loopTask.monitorSlot);
   return ((APP_MODE__RUN == this->APP_APP.deviceMode) || (APP_MODE__SIMULATION == this->APP_APP.deviceMode));
}
void BPLC::tick()
{             
   //BPLC MAIN STATEMACHINE
   switch(this->APP_APP.deviceMode)
   {
      case APP_MODE__RUN:           
      case APP_MODE__SAFE_STATE: 
      case APP_MODE__STOP:         
      case APP_MODE__DIAGNOSE:
      case APP_MODE__SIMULATION:
         this->tickErrorDetection();   
         this->tickHardware(); 
         this->tickNetwork();
         this->tickControlPanel();        
         this->tickOperatingMode();
         if(!this->isSignalScreenActive())
         {
            this->tickHMI();
         }
         else
         {
            //Startanzeige oder Identifizieren belegt Display und Encoder
         }
         break;

      case APP_MODE__INIT:
      //Solange Netzwerk oder Hardware gemappt wird App nicht starten
         if(this->APP_APP.setup.to_setupDelay.check())
         {
            //Gespeicherte Startbetriebsart: RUN, SIMULATION oder Hardware-Diagnose
            this->setDeviceModeInternal(this->APP_APP.operatingMode.bootMode);
         }
      break;
      
      default:
         this->setDeviceModeInternal(APP_MODE__SAFE_STATE);
         break;
   }    

   //Auch in INIT: die Startanzeige begleitet das Setup, sobald begin() fertig ist
   if(this->APP_APP.setup.f_bplcSetupDone)
   {
      this->tickSignals();
   }
   else
   {
      //Hardware noch nicht angelegt
   }

   const bool SOFT_RESET_TRIGGERD = this->APP_APP.softReset.to_resetDelay.check();
   if(SOFT_RESET_TRIGGERD)
   {     
      abort();
   }
}
//Softreset
void BPLC::triggerSoftReset()
{
   if(TIMEOUT_STATE__NOT_STATED == this->APP_APP.softReset.to_resetDelay.getState())
   {
      this->printLog("SOFT RESET TRIGGERD", __FILENAME__, __LINE__);
      this->APP_HAL.LD1_DEVICE_STATE.blinkOnce(20, 50);
      this->beep(20, 50);
      this->APP_APP.softReset.to_resetDelay.reset();
   }
}

//DeviceMode
void BPLC::setDeviceMode(const e_APP_MODE_t MODE)
{
   if(this->getDeviceMode() != APP_MODE__SAFE_STATE)
   {
      this->setDeviceModeInternal(MODE);
   }
   else
   {
      BPLC_logPrint log;
      log.printLog("APPLICATION CAN NOT EDIT DEVICE MODE, DEVICE IS IN SAFEMODE", __FILENAME__, __LINE__);
   }
}
e_APP_MODE_t BPLC::getDeviceMode()
{
   return this->APP_APP.deviceMode;
}
void BPLC::setDeviceModeInternal(const e_APP_MODE_t MODE)
{
   if(this->APP_APP.deviceMode != MODE)
   {
      const bool IS_DIAGNOSE_CHANGE = ((APP_MODE__DIAGNOSE == this->APP_APP.deviceMode) || (APP_MODE__DIAGNOSE == MODE));
      this->APP_APP.deviceMode = MODE;

      if(IS_DIAGNOSE_CHANGE)
      {
         //Weder von der App noch vom Host gesetzte Ausgaenge mitnehmen
         this->resetAllOutputs();
      }
      else
      {
         //Ausgaenge bleiben in der Hand der App
      }

      //Beim Start ersetzt die Startmelodie die Pieptoene der Betriebsart
      const bool IS_BEEP_ALLOWED = (!this->APP_SIGNAL.startup.isActive);
      this->applyModeSignals();

      switch(MODE)
      {
         case APP_MODE__STOP:
            this->printLog("DEVICEMODE: STOP", __FILENAME__, __LINE__);
            this->APP_HAL.OEN.reset(); 
            this->beep(1, 500);
            break;

         default:
         case APP_MODE__SAFE_STATE:
            this->printLog("DEVICEMODE: SAFE STATE", __FILENAME__, __LINE__);
            this->APP_HAL.LD3_ERROR_OUT.blinkContinious((uint8_t)this->systemErrorManager.getError()->errorCode , 500, 1500);    
            this->APP_HAL.OEN.reset();  
            break;

         case APP_MODE__RUN:
            this->printLog("DEVICEMODE: RUN ", __FILENAME__, __LINE__);
            this->APP_HAL.OEN.set();           
            if(IS_BEEP_ALLOWED)
            {
               this->beep(1, 50);
            }
            else
            {
               //Startmelodie
            }
            break;

         case APP_MODE__DIAGNOSE:
            //OEN bleibt an, sonst wirken die vom Host geschriebenen Ausgaenge nicht
            this->printLog("DEVICEMODE: HARDWARE DIAGNOSE", __FILENAME__, __LINE__);
            this->APP_HAL.OEN.set();
            if(IS_BEEP_ALLOWED)
            {
               this->beep(2, 50);
            }
            else
            {
               //Startmelodie
            }
            break;

         case APP_MODE__SIMULATION:
            //OEN an wie in RUN, die virtuellen Karten schalten nichts
            this->printLog("DEVICEMODE: SIMULATION", __FILENAME__, __LINE__);
            this->APP_HAL.OEN.set();
            if(IS_BEEP_ALLOWED)
            {
               this->beep(1, 50);
            }
            else
            {
               //Startmelodie
            }
            break;
      }      
      this->printDeviceMode();
   }   
}
//Dip handling
void BPLC::setVDip(const e_V_DIP_t DIP_NUM, const int16_t VALUE)
{
   this->APP_APP.virtualDipSwitch[DIP_NUM] = VALUE;
}
int16_t BPLC::getVDip(const e_V_DIP_t DIP_NUM)
{
   return this->APP_APP.virtualDipSwitch[DIP_NUM];
}