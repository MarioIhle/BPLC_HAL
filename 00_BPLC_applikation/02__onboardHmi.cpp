/**
 * @file    02__onboardHmi.cpp
 * @brief   Onboard-HMI: verbindet Encoder, Menuelogik (hmiMenu) und Display (OLED_DISPLAY).
 *
 *          Laeuft im bplcTask. Bildinhalte werden nur uebergeben, der Display-Task sendet sie.
 *          Einstellungen gehen erst beim Bestaetigen in den Flash, weil das Schreiben beide Kerne kurz anhaelt.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "BPLC.h"

//---------------------------------------------------------------------------------------
// B - privater Bereich
//---------------------------------------------------------------------------------------
#define HMI_REFRESH_INTERVAL_MS_1000    1000    ///< Laufende Werte, Eingaben zeigt das HMI sofort. Selten, damit der I2C fuer die DIN11 frei bleibt
#define HMI_ROWS_PER_ERROR_2            2       ///< Code mit Modul und Alter, darunter der Klartext
#define HMI_MESSAGE_MS_2000             2000    ///< Anzeigedauer einer Rueckmeldung, eine Eingabe beendet sie
#define HMI_BACK_TEXT                   "< Zurueck"
#define HMI_MODE_BACK                   APP_MODE__INIT  ///< Auswahl "Zurueck" bei der Betriebsart, INIT ist nicht waehlbar
#define HMI_NETWORK_OWN_ROWS_3          3       ///< Rolle, Adresse, Zustand
#define HMI_NETWORK_ROW_ROLE            0
#define HMI_NETWORK_ROW_ADDRESS_1       1
#define HMI_STATUS_ROW_NETWORK_2        2
#define HMI_STATUS_ROW_ERRORS_3         3
#define HMI_BUZZER_ON_VALUE_150         150
#define HMI_INPUT_BEEP_MS_50            50
#define HMI_BYTES_PER_KB_1024           1024
#define HMI_MS_PER_MINUTE_60000         60000UL
#define HMI_MINUTES_PER_HOUR_60         60
#define HMI_HOURS_PER_DAY_24            24
#define HMI_ADDRESS_OFF                 0       ///< Geraet ohne Bus
#define HMI_ERROR_TEXT_SEPARATOR        "_ERROR__"

typedef enum
{
    HMI_SETTING_ADDRESS,
    HMI_SETTING_BUZZER,
    HMI_SETTING_TURN_BEEP,
    HMI_SETTING_ENCODER_INVERTED,
    HMI_SETTING_COUNT,
} eHmiSetting_t;

static const char* const    this_arrModeTexts[APP_MODE__COUNT]      = {"INIT", "STOP", "RUN", "SAFE STATE", "DIAGNOSE", "SIMULATION"};
static const char* const    this_arrSettingNames[HMI_SETTING_COUNT] = {"Adresse", "Buzzer", "Ton beim Drehen", "Drehrichtung"};

static void         this_showExtendedMessage();
static uint8_t      this_getListLength  (const uint8_t ENTRY_COUNT);
static sOledRow_t*  this_findRow        (sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY, const int16_t ENTRY);
static const char*  this_getNodeText    (const e_COM_NODE_STATE_t NODE_STATE);
static void         this_setRow         (volatile sOledRow_t* const cp_row, const char* const CP_LEFT, const char* const CP_RIGHT);
static void         this_setRowNumber   (volatile sOledRow_t* const cp_row, const char* const CP_LEFT, const int32_t VALUE);
static void         this_formatDuration (volatile char* const cp_text, const size_t TEXT_LENGTH, const uint32_t DURATION_MS);

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Richtet Encoder und Menue ein.
 */
void BPLC::setupHMI()
{
    if(this->APP_APP.settings.device.application.f_encoderInverted)
    {
        this->APP_HAL.ENCODER.invertTurningDirection();
    }
    else
    {
        //Standarddrehrichtung
    }
    hmiMenu_init(&this->APP_HMI.menu, millis());
    this->APP_HMI.editValue      = 0;
    this->APP_HMI.lastErrorCount = 0;
    this->APP_HMI.to_refresh.setInterval(HMI_REFRESH_INTERVAL_MS_1000);
}

/**
 * @brief  Wertet den Encoder aus und aktualisiert die Anzeige.
 */
void BPLC::tickHMI()
{
    const e_MOVEMENT_t  TURNING_DIRECTION   = this->APP_HAL.ENCODER.getTurningDirection();
    const bool          IS_TURN_BEEP_ON     = this->APP_APP.settings.device.application.f_beepOnEncoderInput;
    sHmiMenuOutput_t    output              = {HMI_MENU_EVENT_NONE, 0, false, false};

    if(this->APP_APP.settings.device.extensionCards.oledAvailable)
    {
        const uint8_t   ERROR_COUNT = this->systemErrorManager.getErrorCount();
        sHmiMenuInput_t input;
        memset(&input, 0, sizeof(input));
        input.now_ms            = millis();
        input.turnStep          = (int8_t)((MOVEMENT__RIGHT == TURNING_DIRECTION) ? 1 : ((MOVEMENT__LEFT == TURNING_DIRECTION) ? -1 : 0));
        input.isButtonDown      = this->APP_HAL.ENCODER.isButtonDown();
        input.isWakeRequested   = (ERROR_COUNT > this->APP_HMI.lastErrorCount);
        this->APP_HMI.lastErrorCount = ERROR_COUNT;
        this->fillHmiPages(&input);

        hmiMenu_tick(&this->APP_HMI.menu, &input, &output);
        this->handleHmiEvent(&output);

        const bool IS_INPUT = (output.isTurned || output.isPressed || input.isWakeRequested);
        if(IS_INPUT || this->APP_HMI.to_refresh.check())
        {
            const bool IS_EXTENDED = (HMI_MENU_EVENT_DISPLAY_EXTENDED == output.event);
            //Die naechste Aktualisierung ersetzt die Rueckmeldung wieder durch die Seite
            this->APP_HMI.to_refresh.setInterval(IS_EXTENDED ? HMI_MESSAGE_MS_2000 : HMI_REFRESH_INTERVAL_MS_1000);
            if(IS_EXTENDED)
            {
                this_showExtendedMessage();
            }
            else
            {
                //Die Eingabe kann Seite oder Fehlerliste geaendert haben
                this->fillHmiPages(&input);
                this->showHmiPage(&input);
            }
        }
        else
        {
            //Naechste Aktualisierung noch nicht faellig
        }
    }
    else
    {
        //Ohne Display keine unsichtbare Bedienung, nur der Bedienton
        output.isTurned  = (MOVEMENT__IDLE != TURNING_DIRECTION);
        output.isPressed = this->APP_HAL.ENCODER.buttonReleased();
    }

    if((IS_TURN_BEEP_ON && output.isTurned) || output.isPressed)
    {
        this->beep(1, HMI_INPUT_BEEP_MS_50);
    }
    else
    {
        //Kein Bedienton
    }
}

void BPLC::setHmiValue(const uint8_t SLOT, const char* const CP_NAME, const float VALUE, const uint8_t DECIMALS, const char* const CP_UNIT)
{
    hmiValues_setValue(SLOT, CP_NAME, VALUE, DECIMALS, CP_UNIT, millis());
}

void BPLC::setHmiText(const uint8_t SLOT, const char* const CP_NAME, const char* const CP_TEXT)
{
    hmiValues_setText(SLOT, CP_NAME, CP_TEXT, millis());
}

/**
 * @brief  Beschreibt dem Menue, welche Seiten es gibt und was sich dort waehlen laesst.
 *         Anzeigeseiten lassen sich nur oeffnen, wenn nicht alle Zeilen auf das Display passen.
 * @param  cp_input  Eingaben des Menues.
 */
void BPLC::fillHmiPages(sHmiMenuInput_t* const cp_input)
{
    const uint8_t VALUE_COUNT  = hmiValues_getCount();
    const uint8_t NETWORK_ROWS = (uint8_t)(HMI_NETWORK_OWN_ROWS_3 + this->getKnownSlaveCount());
    const uint8_t ERROR_ROWS   = (uint8_t)(this->systemErrorManager.getErrorCount() * HMI_ROWS_PER_ERROR_2);

    cp_input->arrPages[HMI_PAGE_STATUS]   = {true,              1,                                HMI_PAGE_TYPE_EDITABLE};
    cp_input->arrPages[HMI_PAGE_VALUES]   = {(0 < VALUE_COUNT), this_getListLength(VALUE_COUNT),  HMI_PAGE_TYPE_READ_ONLY};
    cp_input->arrPages[HMI_PAGE_NETWORK]  = {true,              this_getListLength(NETWORK_ROWS), HMI_PAGE_TYPE_READ_ONLY};
    cp_input->arrPages[HMI_PAGE_ERRORS]   = {true,              ERROR_ROWS,                       HMI_PAGE_TYPE_ACTION};
    cp_input->arrPages[HMI_PAGE_SYSTEM]   = {true,              0,                                HMI_PAGE_TYPE_READ_ONLY};
    cp_input->arrPages[HMI_PAGE_VDIP]     = {true,              vDIP_COUNT,                       HMI_PAGE_TYPE_EDITABLE};
    cp_input->arrPages[HMI_PAGE_SETTINGS] = {true,              HMI_SETTING_COUNT,                HMI_PAGE_TYPE_EDITABLE};
}

/**
 * @brief  Fuehrt das Ereignis des Menues aus.
 * @param  CP_OUTPUT  Ereignis.
 */
void BPLC::handleHmiEvent(const sHmiMenuOutput_t* const CP_OUTPUT)
{
    const eHmiPage_t PAGE = this->APP_HMI.menu.page;
    //Ereignisse gibt es nur auf Eintraegen, bei der einzeiligen Statusseite ist die Zeile ohne Bedeutung
    const uint8_t    SELECTED_ROW = this->APP_HMI.menu.selectedRow;
    const uint8_t    ROW          = (HMI_MENU_BACK_ROW == SELECTED_ROW) ? 0 : (uint8_t)(SELECTED_ROW - HMI_MENU_FIRST_ENTRY_ROW_1);

    switch(CP_OUTPUT->event)
    {
        case HMI_MENU_EVENT_EDIT_START:
            this->APP_HMI.editValue = this->getHmiEditValue(PAGE, ROW);
        break;

        case HMI_MENU_EVENT_EDIT_STEP:
            if(HMI_PAGE_STATUS == PAGE)
            {
                //Diagnose und Simulation nur ueber den Host
                this->APP_HMI.editValue = constrain((this->APP_HMI.editValue + CP_OUTPUT->editStep), (int32_t)HMI_MODE_BACK, (int32_t)APP_MODE__SAFE_STATE);
            }
            else if(HMI_PAGE_VDIP == PAGE)
            {
                this->APP_HMI.editValue = constrain((this->APP_HMI.editValue + CP_OUTPUT->editStep), (int32_t)INT16_MIN, (int32_t)INT16_MAX);
            }
            else if(HMI_SETTING_ADDRESS == ROW)
            {
                this->APP_HMI.editValue = constrain((this->APP_HMI.editValue + CP_OUTPUT->editStep), (int32_t)HMI_ADDRESS_OFF, (int32_t)LAST_POSSIBLE_SLAVE_ADRESS);
            }
            else
            {
                //Die uebrigen Einstellungen kennen nur zwei Werte
                this->APP_HMI.editValue = ((0 == this->APP_HMI.editValue) ? 1 : 0);
            }
        break;

        case HMI_MENU_EVENT_EDIT_CONFIRM:
        {
            const bool IS_BACK    = ((HMI_PAGE_STATUS == PAGE) && (HMI_MODE_BACK == this->APP_HMI.editValue));
            const bool IS_CHANGED = (this->getHmiEditValue(PAGE, ROW) != this->APP_HMI.editValue);
            if(IS_CHANGED && (!IS_BACK))
            {
                this->applyHmiEditValue(PAGE, ROW);
            }
            else
            {
                //Unveraendert oder "Zurueck", weder umschalten noch speichern
            }
        }
        break;

        case HMI_MENU_EVENT_ACTION:
            //Einzige Seite mit Aktion ist die Fehlerliste
            this->systemErrorManager.resetAllErrors(__FILENAME__, __LINE__);
        break;

        case HMI_MENU_EVENT_DISPLAY_EXTENDED:
        case HMI_MENU_EVENT_NONE:
        default:
            //Nichts zu tun
        break;
    }
}

/**
 * @brief  Liefert den geltenden Wert einer bearbeitbaren Zeile.
 * @param  PAGE  Seite.
 * @param  ROW   Zeile.
 * @return Betriebsart, vDIP-Wert, Busadresse oder Einstellung als 0/1.
 */
int32_t BPLC::getHmiEditValue(const eHmiPage_t PAGE, const uint8_t ROW)
{
    int32_t value = 0;

    if(HMI_PAGE_STATUS == PAGE)
    {
        value = (int32_t)this->APP_APP.deviceMode;
    }
    else if(HMI_PAGE_VDIP == PAGE)
    {
        value = this->getVDip((e_V_DIP_t)ROW);
    }
    else if(HMI_SETTING_ADDRESS == ROW)
    {
        value = this->APP_APP.settings.device.communication.deviceAddress;
    }
    else if(HMI_SETTING_BUZZER == ROW)
    {
        value = this->APP_APP.settings.device.application.f_useBuzzer ? 1 : 0;
    }
    else if(HMI_SETTING_TURN_BEEP == ROW)
    {
        value = this->APP_APP.settings.device.application.f_beepOnEncoderInput ? 1 : 0;
    }
    else
    {
        value = this->APP_APP.settings.device.application.f_encoderInverted ? 1 : 0;
    }
    return value;
}

/**
 * @brief  Uebernimmt den bearbeiteten Wert, Einstellungen werden gespeichert.
 * @param  PAGE  Seite.
 * @param  ROW   Zeile.
 */
void BPLC::applyHmiEditValue(const eHmiPage_t PAGE, const uint8_t ROW)
{
    const int32_t   VALUE   = this->APP_HMI.editValue;
    const bool      IS_ON   = (0 != VALUE);

    if(HMI_PAGE_STATUS == PAGE)
    {
        if(APP_MODE__RUN == VALUE)
        {
            //RUN ist eine Startbetriebsart: aus Simulation oder Hardware-Diagnose heraus mit Neustart
            this->requestBootMode(APP_MODE__RUN);
        }
        else
        {
            this->setDeviceModeInternal((e_APP_MODE_t)VALUE);
        }
    }
    else if(HMI_PAGE_VDIP == PAGE)
    {
        this->setVDip((e_V_DIP_t)ROW, (int16_t)VALUE);
        this->playConfirmTones();
    }
    else
    {
        if(HMI_SETTING_ADDRESS == ROW)
        {
            //Rolle und Adresse gelten erst nach einem Neustart, der Knoten entsteht nur beim Setup
            this->APP_APP.settings.device.communication.deviceAddress = (uint8_t)VALUE;
            this->triggerSoftReset();
        }
        else if(HMI_SETTING_BUZZER == ROW)
        {
            this->APP_APP.settings.device.application.f_useBuzzer = IS_ON;
            this->APP_HAL.BUZZER.setOnValue(IS_ON ? HMI_BUZZER_ON_VALUE_150 : 0);
        }
        else if(HMI_SETTING_TURN_BEEP == ROW)
        {
            this->APP_APP.settings.device.application.f_beepOnEncoderInput = IS_ON;
        }
        else
        {
            this->APP_APP.settings.device.application.f_encoderInverted = IS_ON;
            this->APP_HAL.ENCODER.invertTurningDirection();
        }
        this->saveDeviceSettings();
    }
}

/**
 * @brief  Baut den Bildinhalt der aktuellen Seite und uebergibt ihn dem Display-Task.
 * @param  CP_INPUT  Seitendaten dieses Durchlaufs.
 */
void BPLC::showHmiPage(const sHmiMenuInput_t* const CP_INPUT)
{
    const eHmiPage_t    PAGE            = this->APP_HMI.menu.page;
    const bool          IS_BROWSING     = (HMI_MENU_STATE_BROWSE == this->APP_HMI.menu.state);
    const bool          IS_LIST_OPEN    = ((!IS_BROWSING) && (HMI_PAGE_STATUS != PAGE));
    const uint8_t       ENTRY_COUNT     = CP_INPUT->arrPages[PAGE].rowCount;
    //Eintrag in der obersten Zeile, -1 wenn dort "Zurueck" steht
    const int16_t       FIRST_ENTRY     = IS_LIST_OPEN ? (int16_t)(this->APP_HMI.menu.firstRow - HMI_MENU_FIRST_ENTRY_ROW_1) : 0;
    sOledScreen_t       screen;
    memset(&screen, 0, sizeof(screen));

    screen.isDisplayOn = this->APP_HMI.menu.isDisplayOn;
    screen.isEditing   = (HMI_MENU_STATE_EDIT == this->APP_HMI.menu.state);
    if(IS_LIST_OPEN)
    {
        screen.selectedRow  = (uint8_t)(this->APP_HMI.menu.selectedRow - this->APP_HMI.menu.firstRow);
        screen.firstListRow = this->APP_HMI.menu.firstRow;
        screen.listRowCount = (uint8_t)(ENTRY_COUNT + HMI_MENU_FIRST_ENTRY_ROW_1);
    }
    else
    {
        //Beim Blaettern zeigt der Scrollbalken schon, dass die Liste laenger ist
        screen.selectedRow  = screen.isEditing ? 0 : OLED_ROW_NONE;
        screen.listRowCount = ENTRY_COUNT;
    }
    if(0 > FIRST_ENTRY)
    {
        this_setRow(&screen.arrRows[0], HMI_BACK_TEXT, "");
    }
    else
    {
        //Oben steht ein Eintrag
    }

    //Punktleiste nur ueber sichtbare Seiten
    for(uint8_t pageIndex = 0; pageIndex < HMI_PAGE_COUNT; pageIndex++)
    {
        if(CP_INPUT->arrPages[pageIndex].isVisible)
        {
            screen.pageIndex = (PAGE == pageIndex) ? screen.pageCount : screen.pageIndex;
            screen.pageCount++;
        }
        else
        {
            //Seite ausgeblendet
        }
    }

    switch(PAGE)
    {
        case HMI_PAGE_VALUES:   this->fillValuesPage(&screen, FIRST_ENTRY);                     break;
        case HMI_PAGE_NETWORK:  this->fillNetworkPage(&screen, FIRST_ENTRY);                    break;
        case HMI_PAGE_ERRORS:   this->fillErrorsPage(&screen, FIRST_ENTRY);                     break;
        case HMI_PAGE_SYSTEM:   this->fillSystemPage(&screen);                                  break;
        case HMI_PAGE_VDIP:
        case HMI_PAGE_SETTINGS: this->fillEditPage(&screen, PAGE, FIRST_ENTRY, ENTRY_COUNT);    break;
        case HMI_PAGE_STATUS:
        default:                this->fillStatusPage(&screen);                                  break;
    }
    oledDisplay_show(&screen);
}

/**
 * @brief  Statusseite: Betriebsart gross, darunter Netz und Fehlerzahl.
 */
void BPLC::fillStatusPage(sOledScreen_t* const cp_screen)
{
    const uint8_t   ERROR_COUNT     = this->systemErrorManager.getErrorCount();
    const int32_t   SHOWN_MODE      = cp_screen->isEditing ? this->APP_HMI.editValue : (int32_t)this->APP_APP.deviceMode;
    const bool      IS_MODE_VALID   = ((0 <= SHOWN_MODE) && (APP_MODE__COUNT > SHOWN_MODE));
    const bool      IS_NODE_DEFINED = (nullptr != this->APP_COM.p_comNode);

    const bool      HAS_NAME        = ('\0' != this->APP_APP.arrDeviceName[0]);
    snprintf(cp_screen->arrTitle, sizeof(cp_screen->arrTitle), "%s", HAS_NAME ? this->APP_APP.arrDeviceName : "STATUS");
    snprintf(cp_screen->arrInfo, sizeof(cp_screen->arrInfo), "ADR %u", this->APP_APP.settings.device.communication.deviceAddress);
    const bool      IS_BACK_SHOWN   = (cp_screen->isEditing && (HMI_MODE_BACK == SHOWN_MODE));
    snprintf(cp_screen->arrHeadline, sizeof(cp_screen->arrHeadline), "%s", IS_BACK_SHOWN ? HMI_BACK_TEXT : (IS_MODE_VALID ? this_arrModeTexts[SHOWN_MODE] : "?"));
    this_setRow(&cp_screen->arrRows[HMI_STATUS_ROW_NETWORK_2], "Netz", IS_NODE_DEFINED ? this_getNodeText(this->APP_COM.p_comNode->getNodeState()) : "Aus");

    if(0 == ERROR_COUNT)
    {
        this_setRow(&cp_screen->arrRows[HMI_STATUS_ROW_ERRORS_3], "Keine Fehler", "");
    }
    else
    {
        this_setRowNumber(&cp_screen->arrRows[HMI_STATUS_ROW_ERRORS_3], "Fehler", ERROR_COUNT);
    }
}

/**
 * @brief  Werteseite mit den Projektwerten.
 * @param  FIRST_ENTRY  Eintrag in der obersten Zeile.
 */
void BPLC::fillValuesPage(sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY)
{
    const uint32_t  NOW_MS      = millis();
    const uint8_t   VALUE_COUNT = hmiValues_getCount();

    snprintf(cp_screen->arrTitle, sizeof(cp_screen->arrTitle), "WERTE");
    for(uint8_t valueIndex = 0; valueIndex < VALUE_COUNT; valueIndex++)
    {
        sOledRow_t* const P_ROW = this_findRow(cp_screen, FIRST_ENTRY, valueIndex);
        if(nullptr != P_ROW)
        {
            sHmiValueRow_t valueRow;
            (void)hmiValues_getRow(valueIndex, NOW_MS, &valueRow);
            this_setRow(P_ROW, valueRow.arrName, valueRow.arrText);
        }
        else
        {
            //Zeile nicht sichtbar
        }
    }
}

/**
 * @brief  Netzwerkseite: eigener Knoten, am Master danach alle bekannten Slaves mit verpassten Polls.
 * @param  FIRST_ENTRY  Eintrag in der obersten Zeile.
 */
void BPLC::fillNetworkPage(sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY)
{
    nodeInterface* const    P_NODE          = this->APP_COM.p_comNode;
    const bool              IS_NODE_DEFINED = (nullptr != P_NODE);
    const bool              IS_MASTER       = (IS_NODE_DEFINED && P_NODE->isMaster());
    int16_t                 entry           = HMI_NETWORK_OWN_ROWS_3;

    snprintf(cp_screen->arrTitle, sizeof(cp_screen->arrTitle), "NETZWERK");

    for(uint8_t ownIndex = 0; ownIndex < HMI_NETWORK_OWN_ROWS_3; ownIndex++)
    {
        sOledRow_t* const P_ROW = this_findRow(cp_screen, FIRST_ENTRY, ownIndex);
        if(nullptr == P_ROW)
        {
            //Zeile nicht sichtbar
        }
        else if(HMI_NETWORK_ROW_ROLE == ownIndex)
        {
            this_setRow(P_ROW, "Rolle", IS_MASTER ? "MASTER" : (IS_NODE_DEFINED ? "SLAVE" : "Aus"));
        }
        else if(HMI_NETWORK_ROW_ADDRESS_1 == ownIndex)
        {
            this_setRowNumber(P_ROW, "Adresse", this->APP_APP.settings.device.communication.deviceAddress);
        }
        else
        {
            this_setRow(P_ROW, "Status", IS_NODE_DEFINED ? this_getNodeText(P_NODE->getNodeState()) : "Aus");
        }
    }

    if(IS_MASTER)
    {
        uint8_t onlineCount = 0;
        uint8_t knownCount  = 0;
        for(uint16_t slaveAddress = FIRST_POSSIBLE_SLAVE_ADRESS; slaveAddress <= LAST_POSSIBLE_SLAVE_ADRESS; slaveAddress++)
        {
            if(this->isSlaveKnown((uint8_t)slaveAddress))
            {
                const e_COM_NODE_STATE_t SLAVE_STATE = P_NODE->getSlaveState((uint8_t)slaveAddress);
                sOledRow_t* const        P_ROW       = this_findRow(cp_screen, FIRST_ENTRY, entry);
                if(nullptr != P_ROW)
                {
                    snprintf(P_ROW->arrLeft, sizeof(P_ROW->arrLeft), "Knoten %u", slaveAddress);
                    snprintf(P_ROW->arrRight, sizeof(P_ROW->arrRight), "%s %u", this_getNodeText(SLAVE_STATE), P_NODE->getSlaveMissedPolls((uint8_t)slaveAddress));
                }
                else
                {
                    //Zeile nicht sichtbar
                }
                onlineCount = (uint8_t)(onlineCount + ((COM_NODE_STATE__AVAILABLE == SLAVE_STATE) ? 1 : 0));
                knownCount++;
                entry++;
            }
            else
            {
                //Adresse nie angebunden
            }
        }
        snprintf(cp_screen->arrInfo, sizeof(cp_screen->arrInfo), "%u/%u", onlineCount, knownCount);
    }
    else
    {
        //Slaves kennen die anderen Knoten nicht
    }
}

/**
 * @brief  Fehlerseite, je Fehler Code mit Modul und Alter, darunter der Klartext.
 * @param  FIRST_ENTRY  Eintrag in der obersten Zeile.
 */
void BPLC::fillErrorsPage(sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY)
{
    const uint8_t   ERROR_COUNT     = this->systemErrorManager.getErrorCount();
    //"Zurueck" und das Blaettern quittieren nicht
    const bool      IS_ACKNOWLEDGE  = (HMI_MENU_BACK_ROW != this->APP_HMI.menu.selectedRow);

    snprintf(cp_screen->arrTitle, sizeof(cp_screen->arrTitle), "FEHLER");
    if(!IS_ACKNOWLEDGE)
    {
        snprintf(cp_screen->arrInfo, sizeof(cp_screen->arrInfo), "%u", ERROR_COUNT);
    }
    else
    {
        snprintf(cp_screen->arrInfo, sizeof(cp_screen->arrInfo), "Quitt.?");
    }

    if(0 == ERROR_COUNT)
    {
        this_setRow(&cp_screen->arrRows[0], "Keine Fehler", "");
    }
    else
    {
        ERROR_errorText errorText;
        for(uint8_t errorIndex = 0; errorIndex < ERROR_COUNT; errorIndex++)
        {
            const int16_t       ENTRY       = (int16_t)(errorIndex * HMI_ROWS_PER_ERROR_2);
            sOledRow_t* const   P_CODE_ROW  = this_findRow(cp_screen, FIRST_ENTRY, ENTRY);
            sOledRow_t* const   P_TEXT_ROW  = this_findRow(cp_screen, FIRST_ENTRY, (int16_t)(ENTRY + 1));
            const bool          IS_SHOWN    = ((nullptr != P_CODE_ROW) || (nullptr != P_TEXT_ROW));
            if(IS_SHOWN)
            {
                const s_error_t* const  P_ERROR     = this->systemErrorManager.getError(errorIndex);
                String                  text        = errorText.getErrorCodeText(P_ERROR->errorCode);
                const int               SPLIT       = text.indexOf(HMI_ERROR_TEXT_SEPARATOR);
                const bool              IS_SPLIT    = (0 < SPLIT);
                const String            MODULE_NAME = IS_SPLIT ? text.substring(0, SPLIT) : String("");
                text = IS_SPLIT ? text.substring(SPLIT + (int)strlen(HMI_ERROR_TEXT_SEPARATOR)) : text;
                text.replace('_', ' ');

                if(nullptr != P_CODE_ROW)
                {
                    snprintf(P_CODE_ROW->arrLeft, sizeof(P_CODE_ROW->arrLeft), "%u %s", (uint8_t)P_ERROR->errorCode, MODULE_NAME.c_str());
                    this_formatDuration(P_CODE_ROW->arrRight, sizeof(P_CODE_ROW->arrRight), (uint32_t)(millis() - (uint32_t)P_ERROR->timestamp));
                }
                else
                {
                    //Nur der Klartext ist sichtbar
                }
                if(nullptr != P_TEXT_ROW)
                {
                    this_setRow(P_TEXT_ROW, text.c_str(), "");
                }
                else
                {
                    //Nur der Code ist sichtbar
                }
            }
            else
            {
                //Fehler nicht sichtbar
            }
        }
    }
}

/**
 * @brief  Systemseite: Version, Laufzeit und freier RAM.
 */
void BPLC::fillSystemPage(sOledScreen_t* const cp_screen)
{
    char arrDuration[OLED_ROW_RIGHT_LENGTH_14] = "";
    char arrRam[OLED_ROW_RIGHT_LENGTH_14]      = "";

    this_formatDuration(arrDuration, sizeof(arrDuration), millis());
    snprintf(arrRam, sizeof(arrRam), "%u kB", (unsigned int)(ESP.getFreeHeap() / HMI_BYTES_PER_KB_1024));

    snprintf(cp_screen->arrTitle, sizeof(cp_screen->arrTitle), "SYSTEM");
    this_setRow(&cp_screen->arrRows[0], "BPLC_HAL", BPLC_HAL_VERSION);
    this_setRow(&cp_screen->arrRows[1], "Laufzeit", arrDuration);
    this_setRow(&cp_screen->arrRows[2], "RAM frei", arrRam);
}

/**
 * @brief  Seiten vDIP und Einstellungen.
 * @param  PAGE         HMI_PAGE_VDIP oder HMI_PAGE_SETTINGS.
 * @param  FIRST_ENTRY  Eintrag in der obersten Zeile.
 * @param  ENTRY_COUNT  Anzahl Eintraege der Seite.
 */
void BPLC::fillEditPage(sOledScreen_t* const cp_screen, const eHmiPage_t PAGE, const int16_t FIRST_ENTRY, const uint8_t ENTRY_COUNT)
{
    const bool IS_VDIP = (HMI_PAGE_VDIP == PAGE);

    snprintf(cp_screen->arrTitle, sizeof(cp_screen->arrTitle), "%s", IS_VDIP ? "vDIP" : "EINSTELLUNG");
    for(uint8_t entryIndex = 0; entryIndex < ENTRY_COUNT; entryIndex++)
    {
        sOledRow_t* const   P_ROW     = this_findRow(cp_screen, FIRST_ENTRY, entryIndex);
        const bool          IS_EDITED = (cp_screen->isEditing && ((entryIndex + HMI_MENU_FIRST_ENTRY_ROW_1) == this->APP_HMI.menu.selectedRow));
        const int32_t       VALUE     = IS_EDITED ? this->APP_HMI.editValue : this->getHmiEditValue(PAGE, entryIndex);
        if(nullptr == P_ROW)
        {
            //Zeile nicht sichtbar
        }
        else if(IS_VDIP)
        {
            char arrName[OLED_ROW_LEFT_LENGTH_22] = "";
            snprintf(arrName, sizeof(arrName), "DIP %u", (entryIndex + 1));
            this_setRowNumber(P_ROW, arrName, VALUE);
        }
        else if(HMI_SETTING_ADDRESS == entryIndex)
        {
            if(HMI_ADDRESS_OFF == VALUE)
            {
                this_setRow(P_ROW, this_arrSettingNames[entryIndex], "aus");
            }
            else if(MASTER_NODE_ADDRESS == VALUE)
            {
                this_setRow(P_ROW, this_arrSettingNames[entryIndex], "1 Master");
            }
            else
            {
                this_setRowNumber(P_ROW, this_arrSettingNames[entryIndex], VALUE);
            }
        }
        else if(HMI_SETTING_ENCODER_INVERTED == entryIndex)
        {
            this_setRow(P_ROW, this_arrSettingNames[entryIndex], (0 != VALUE) ? "links" : "rechts");
        }
        else
        {
            this_setRow(P_ROW, this_arrSettingNames[entryIndex], (0 != VALUE) ? "an" : "aus");
        }
    }
}

/**
 * @brief  Prueft, ob ein Slave schon einmal gesehen wurde (gleiche Regel wie printNetworkNodes).
 * @param  ADDRESS  Slave-Adresse.
 * @return TRUE, wenn der Master ihn kennt.
 */
bool BPLC::isSlaveKnown(const uint8_t ADDRESS)
{
    return ((COM_NODE_STATE__NOT_AVAILABLE != this->APP_COM.p_comNode->getSlaveState(ADDRESS))
         || (0 != this->APP_COM.p_comNode->getSlaveMissedPolls(ADDRESS)));
}

/**
 * @brief  Zaehlt die bekannten Slaves, nur auf der Netzwerkseite, da alle Adressen geprueft werden.
 * @return Anzahl, 0 am Slave und auf anderen Seiten.
 */
uint8_t BPLC::getKnownSlaveCount()
{
    uint8_t     knownCount  = 0;
    const bool  IS_NEEDED   = ((HMI_PAGE_NETWORK == this->APP_HMI.menu.page)
                            && (nullptr != this->APP_COM.p_comNode) && this->APP_COM.p_comNode->isMaster());
    if(IS_NEEDED)
    {
        for(uint16_t slaveAddress = FIRST_POSSIBLE_SLAVE_ADRESS; slaveAddress <= LAST_POSSIBLE_SLAVE_ADRESS; slaveAddress++)
        {
            knownCount = (uint8_t)(knownCount + (this->isSlaveKnown((uint8_t)slaveAddress) ? 1 : 0));
        }
    }
    else
    {
        //Anzahl wird gerade nicht angezeigt
    }
    return knownCount;
}

//---------------------------------------------------------------------------------------
// D - Implementierung privater Bereich
//---------------------------------------------------------------------------------------
/**
 * @brief  Zeigt die Rueckmeldung, dass das Display einmalig laenger an bleibt.
 */
static void this_showExtendedMessage()
{
    sOledScreen_t screen;
    memset(&screen, 0, sizeof(screen));
    screen.isDisplayOn = true;
    screen.selectedRow = 0;     //Heller Balken, damit die Meldung auffaellt
    snprintf(screen.arrTitle, sizeof(screen.arrTitle), "DISPLAY");
    snprintf(screen.arrHeadline, sizeof(screen.arrHeadline), "%u min an", (unsigned int)(HMI_MENU_EXTENDED_ON_MS_300000 / HMI_MS_PER_MINUTE_60000));
    oledDisplay_show(&screen);
}

/**
 * @brief  Eintraege einer Anzeigeseite zum Durchscrollen.
 * @param  ENTRY_COUNT  Eintraege der Seite.
 * @return ENTRY_COUNT, 0 wenn alle auf das Display passen und die Seite sich nicht oeffnen laesst.
 */
static uint8_t this_getListLength(const uint8_t ENTRY_COUNT)
{
    return (OLED_ROW_COUNT_4 < ENTRY_COUNT) ? ENTRY_COUNT : 0;
}

/**
 * @brief  Sucht die Displayzeile eines Listeneintrags.
 * @param  cp_screen    Bildinhalt.
 * @param  FIRST_ENTRY  Eintrag in der obersten Zeile.
 * @param  ENTRY        Gesuchter Eintrag.
 * @return Zeile oder nullptr, wenn der Eintrag nicht sichtbar ist.
 */
static sOledRow_t* this_findRow(sOledScreen_t* const cp_screen, const int16_t FIRST_ENTRY, const int16_t ENTRY)
{
    const int16_t   ROW        = (int16_t)(ENTRY - FIRST_ENTRY);
    const bool      IS_VISIBLE = ((0 <= ROW) && (OLED_ROW_COUNT_4 > ROW));
    return IS_VISIBLE ? &cp_screen->arrRows[ROW] : nullptr;
}

/**
 * @brief  Liefert den Anzeigetext eines Knotenzustands.
 */
static const char* this_getNodeText(const e_COM_NODE_STATE_t NODE_STATE)
{
    const char* p_text = "?";
    switch(NODE_STATE)
    {
        case COM_NODE_STATE__AVAILABLE:                     p_text = "OK";          break;
        case COM_NODE_STATE__AVAILABLE_DEBUG_MODE:          p_text = "DEBUG";       break;
        case COM_NODE_STATE__TRYING_TO_ATTACH_TO_MASTER:    p_text = "Anmelden";    break;
        case COM_NODE_STATE__RESYNC_PORTS:                  p_text = "Abgleich";    break;
        case COM_NODE_STATE__NO_SLAVE_AVAILABLE:            p_text = "Kein Slave";  break;
        case COM_NODE_STATE__NOT_AVAILABLE:                 p_text = "Getrennt";    break;
        default:                                                                    break;
    }
    return p_text;
}

/**
 * @brief  Setzt beide Texte einer Zeile, zu lange werden gekuerzt.
 */
static void this_setRow(volatile sOledRow_t* const cp_row, const char* const CP_LEFT, const char* const CP_RIGHT)
{
    snprintf((char*)cp_row->arrLeft, OLED_ROW_LEFT_LENGTH_22, "%s", CP_LEFT);
    snprintf((char*)cp_row->arrRight, OLED_ROW_RIGHT_LENGTH_14, "%s", CP_RIGHT);
}

/**
 * @brief  Setzt eine Zeile mit ganzzahligem Wert.
 */
static void this_setRowNumber(volatile sOledRow_t* const cp_row, const char* const CP_LEFT, const int32_t VALUE)
{
    char arrValue[OLED_ROW_RIGHT_LENGTH_14] = "";
    snprintf(arrValue, sizeof(arrValue), "%ld", (long)VALUE);
    this_setRow(cp_row, CP_LEFT, arrValue);
}

/**
 * @brief  Formatiert eine Dauer als "2d 03:15" (Tage, Stunden, Minuten).
 */
static void this_formatDuration(volatile char* const cp_text, const size_t TEXT_LENGTH, const uint32_t DURATION_MS)
{
    const unsigned int TOTAL_MINUTES = (unsigned int)(DURATION_MS / HMI_MS_PER_MINUTE_60000);
    const unsigned int TOTAL_HOURS   = (TOTAL_MINUTES / HMI_MINUTES_PER_HOUR_60);
    snprintf((char*)cp_text, TEXT_LENGTH, "%ud %02u:%02u", (TOTAL_HOURS / HMI_HOURS_PER_DAY_24), (TOTAL_HOURS % HMI_HOURS_PER_DAY_24), (TOTAL_MINUTES % HMI_MINUTES_PER_HOUR_60));
}
