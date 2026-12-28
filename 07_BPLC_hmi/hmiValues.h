/**
 * @file    hmiValues.h
 * @brief   Projektwerte fuer die Seite "Werte" des Onboard-HMI.
 *
 *          Die Applikation schreibt aus loop(), das HMI liest aus dem bplcTask. Texte werden kopiert.
 *          Ohne Auffrischung innerhalb von HMI_VALUE_MAX_AGE_MS_10000 gilt ein Wert als veraltet und wird
 *          als HMI_VALUE_INVALID_TEXT ausgegeben.
 */
#ifndef HMI_VALUES_H
#define HMI_VALUES_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define HMI_VALUE_SLOT_COUNT_8          8u
#define HMI_VALUE_NAME_LENGTH_13        13u     ///< Inklusive Endezeichen
#define HMI_VALUE_TEXT_LENGTH_13        13u     ///< Inklusive Endezeichen
#define HMI_VALUE_DECIMALS_MAX_3        3u
#define HMI_VALUE_MAX_AGE_MS_10000      10000u
#define HMI_VALUE_INVALID_TEXT          "---"

/** Eine Zeile der Werteseite */
typedef struct
{
    char arrName[HMI_VALUE_NAME_LENGTH_13];
    char arrText[HMI_VALUE_TEXT_LENGTH_13];
} sHmiValueRow_t;

/**
 * @brief  Setzt einen Zahlenwert mit Einheit.
 * @param  SLOT      Platz 0..7, bestimmt die Reihenfolge. Andere Plaetze werden ignoriert.
 * @param  CP_NAME   Name, laengere Texte werden gekuerzt.
 * @param  VALUE     Wert, NAN und unendlich werden als ungueltig angezeigt.
 * @param  DECIMALS  Nachkommastellen, hoechstens 3.
 * @param  CP_UNIT   Einheit, leer oder NULL ohne Einheit.
 * @param  NOW_MS    Aktuelle Zeit.
 */
void hmiValues_setValue(const uint8_t SLOT, const char* const CP_NAME, const float VALUE, const uint8_t DECIMALS, const char* const CP_UNIT, const uint32_t NOW_MS);

/**
 * @brief  Setzt einen Text.
 * @param  SLOT     Platz 0..7, bestimmt die Reihenfolge. Andere Plaetze werden ignoriert.
 * @param  CP_NAME  Name, laengere Texte werden gekuerzt.
 * @param  CP_TEXT  Text, laengere Texte werden gekuerzt.
 * @param  NOW_MS   Aktuelle Zeit.
 */
void hmiValues_setText(const uint8_t SLOT, const char* const CP_NAME, const char* const CP_TEXT, const uint32_t NOW_MS);

/**
 * @brief  Liefert die Anzahl belegter Plaetze.
 * @return 0, solange das Projekt keine Werte setzt.
 */
uint8_t hmiValues_getCount(void);

/**
 * @brief  Liest eine Zeile, unbelegte Plaetze werden uebersprungen.
 * @param  ROW     Zeile ab 0.
 * @param  NOW_MS  Aktuelle Zeit fuer die Alterspruefung.
 * @param  cp_row  Ergebnis, leer wenn es die Zeile nicht gibt.
 * @return TRUE, wenn es die Zeile gibt.
 */
bool hmiValues_getRow(const uint8_t ROW, const uint32_t NOW_MS, volatile sHmiValueRow_t* const cp_row);

#ifdef __cplusplus
}
#endif

#endif
