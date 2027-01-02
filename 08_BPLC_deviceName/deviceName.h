/**
 * @file    deviceName.h
 * @brief   Prueft den Geraetenamen vom Host: "#NAME <Text>", ohne Text wird der Name geloescht.
 *
 *          Erlaubt sind druckbare ASCII-Zeichen. Die Laenge passt in die Kopfzeile des Onboard-Displays.
 */
#ifndef DEVICE_NAME_H
#define DEVICE_NAME_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DEVICE_NAME_LENGTH_14       14u         ///< Inklusive Endezeichen
#define DEVICE_NAME_LINE_PREFIX     "#NAME"

typedef enum
{
    DEVICE_NAME_RESULT_OK,
    DEVICE_NAME_RESULT_TOO_LONG,
    DEVICE_NAME_RESULT_INVALID_CHAR,
    DEVICE_NAME_RESULT_FLASH_FAILED,    ///< Setzt nur der Aufrufer beim Speichern
    DEVICE_NAME_RESULT_COUNT,
} eDeviceNameResult_t;

/**
 * @brief  Prueft, ob eine Host-Zeile den Geraetenamen setzt.
 * @param  CP_LINE  Zeile ohne Zeilenende.
 * @return TRUE fuer "#NAME" und "#NAME <Text>".
 */
bool deviceName_isNameLine(const char* const CP_LINE);

/**
 * @brief  Liest den Namen aus einer Host-Zeile. Leerzeichen am Anfang und Ende entfallen.
 * @param  CP_LINE  Zeile, fuer die deviceName_isNameLine() gilt.
 * @param  cp_name  Ziel mit DEVICE_NAME_LENGTH_14 Zeichen, nur bei DEVICE_NAME_RESULT_OK gueltig.
 * @return Ergebnis der Pruefung.
 */
eDeviceNameResult_t deviceName_parseLine(const char* const CP_LINE, volatile char* const cp_name);

/**
 * @brief  Liefert den Text eines Ergebnisses fuer die Antwort an den Host.
 * @param  RESULT  Ergebnis.
 * @return Text ohne Leerzeichen.
 */
const char* deviceName_getResultText(const eDeviceNameResult_t RESULT);

#ifdef __cplusplus
}
#endif

#endif
