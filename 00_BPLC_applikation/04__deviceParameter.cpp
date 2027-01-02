#include "BPLC.h"

#define FLASH_KEY_DEVICE_NAME   "deviceName"    ///< Eigener Key: ein Feld in deviceSettings wuerde Groesse und CRC aendern

void BPLC::setupParameterFlash()
{
   if(this->APP_APP.setup.f_setupParameterFlash == false)
   {
      const bool PARAMETER_PARTITION_AVAILABLE = this->parameterFlash.begin("parameterFlash");
      if(!PARAMETER_PARTITION_AVAILABLE)//Partitioin anlegen, wenn nicht vorhanden
      {
         this->printLog("FLASH PARAMETER PARTITION CREATED!", __FILENAME__, __LINE__);
         memset(this->APP_APP.settings.flashData, 0, sizeof(this->APP_APP.settings.flashData));
         this->parameterFlash.putBytes("deviceSettings", this->APP_APP.settings.flashData, sizeof(this->APP_APP.settings.flashData));
      }    
      this->APP_APP.setup.f_setupParameterFlash = true;  
   }
}
bool BPLC::loadDeviceSettings()
{      
   bool parameterOk = false;
   //Device Settings aus Flash laden
   this->parameterFlash.getBytes("deviceSettings", this->APP_APP.settings.flashData, sizeof(this->APP_APP.settings.flashData));   
   //Checksumme berechenn
   uint8_t loByteToCheck            = this->parameterFlash.getUChar("flashCRCLoByte");      
   uint8_t hiByteToCheck            = this->parameterFlash.getUChar("flashCRCHiByte");     
   uint8_t calculatedLoByte         = 0;
   uint8_t calculatedHiByte  = 0;
   //Berechnete und gespeicherte Checksumme vergleichen
   this->calculateCrC16(this->APP_APP.settings.flashData, sizeof(this->APP_APP.settings.flashData), &calculatedLoByte, &calculatedHiByte);

   if((calculatedLoByte == loByteToCheck )
   && (calculatedHiByte == hiByteToCheck))
   {
      parameterOk = true;
   }
   else
   {
      this->systemErrorManager.setError(BPLC_ERROR__FLASH_PARAMETER_CORUPT, __FILENAME__, __LINE__);
   }
   return parameterOk;
}
void BPLC::saveDeviceSettings()
{   
   const size_t SAVED_BYTES = this->parameterFlash.putBytes("deviceSettings", this->APP_APP.settings.flashData, sizeof(this->APP_APP.settings.flashData));  

   uint8_t loByteToCheck = 0;      
   uint8_t hiByteToCheck = 0;

   this->calculateCrC16(this->APP_APP.settings.flashData, sizeof(this->APP_APP.settings.flashData), &loByteToCheck, &hiByteToCheck);

   const size_t SAVED_LO_BYTES = this->parameterFlash.putUChar("flashCRCLoByte", loByteToCheck);      
   const size_t SAVED_HI_BYTES = this->parameterFlash.putUChar("flashCRCHiByte", hiByteToCheck);
   //Kein end(): Der Namespace wird nur einmal in setupParameterFlash() geoeffnet, weiteres Speichern waere sonst wirkungslos
   
   const bool IS_SAVED = ((sizeof(this->APP_APP.settings.flashData) == SAVED_BYTES)
                       && (sizeof(loByteToCheck) == SAVED_LO_BYTES)
                       && (sizeof(hiByteToCheck) == SAVED_HI_BYTES));
   if(IS_SAVED)
   {
      this->printLog("DEVICE SETTING SAVED IN FLASH!", __FILENAME__, __LINE__);
   }
   else
   {
      this->printLog("SAVING DEVICE SETTINGS FAILED!", __FILENAME__, __LINE__);
   }

   //begin() speichert nach einem Versionswechsel selbst, das ist keine Eingabe
   if(IS_SAVED && this->APP_APP.setup.f_bplcSetupDone)
   {
      this->playConfirmTones();
   }
   else
   {
      //Keine Bestaetigung
   }
}
void BPLC::loadDefaultParameter()
{
   this->APP_APP.settings.device.application.f_useBuzzer = true;
}

/**
 * @brief  Liest den Geraetenamen aus dem Flash, ohne Eintrag bleibt er leer.
 */
void BPLC::loadDeviceName()
{
   memset(this->APP_APP.arrDeviceName, 0, sizeof(this->APP_APP.arrDeviceName));
   if(this->parameterFlash.isKey(FLASH_KEY_DEVICE_NAME))
   {
      (void)this->parameterFlash.getString(FLASH_KEY_DEVICE_NAME, this->APP_APP.arrDeviceName, sizeof(this->APP_APP.arrDeviceName));
   }
   else
   {
      //Kein Name gespeichert
   }
}

/**
 * @brief  Setzt oder loescht den Geraetenamen und antwortet "#NAME OK <Text>" oder "#NAME ERR <Grund>".
 * @param  LINE  Zeile vom Host, "#NAME <Text>".
 */
void BPLC::handleNameLine(const String LINE)
{
   char                 arrName[DEVICE_NAME_LENGTH_14] = "";
   eDeviceNameResult_t  result = deviceName_parseLine(LINE.c_str(), arrName);

   if(DEVICE_NAME_RESULT_OK == result)
   {
      const bool IS_EMPTY  = ('\0' == arrName[0]);
      const bool IS_STORED = this->parameterFlash.isKey(FLASH_KEY_DEVICE_NAME);
      bool       isSaved   = true;
      if(!IS_EMPTY)
      {
         isSaved = (0 < this->parameterFlash.putString(FLASH_KEY_DEVICE_NAME, arrName));
      }
      else if(IS_STORED)
      {
         isSaved = this->parameterFlash.remove(FLASH_KEY_DEVICE_NAME);
      }
      else
      {
         //Es gibt keinen Namen zum Loeschen
      }

      if(isSaved)
      {
         memcpy(this->APP_APP.arrDeviceName, arrName, sizeof(this->APP_APP.arrDeviceName));
      }
      else
      {
         result = DEVICE_NAME_RESULT_FLASH_FAILED;
      }
   }
   else
   {
      //Name ungueltig, der bisherige bleibt
   }

   if(DEVICE_NAME_RESULT_OK == result)
   {
      Serial.print("#NAME OK " + String(this->APP_APP.arrDeviceName) + "\r\n");
      this->playConfirmTones();
   }
   else
   {
      Serial.print("#NAME ERR " + String(deviceName_getResultText(result)) + "\r\n");
      this->beep(1, 50);
   }
}
