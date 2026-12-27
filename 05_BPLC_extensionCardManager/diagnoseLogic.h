/**
 * @file    diagnoseLogic.h
 * @brief   Logik des Diagnosemodus: Steuerzeilen vom Host zerlegen und Kartennamen vergleichen.
 *
 *          Reines Logikmodul ohne Hardwarezugriff, dadurch auf dem PC testbar.
 *          Zeilenformat vom Host (nur im Diagnosemodus wirksam):
 *          - "#DIAG OUT <Karte> <Adr> <Kanal> <Wert> [<Wert2>]"
 *            Wert: Ausgang 0..255, Servo in Grad, Motor Geschwindigkeit 0..255.
 *            Wert2: nur Motor, Richtung (e_MOVEMENT_t).
 *          Karte: Name wie in "#EC"/"#IO", mit oder ohne Revision, z. B. "REL11revA" oder "REL11".
 *          Adresse und Kanal beginnen bei 1.
 */
#ifndef DIAGNOSE_LOGIC_H
#define DIAGNOSE_LOGIC_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DIAGNOSE_CARD_NAME_LENGTH_16    16u     ///< Laengster Kartenname inklusive Endezeichen
#define DIAGNOSE_ADDRESS_MAX_8          8u      ///< Hoechste Kartenadresse
#define DIAGNOSE_CHANNEL_MAX_8          8u      ///< Hoechster Kanal
#define DIAGNOSE_VALUE_MAX_65535        65535u  ///< Obergrenze Wert, die Karte prueft enger
#define DIAGNOSE_VALUE2_MAX_255         255u    ///< Obergrenze Zusatzwert

/** Art einer Steuerzeile */
typedef enum
{
    DIAGNOSE_COMMAND_INVALID,       ///< Zeile nicht verstanden
    DIAGNOSE_COMMAND_WRITE_OUTPUT,  ///< Ausgang schreiben
} eDiagnoseCommand_t;

/** Ergebnis beim Schreiben eines Ausgangs, Reihenfolge wie arrWriteResultNames */
typedef enum
{
    DIAGNOSE_WRITE_OK,
    DIAGNOSE_WRITE_NOT_IN_DIAGNOSE,     ///< Geraet nicht im Diagnosemodus
    DIAGNOSE_WRITE_INVALID_LINE,        ///< Zeile nicht verstanden
    DIAGNOSE_WRITE_CARD_NOT_FOUND,      ///< Karte mit dieser Adresse nicht angelegt
    DIAGNOSE_WRITE_CHANNEL_FREE,        ///< Kanal ohne IO-Objekt
    DIAGNOSE_WRITE_NOT_AN_OUTPUT,       ///< Kanal ist ein Eingang
    DIAGNOSE_WRITE_READ_ONLY,           ///< Kanal gehoert der BPLC (MCU11)
    DIAGNOSE_WRITE_VALUE_OUT_OF_RANGE,  ///< Wert passt nicht zum IO-Typ
    DIAGNOSE_WRITE_RESULT_COUNT,
} eDiagnoseWriteResult_t;

/** Zerlegte Steuerzeile */
typedef struct
{
    eDiagnoseCommand_t  command;
    char                arrCardName[DIAGNOSE_CARD_NAME_LENGTH_16];
    uint8_t             address;    ///< 1..DIAGNOSE_ADDRESS_MAX_8
    uint8_t             channel;    ///< 1..DIAGNOSE_CHANNEL_MAX_8
    uint16_t            value;
    uint8_t             value2;
    bool                hasValue2;
} sDiagnoseCommand_t;

/**
 * @brief  Zerlegt eine Steuerzeile "#DIAG ...". Ungueltige Zeilen liefern DIAGNOSE_COMMAND_INVALID.
 * @param  CP_LINE      Zeile ohne Zeilenende.
 * @param  cp_command   Ergebnis der Auswertung.
 */
void diagnoseLogic_parseLine(const char* const CP_LINE, volatile sDiagnoseCommand_t* const cp_command);

/**
 * @brief  Prueft, ob ein angegebener Kartenname zu einer Karte passt. Die Revision darf fehlen.
 * @param  CP_GIVEN_NAME  Name aus der Steuerzeile, z. B. "REL11" oder "REL11revA".
 * @param  CP_CARD_NAME   Name der Karte, z. B. "REL11revA".
 * @return TRUE bei gleichem Namen oder gleichem Namen ohne Revision.
 */
bool diagnoseLogic_isCardNameMatch(const char* const CP_GIVEN_NAME, const char* const CP_CARD_NAME);

/**
 * @brief  Liefert den Text eines Schreibergebnisses fuer die Antwort an den Host.
 * @param  RESULT  Ergebnis.
 * @return Text, "?" bei ungueltigem Wert.
 */
const char* diagnoseLogic_getWriteResultName(const eDiagnoseWriteResult_t RESULT);

#ifdef __cplusplus
}
#endif

#endif
