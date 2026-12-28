/**
 * @file    HAL_VIRTUAL.h
 * @brief   Virtuelle Erweiterungskarte fuer die Simulation (APP_MODE__SIMULATION).
 *
 *          Ersetzt jede Erweiterungskarte ausser der MCU11 ohne I2C. Ausgaenge werden bei
 *          Aenderung als Zeile auf Serial gemeldet, Eingaenge setzt der PC ueber Steuerzeilen
 *          (siehe virtualEcLogic.h). Kanalgrenzen entsprechen der echten Karte, damit falsche
 *          Zuordnungen wie auf der Hardware auffallen.
 *
 *          Meldungen an den PC:
 *          - "#VEC CARD <Karte> <Adr>"
 *          - "#VEC MAP <Karte> <Adr> <Kanal> <IO-Typ>"
 *          - "#VEC OUT <Karte> <Adr> <Kanal> <Wert>"   Wert bei MOT11: "<Geschwindigkeit> <Richtung>"
 *          - "#VEC CH <Karte> <Adr> <Kanal> <IO-Typ> <Wert>" als Antwort auf DUMP
 */
#ifndef HAL_VIRTUAL_H
#define HAL_VIRTUAL_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "HAL_interface.h"
#include "quadratureDecoder.h"
#include "virtualEcLogic.h"

/** Kartentyp der virtuellen Karte, entspricht der Reihenfolge in eVirtualEcCard_t */
class HAL_VIRTUAL: public halInterface, private BPLC_moduleErrorHandler, private BPLC_logPrint
{
    public:
                    HAL_VIRTUAL             (const eVirtualEcCard_t CARD);
    //Hal interface
    bool            init                    (const e_EC_ADDR_t ADDR);
    bool            mapObjectToChannel      (IO_Interface* P_IO_OBJECT, const e_EC_CHANNEL_t CHANNEL);
    void            tick                    (const bool READ_INPUTS);
    void            controlCommand          (const e_EC_COMMAND_t COMMAND);
    uint8_t         getChannelCount         ()                                                          {return this->getCardChannelCount();}
    IO_Interface*   getChannelObject        (const uint8_t CHANNEL_INDEX)                               {return this->channels.get(CHANNEL_INDEX);}
    //Modul Error Interface
    uint8_t         getModuleErrorCount     ()                                                          {return this->getErrorCount();}
    e_BPLC_ERROR_t  getModuleErrorCode      (uint8_t ERROR_NUMBER)                                      {return this->getError(ERROR_NUMBER)->errorCode;}
    void            resetAllModuleErrors    (String FILE, const uint16_t LINE)                          {this->resetAllErrors(FILE, LINE);}
    void            setSuperiorErrorHandlerForModule (BPLC_moduleErrorHandler* P_SUPERIOR_ERROR_MANAGER){this->setSuperiorErrorHandler(P_SUPERIOR_ERROR_MANAGER);}

    /**
     * @brief  Wertet eine Steuerzeile vom PC aus und quittiert sie. Bei DUMP melden alle Karten ihre Kanaele.
     * @param  LINE  Zeile ab "#VEC".
     */
    static void     handleCommandLine       (const String LINE);

    private:
    void            tickOutput              (const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT);
    void            tickInput               (const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT);
    void            tickPulses              (const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT);
    void            tickEncoder             (const uint8_t CHANNEL_INDEX, IO_Interface* const P_IO_OBJECT);
    void            dumpChannels            ();
    void            sendLine                (const String TEXT);
    String          getChannelPrefix        (const String KIND, const uint8_t CHANNEL_INDEX);
    uint8_t         getCardChannelCount     ();
    uint8_t         getAddressNumber        ();

    eVirtualEcCard_t    card;
    BPLC_channelMap     channels;
    /** Ausgaenge: zuletzt gemeldeter Wert je Kanal */
    struct
    {
        uint32_t    lastValue[VIRTUAL_EC_CHANNEL_COUNT_8];
        bool        isReported[VIRTUAL_EC_CHANNEL_COUNT_8];
    }outputs;
    /** Impulse: Zeitpunkt des letzten Aufrufs und Pegel je Kanal */
    struct
    {
        uint32_t    lastTick_us[VIRTUAL_EC_CHANNEL_COUNT_8];
    }pulses;
    sQuadratureDecoder_t arrDecoder[VIRTUAL_EC_CHANNEL_COUNT_8] = {};   ///< Encoder, Index = Kanal der Spur A
    /** Verkettung aller virtuellen Karten fuer DUMP */
    HAL_VIRTUAL*        p_nextCard;
    static HAL_VIRTUAL* p_firstCard;
};
#endif
