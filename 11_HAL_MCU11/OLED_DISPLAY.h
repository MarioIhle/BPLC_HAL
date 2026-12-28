/**
 * @file    OLED_DISPLAY.h
 * @brief   Onboard-OLED der MCU11 (SSD1306, 128 x 64, I2C 0x3C) mit eigenem Task.
 *
 *          Der Aufrufer uebergibt nur den Bildinhalt und wartet nie auf den I2C. Der Task zeichnet und sendet
 *          geaenderte 8x8-Kacheln einzeln: je Transfer hoechstens 10 Byte (ca. 0,25 ms bei 400 kHz), nach jeder
 *          Kachel eine Tick-Periode Pause. So bleiben I2C und Kern 1 fuer Erweiterungskarten und RS485 frei.
 */
#ifndef OLED_DISPLAY_h
#define OLED_DISPLAY_h

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "Arduino.h"

#define OLED_LINE_CHARS_21          21      ///< Zeichen je Zeile
#define OLED_ROW_COUNT_4            4       ///< Zeilen unter der Kopfzeile
#define OLED_TITLE_LENGTH_14        14      ///< Inklusive Endezeichen
#define OLED_INFO_LENGTH_10         10      ///< Inklusive Endezeichen
#define OLED_HEADLINE_LENGTH_11     11      ///< Inklusive Endezeichen, doppelte Schriftgroesse
#define OLED_ROW_LEFT_LENGTH_22     22      ///< Inklusive Endezeichen
#define OLED_ROW_RIGHT_LENGTH_14    14      ///< Inklusive Endezeichen
#define OLED_ROW_NONE               0xFF    ///< Keine Zeile hervorgehoben

/** Eine Zeile, der rechte Text hat Vorrang und kuerzt bei Bedarf den linken */
typedef struct
{
    char arrLeft[OLED_ROW_LEFT_LENGTH_22];
    char arrRight[OLED_ROW_RIGHT_LENGTH_14];
} sOledRow_t;

/** Vollstaendiger Bildinhalt, vor dem Fuellen mit memset loeschen */
typedef struct
{
    char        arrTitle[OLED_TITLE_LENGTH_14];
    char        arrInfo[OLED_INFO_LENGTH_10];           ///< Rechts in der Kopfzeile
    char        arrHeadline[OLED_HEADLINE_LENGTH_11];   ///< Grosse Schrift anstelle der Zeilen 0 und 1, leer = aus
    sOledRow_t  arrRows[OLED_ROW_COUNT_4];
    uint8_t     selectedRow;                            ///< Hervorgehobene Zeile, 0 bei grosser Schrift, sonst OLED_ROW_NONE
    bool        isEditing;                              ///< In der hervorgehobenen Zeile nur den Wert markieren
    uint8_t     firstListRow;                           ///< Oberste sichtbare Zeile einer Liste, fuer den Scrollbalken
    uint8_t     listRowCount;                           ///< Zeilen der ganzen Liste, Scrollbalken ab mehr als OLED_ROW_COUNT_4
    uint8_t     pageIndex;                              ///< Aktuelle Seite in der Punktleiste
    uint8_t     pageCount;                              ///< 0 = keine Punktleiste
    bool        isDisplayOn;
} sOledScreen_t;

/**
 * @brief  Sucht das Display, initialisiert es und legt den Display-Task an.
 * @return TRUE, wenn ein Display gefunden wurde.
 */
bool oledDisplay_begin();

/**
 * @brief  Uebergibt den Bildinhalt an den Display-Task, blockiert nicht.
 * @param  CP_SCREEN  Bildinhalt, wird kopiert.
 */
void oledDisplay_show(const sOledScreen_t* const CP_SCREEN);

#endif
