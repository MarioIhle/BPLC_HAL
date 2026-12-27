/**
 * @file    virtualEcLogic.h
 * @brief   Logik der virtuellen Erweiterungskarten fuer den Desk-HIL-Test (Build-Flag BPLC_VIRTUAL_EC).
 *
 *          - Haelt die vom PC gesetzten Eingangswerte je Karte, Adresse und Kanal.
 *          - Zerlegt die Steuerzeilen "#VEC ..." vom PC.
 *          - Berechnet aus einer Frequenz die Anzahl der Impulse je Aufruf fuer Zaehler und Drehzahl.
 *
 *          Reines Logikmodul ohne Hardwarezugriff, dadurch auf dem PC testbar.
 *          Zeilenformat vom PC:
 *          - "#VEC IN <Karte> <Adr> <Kanal> <Wert>"  Eingang setzen (digital 0/1, analog Rohwert, Temperatur in °C)
 *          - "#VEC HZ <Karte> <Adr> <Kanal> <Hz>"    Impulsfrequenz fuer Zaehler und Drehzahl
 *          - "#VEC DUMP"                             alle zugeordneten Kanaele ausgeben
 *          Karte: DIN11, AIN11, DO11, REL11, MOT11, TMP11, PPO11, NANO11. Adresse und Kanal beginnen bei 1.
 */
#ifndef VIRTUAL_EC_LOGIC_H
#define VIRTUAL_EC_LOGIC_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define VIRTUAL_EC_ADDRESS_COUNT_8      8u      ///< Adressen je Kartentyp
#define VIRTUAL_EC_CHANNEL_COUNT_8      8u      ///< Kanaele je Karte
#define VIRTUAL_EC_PULSES_PER_TICK_MAX  64u     ///< Begrenzung, damit ein langer Aufrufabstand nicht blockiert
#define VIRTUAL_EC_DEFAULT_TEMP_C       20.0f   ///< Startwert fuer Temperaturkanaele, damit kein Fuehlerfehler entsteht
#define VIRTUAL_EC_NAME_LENGTH_MAX      8u      ///< Laengster Kartenname inklusive Endezeichen

/** Kartentyp, unabhaengig von e_EC_TYPE_t, damit das Modul ohne Arduino baut */
typedef enum
{
    VIRTUAL_EC_CARD_DIN11,
    VIRTUAL_EC_CARD_AIN11,
    VIRTUAL_EC_CARD_DO11,
    VIRTUAL_EC_CARD_REL11,
    VIRTUAL_EC_CARD_MOT11,
    VIRTUAL_EC_CARD_TMP11,
    VIRTUAL_EC_CARD_PPO11,
    VIRTUAL_EC_CARD_NANO11,
    VIRTUAL_EC_CARD_COUNT,
} eVirtualEcCard_t;

/** Art einer Steuerzeile */
typedef enum
{
    VIRTUAL_EC_COMMAND_INVALID,     ///< Zeile nicht verstanden
    VIRTUAL_EC_COMMAND_SET_INPUT,   ///< Eingangswert gesetzt
    VIRTUAL_EC_COMMAND_SET_FREQ,    ///< Impulsfrequenz gesetzt
    VIRTUAL_EC_COMMAND_DUMP,        ///< Ausgabe aller Kanaele angefordert
} eVirtualEcCommand_t;

/** Ergebnis einer Steuerzeile */
typedef struct
{
    eVirtualEcCommand_t command;
    eVirtualEcCard_t    card;
    uint8_t             address;    ///< 1..VIRTUAL_EC_ADDRESS_COUNT_8
    uint8_t             channel;    ///< 1..VIRTUAL_EC_CHANNEL_COUNT_8
    float               value;
} sVirtualEcCommandResult_t;

/**
 * @brief  Setzt alle Eingaenge auf 0, Temperaturen auf VIRTUAL_EC_DEFAULT_TEMP_C und alle Frequenzen auf 0.
 */
void virtualEcLogic_init(void);

/**
 * @brief  Wertet eine Steuerzeile aus und uebernimmt gesetzte Werte.
 * @param  CP_LINE      Zeile mit Endezeichen, beginnt mit "#VEC".
 * @param  cp_result    Ergebnis der Auswertung.
 */
void virtualEcLogic_parseLine(const char* const CP_LINE, volatile sVirtualEcCommandResult_t* const cp_result);

/**
 * @brief  Liefert den zuletzt gesetzten Eingangswert.
 * @param  CARD         Kartentyp.
 * @param  ADDRESS      Adresse ab 1.
 * @param  CHANNEL      Kanal ab 1.
 * @param  IS_TEMPERATURE  TRUE fuer Temperaturkanaele, dann gilt der Startwert VIRTUAL_EC_DEFAULT_TEMP_C.
 * @return Eingangswert, 0 bei ungueltigen Angaben.
 */
float virtualEcLogic_getInput(const eVirtualEcCard_t CARD, const uint8_t ADDRESS, const uint8_t CHANNEL, const bool IS_TEMPERATURE);

/**
 * @brief  Berechnet die Impulse seit dem letzten Aufruf fuer einen Zaehler- oder Drehzahlkanal.
 *         Der Rest einer angefangenen Periode wird fuer den naechsten Aufruf mitgefuehrt.
 * @param  CARD         Kartentyp.
 * @param  ADDRESS      Adresse ab 1.
 * @param  CHANNEL      Kanal ab 1.
 * @param  ELAPSED_US   Zeit seit dem letzten Aufruf fuer diesen Kanal in µs.
 * @return Anzahl steigender Flanken, hoechstens VIRTUAL_EC_PULSES_PER_TICK_MAX.
 */
uint32_t virtualEcLogic_getPulses(const eVirtualEcCard_t CARD, const uint8_t ADDRESS, const uint8_t CHANNEL, const uint32_t ELAPSED_US);

/**
 * @brief  Liefert den Kartennamen fuer die Meldungen an den PC.
 * @param  CARD         Kartentyp.
 * @return Name, "?" bei ungueltigem Typ.
 */
const char* virtualEcLogic_getCardName(const eVirtualEcCard_t CARD);

#ifdef __cplusplus
}
#endif

#endif
