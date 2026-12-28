/**
 * @file    oledTiles.c
 * @brief   Kachelvergleich fuer das OLED, siehe oledTiles.h.
 */
//---------------------------------------------------------------------------------------
// A - oeffentlicher Bereich
//---------------------------------------------------------------------------------------
#include "oledTiles.h"

#include <string.h>

//---------------------------------------------------------------------------------------
// C - Implementierung oeffentlicher Bereich
//---------------------------------------------------------------------------------------
void oledTiles_invalidate(volatile sOledTiles_t* const cp_tiles)
{
    for(uint8_t tileIndex = 0; tileIndex < OLED_TILE_COUNT_128; tileIndex++)
    {
        cp_tiles->arrIsKnown[tileIndex] = false;
    }
}

uint8_t oledTiles_findChanged(const sOledTiles_t* const CP_TILES, const uint8_t* const CP_FRAME, const uint8_t START_TILE)
{
    uint8_t changedTile  = OLED_TILE_NONE;
    uint8_t checkedCount = 0;

    while((OLED_TILE_COUNT_128 > checkedCount) && (OLED_TILE_NONE == changedTile))
    {
        const uint8_t   TILE        = (uint8_t)((START_TILE + checkedCount) % OLED_TILE_COUNT_128);
        const uint16_t  BYTE_OFFSET = (uint16_t)(TILE * OLED_TILE_BYTES_8);
        const bool      IS_EQUAL    = (0 == memcmp(&CP_TILES->arrShown[BYTE_OFFSET], &CP_FRAME[BYTE_OFFSET], OLED_TILE_BYTES_8));

        if((!CP_TILES->arrIsKnown[TILE]) || (!IS_EQUAL))
        {
            changedTile = TILE;
        }
        else
        {
            //Kachel steht schon so auf der Anzeige
        }
        checkedCount++;
    }
    return changedTile;
}

void oledTiles_markShown(volatile sOledTiles_t* const cp_tiles, const uint8_t* const CP_FRAME, const uint8_t TILE)
{
    const bool IS_TILE_VALID = (OLED_TILE_COUNT_128 > TILE);
    if(IS_TILE_VALID)
    {
        const uint16_t BYTE_OFFSET = (uint16_t)(TILE * OLED_TILE_BYTES_8);
        for(uint8_t byteIndex = 0; byteIndex < OLED_TILE_BYTES_8; byteIndex++)
        {
            cp_tiles->arrShown[BYTE_OFFSET + byteIndex] = CP_FRAME[BYTE_OFFSET + byteIndex];
        }
        cp_tiles->arrIsKnown[TILE] = true;
    }
    else
    {
        //Keine Kachel
    }
}
