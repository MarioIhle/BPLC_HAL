/**
 * @file    oledTiles.h
 * @brief   Kachelvergleich fuer das OLED: findet die Bildteile, die sich gegenueber der Anzeige geaendert haben.
 *
 *          Eine Kachel ist 8 x 8 Pixel gross und belegt im Bildspeicher des SSD1306 acht aufeinanderfolgende Bytes.
 *          So wird je I2C-Transfer nur wenig gesendet und der Bus bleibt fuer die Erweiterungskarten frei.
 */
#ifndef OLED_TILES_H
#define OLED_TILES_H

//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define OLED_TILE_BYTES_8           8u      ///< Bytes je Kachel, zugleich Breite in Pixeln
#define OLED_TILES_PER_PAGE_16      16u     ///< Kacheln je Bildzeile von 8 Pixeln Hoehe
#define OLED_TILE_PAGE_COUNT_8      8u
#define OLED_TILE_COUNT_128         (OLED_TILES_PER_PAGE_16 * OLED_TILE_PAGE_COUNT_8)
#define OLED_FRAME_BYTES_1024       (OLED_TILE_COUNT_128 * OLED_TILE_BYTES_8)
#define OLED_TILE_NONE              0xFFu   ///< Keine geaenderte Kachel

/** Stand der Anzeige */
typedef struct
{
    uint8_t arrShown[OLED_FRAME_BYTES_1024];    ///< Zuletzt gesendeter Bildinhalt
    bool    arrIsKnown[OLED_TILE_COUNT_128];    ///< FALSE: Inhalt der Anzeige unbekannt, Kachel muss gesendet werden
} sOledTiles_t;

/**
 * @brief  Verwirft den bekannten Stand, danach gelten alle Kacheln als geaendert.
 * @param  cp_tiles  Stand der Anzeige.
 */
void oledTiles_invalidate(volatile sOledTiles_t* const cp_tiles);

/**
 * @brief  Sucht die naechste geaenderte Kachel, ab START_TILE reihum ueber das ganze Bild.
 * @param  CP_TILES    Stand der Anzeige.
 * @param  CP_FRAME    Neues Bild, OLED_FRAME_BYTES_1024 Bytes.
 * @param  START_TILE  Kachel, bei der die Suche beginnt.
 * @return Kachel 0..127 oder OLED_TILE_NONE.
 */
uint8_t oledTiles_findChanged(const sOledTiles_t* const CP_TILES, const uint8_t* const CP_FRAME, const uint8_t START_TILE);

/**
 * @brief  Uebernimmt eine erfolgreich gesendete Kachel in den Stand der Anzeige.
 * @param  cp_tiles  Stand der Anzeige.
 * @param  CP_FRAME  Gesendetes Bild.
 * @param  TILE      Kachel 0..127.
 */
void oledTiles_markShown(volatile sOledTiles_t* const cp_tiles, const uint8_t* const CP_FRAME, const uint8_t TILE);

#ifdef __cplusplus
}
#endif

#endif
