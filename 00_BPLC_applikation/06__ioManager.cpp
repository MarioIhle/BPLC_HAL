#include "BPLC.h"

void BPLC::setupHardware()
{  
   this->ecmForSlowSpeed = new BPLC_extensionCardManager();
   this->ecmForSlowSpeed->setSuperiorErrorHandlerForModule(&this->systemErrorManager);
   this->ecmForSlowSpeed->begin(5, "ECM_GENERAL_TASK");   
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
void BPLC::mapIoObjectToExtensionCardChannel(IO_Interface* P_IO_OBJECT, const e_EC_TYPE_t CARD, const e_EC_ADDR_t ADDR, const e_EC_CHANNEL_t CHANNEL)
{
   switch(P_IO_OBJECT->getIoType())
   {
      case IO_TYPE__DIGITAL_COUNTER:
      case IO_TYPE__POSITION_ENCODER:
      case IO_TYPE__RPM_SENS:
      {
         if(this->ecmForHighSpeed == nullptr)
         {
            this->ecmForHighSpeed = new BPLC_extensionCardManager();
            this->ecmForHighSpeed->setSuperiorErrorHandlerForModule(&this->systemErrorManager);
            //Echtzeit ECM wird per INT geweckt und wartet ohne Ereignis hoechstens ECM_REALTIME_IDLE_TIMEOUT_MS_10
            this->ecmForHighSpeed->begin(ECM_REALTIME_IDLE_TIMEOUT_MS_10, "ECM_DIN11_TASK", true);
            if(this->APP_APP.settings.device.extensionCards.debugOutputEnabled)
            {
               this->ecmForHighSpeed->enableECDebugOutput();
            }
         }
         else
         {
            //Echtzeit ECM existiert bereits, weiteres Echtzeit Objekt dort mappen
         }
         //Karte wurde bereits fuer normale Eingaenge angelegt: mit allen Kanaelen in die Echtzeit ECM umhaengen,
         //damit jede Karte nur von einer ECM gelesen wird
         bool isCardInSlowEcm = false;
         const bool SLOW_ECM_EXISTS = (nullptr != this->ecmForSlowSpeed);
         if(SLOW_ECM_EXISTS)
         {
            isCardInSlowEcm = this->ecmForSlowSpeed->hasExtensionCard(CARD, ADDR);
         }
         else
         {
            //Ohne langsame ECM kann die Karte dort nicht liegen
         }

         if(isCardInSlowEcm)
         {
            volatile bool        needRealTimeProcessing = false;
            extensionCard* const P_CARD                 = this->ecmForSlowSpeed->detachExtensionCard(CARD, ADDR, &needRealTimeProcessing);
            this->ecmForHighSpeed->attachExtensionCard(P_CARD, needRealTimeProcessing);
         }
         else
         {
            //Karte noch nicht angelegt, mapObjectToExtensionCard legt sie in der Echtzeit ECM an
         }
         this->ecmForHighSpeed->mapObjectToExtensionCard(P_IO_OBJECT, CARD, ADDR, CHANNEL);
      }
         break;

      default:
      {
         //Karte liegt bereits in der Echtzeit ECM: dort mappen, sonst wuerde sie ein zweites Mal angelegt
         bool isCardInRealTimeEcm = false;
         const bool REAL_TIME_ECM_EXISTS = (nullptr != this->ecmForHighSpeed);
         if(REAL_TIME_ECM_EXISTS)
         {
            isCardInRealTimeEcm = this->ecmForHighSpeed->hasExtensionCard(CARD, ADDR);
         }
         else
         {
            //Ohne Echtzeit ECM kann die Karte dort nicht liegen
         }

         if(isCardInRealTimeEcm)
         {
            this->ecmForHighSpeed->mapObjectToExtensionCard(P_IO_OBJECT, CARD, ADDR, CHANNEL);
         }
         else if(this->ecmForSlowSpeed != nullptr)
         {
            this->ecmForSlowSpeed->mapObjectToExtensionCard(P_IO_OBJECT, CARD, ADDR, CHANNEL);
         }
         else
         {
            this->systemErrorManager.setError(ECM_ERROR__EC_NOT_DEFINED, __FILENAME__, __LINE__);
         }
      }
         break;
   }

   this->APP_APP.setup.to_setupDelay.reset();
}
void BPLC::tickHardware()
{
   //I2C taktfrequenz auf 400kHz erhöhen
   if(Wire.getClock() != I2C_CLOCK_SPEED_400_KHZ)
   {
      Wire.setClock(I2C_CLOCK_SPEED_400_KHZ);
   }
   //Diagnose der gemeinsamen INT Leitung
   intLine_tick();
}
void BPLC::beep(const uint8_t BEEPS, const int BEEP_INTERVAL)
{
   if(this->APP_APP.settings.device.application.f_useBuzzer)
   {
      this->APP_HAL.BUZZER.blinkOnce(BEEPS, BEEP_INTERVAL); 
   }   
}