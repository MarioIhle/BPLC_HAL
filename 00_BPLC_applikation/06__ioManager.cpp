#include "BPLC.h"

static bool this_isFastIoType(const e_IO_TYPE_t IO_TYPE);

void BPLC::setupHardware()
{  
   this->ecmForSlowSpeed = new BPLC_extensionCardManager();
   this->ecmForSlowSpeed->setSuperiorErrorHandlerForModule(&this->systemErrorManager);
   this->ecmForSlowSpeed->setSimulation(this->APP_APP.operatingMode.isSimulation);
   //Kern 1: auf Kern 0 verdraengte das langsame ECM das DIN11-ECM, Lesepausen bis 1,1 ms verschluckten Pulse
   this->ecmForSlowSpeed->begin(5, "ECM_GENERAL_TASK", ECM_CORE_GENERAL_1);   
   if(this->APP_APP.settings.device.extensionCards.debugOutputEnabled)
   {    
      this->ecmForSlowSpeed->enableECDebugOutput();
   } 
                
   const e_EC_TYPE_t MCU_TYPE = this->APP_APP.settings.device.mcuCard;  

   if(MCU_TYPE != EC__NO_TYPE_DEFINED)
   {      
      //HAL initialisieren
      const bool INIT_SUCCSESFUL = this->ecmForSlowSpeed->addNewExtensionCard(MCU_TYPE, EC_ADDR_1);
      if(INIT_SUCCSESFUL)
      {
         //Kleiner hack um buzzer aus zu schalten
         if(this->APP_APP.settings.device.application.f_useBuzzer)
         {
            this->APP_HAL.BUZZER.setOnValue(150);
         }
         else
         {
            this->APP_HAL.BUZZER.setOnValue(0);
         }         
         this->APP_HAL.OEN.setOnValue(1);
         //MCU IO´s mappen
         this->ecmForSlowSpeed->mapObjectToExtensionCard(&this->APP_HAL.BUZZER,                      MCU_TYPE, EC_ADDR_1, (e_EC_CHANNEL_t)MCU_CHANNEL__BUZZER);  
         this->ecmForSlowSpeed->mapObjectToExtensionCard(&this->APP_HAL.ENCODER,                     MCU_TYPE, EC_ADDR_1, (e_EC_CHANNEL_t)MCU_CHANNEL__ENCODER); 
         this->ecmForSlowSpeed->mapObjectToExtensionCard(&this->APP_HAL.OEN,                         MCU_TYPE, EC_ADDR_1, (e_EC_CHANNEL_t)MCU_CHANNEL__OEN); 
         this->ecmForSlowSpeed->mapObjectToExtensionCard(&this->APP_HAL.LD1_DEVICE_STATE,            MCU_TYPE, EC_ADDR_1, (e_EC_CHANNEL_t)MCU_CHANNEL__LD1); 
         this->ecmForSlowSpeed->mapObjectToExtensionCard(&this->APP_HAL.LD2_COMMUNICATION_STATE,     MCU_TYPE, EC_ADDR_1, (e_EC_CHANNEL_t)MCU_CHANNEL__LD2); 
         this->ecmForSlowSpeed->mapObjectToExtensionCard(&this->APP_HAL.LD3_ERROR_OUT,               MCU_TYPE, EC_ADDR_1, (e_EC_CHANNEL_t)MCU_CHANNEL__LD3);  
         //OnboardDisplay initialisieren
         this->APP_HAL.oled.begin();     
         this->APP_APP.settings.device.extensionCards.oledAvailable = (this->APP_HAL.oled.getError() == BPLC_ERROR__NO_ERROR);
      }
   }
   else
   {
      this->systemErrorManager.setError(BPLC_ERROR__NO_MCU_DEFINED, __FILENAME__, __LINE__);
   }
}
/**
 * @brief  Mappt ein IO-Objekt auf einen Kartenkanal. Eine physische Karte gehoert genau einem ECM:
 *         sobald ein Kanal schnell gelesen werden muss (Zaehler, Drehzahl, Positionsencoder), liegt die
 *         ganze Karte im schnellen ECM. Ist sie schon im langsamen ECM angelegt, wird sie mit allen
 *         gemappten Kanaelen verschoben.
 * @param  P_IO_OBJECT  IO-Objekt der Anwendung.
 * @param  CARD         Kartentyp.
 * @param  ADDR         Kartenadresse.
 * @param  CHANNEL      Kanal ab EC_CHANNEL_1.
 */
void BPLC::mapIoObjectToExtensionCardChannel(IO_Interface* P_IO_OBJECT, const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_EC_CHANNEL_t CHANNEL)
{
   const bool IS_OBJECT_VALID = (nullptr != P_IO_OBJECT);
   const bool IS_FAST_IO      = (IS_OBJECT_VALID && this_isFastIoType(P_IO_OBJECT->getIoType()));
   const bool IS_IN_FAST_ECM  = ((nullptr != this->ecmForHighSpeed) && this->ecmForHighSpeed->hasExtensionCard(CARD, ADDR));

   if(!IS_OBJECT_VALID)
   {
      this->printLog("CANNOT MAP NULL IO OBJECT", __FILENAME__, __LINE__);
   }
   else if(nullptr == this->ecmForSlowSpeed)
   {
      this->systemErrorManager.setError(ECM_ERROR__EC_NOT_DEFINED, __FILENAME__, __LINE__);
   }
   else if(IS_FAST_IO || IS_IN_FAST_ECM)
   {
      this->setupHighSpeedEcm();
      const bool IS_IN_SLOW_ECM = this->ecmForSlowSpeed->hasExtensionCard(CARD, ADDR);
      if(IS_IN_SLOW_ECM)
      {
         //Karte wurde zuerst mit normalen Kanaelen angelegt, jetzt mit allen Kanaelen ins schnelle ECM
         this->ecmForHighSpeed->adoptExtensionCard(this->ecmForSlowSpeed->releaseExtensionCard(CARD, ADDR));
      }
      else
      {
         //Karte schon im schnellen ECM oder noch nicht angelegt
      }
      const bool IS_CARD_AVAILABLE = (this->ecmForHighSpeed->hasExtensionCard(CARD, ADDR) || this->ecmForHighSpeed->addNewExtensionCard(CARD, ADDR));
      if(IS_CARD_AVAILABLE)
      {
         this->ecmForHighSpeed->mapObjectToExtensionCard(P_IO_OBJECT, CARD, ADDR, CHANNEL);
      }
      else if(EC__NANO11revA == CARD)
      {
         //Schnelle Eingaenge liegen auf DIN11 oder NANO11, Fehlercode der verwendeten Karte setzen
         this->systemErrorManager.setError(NANO11_ERROR__I2C_CONNECTION_FAILED, __FILENAME__, __LINE__);
      }
      else
      {
         this->systemErrorManager.setError(DIN11_ERROR__I2C_CONNECTION_FAILED, __FILENAME__, __LINE__);
      }
   }
   else
   {
      this->ecmForSlowSpeed->mapObjectToExtensionCard(P_IO_OBJECT, CARD, ADDR, CHANNEL);
   }

   this->APP_APP.setup.to_setupDelay.reset();
}

/**
 * @brief  Legt das schnelle ECM beim ersten schnellen Kanal an.
 */
void BPLC::setupHighSpeedEcm()
{
   if(nullptr == this->ecmForHighSpeed)
   {
      this->ecmForHighSpeed = new BPLC_extensionCardManager();
      this->ecmForHighSpeed->setSuperiorErrorHandlerForModule(&this->systemErrorManager);
      this->ecmForHighSpeed->setSimulation(this->APP_APP.operatingMode.isSimulation);
      this->ecmForHighSpeed->begin(0, "ECM_DIN11_TASK", ECM_CORE_DIN_0);
      if(this->APP_APP.settings.device.extensionCards.debugOutputEnabled)
      {
         this->ecmForHighSpeed->enableECDebugOutput();
      }
      else
      {
         //Debugausgabe aus
      }
   }
   else
   {
      //Schnelles ECM besteht schon
   }
}

/**
 * @brief  Prueft, ob ein IO-Typ bei jedem Interrupt gelesen werden muss.
 * @param  IO_TYPE  IO-Typ des Objekts.
 * @return TRUE fuer Zaehler, Drehzahl und Positionsencoder.
 */
static bool this_isFastIoType(const e_IO_TYPE_t IO_TYPE)
{
   return ((IO_TYPE__DIGITAL_COUNTER == IO_TYPE) || (IO_TYPE__POSITION_ENCODER == IO_TYPE) || (IO_TYPE__RPM_SENS == IO_TYPE));
}
void BPLC::tickHardware()
{  
   //I2C taktfrequenz auf 400kHz erhöhen
   if(Wire.getClock() != I2C_CLOCK_SPEED_400_KHZ)
   {
      Wire.setClock(I2C_CLOCK_SPEED_400_KHZ);
   }
}
void BPLC::beep(const uint8_t BEEPS, const int BEEP_INTERVAL)
{
   if(this->APP_APP.settings.device.application.f_useBuzzer)
   {
      this->APP_HAL.BUZZER.blinkOnce(BEEPS, BEEP_INTERVAL); 
   }   
}