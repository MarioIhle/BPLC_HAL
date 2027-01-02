/**
 * @file    test_deviceName.c
 * @brief   PC-Test des Geraetenamens: Erkennung der Zeile, Laenge, Zeichen, Loeschen.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          gcc -std=c99 -Wall -Wextra -Wconversion -I08_BPLC_deviceName
 *              test/test_native_deviceName/test_deviceName.c 08_BPLC_deviceName/deviceName.c -o test_deviceName
 */
#include "deviceName.h"

#include <stdio.h>
#include <string.h>

static int this_failCount = 0;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

static void this_testLine(void)
{
    M_CHECK(deviceName_isNameLine("#NAME"));
    M_CHECK(deviceName_isNameLine("#NAME Aggregat"));
    M_CHECK(!deviceName_isNameLine("#NAMEN Aggregat"));
    M_CHECK(!deviceName_isNameLine("#NAM"));
    M_CHECK(!deviceName_isNameLine("#VEC IN DIN11 1 1 1"));
}

static void this_testParse(void)
{
    char arrName[DEVICE_NAME_LENGTH_14] = "alt";

    M_CHECK(DEVICE_NAME_RESULT_OK == deviceName_parseLine("#NAME Aggregat", arrName));
    M_CHECK(0 == strcmp("Aggregat", arrName));
    M_CHECK(DEVICE_NAME_RESULT_OK == deviceName_parseLine("#NAME   Schrank 230V  ", arrName));
    M_CHECK(0 == strcmp("Schrank 230V", arrName));
    M_CHECK(DEVICE_NAME_RESULT_OK == deviceName_parseLine("#NAME Schaltschrank", arrName));
    M_CHECK(0 == strcmp("Schaltschrank", arrName));

    //Fehler lassen den alten Namen stehen
    M_CHECK(DEVICE_NAME_RESULT_TOO_LONG == deviceName_parseLine("#NAME Schaltschrank2", arrName));
    M_CHECK(DEVICE_NAME_RESULT_INVALID_CHAR == deviceName_parseLine("#NAME K\xC3\xBC" "che", arrName));
    M_CHECK(DEVICE_NAME_RESULT_INVALID_CHAR == deviceName_parseLine("#NAME a\tb", arrName));
    M_CHECK(0 == strcmp("Schaltschrank", arrName));

    M_CHECK(DEVICE_NAME_RESULT_OK == deviceName_parseLine("#NAME", arrName));
    M_CHECK('\0' == arrName[0]);
    M_CHECK(DEVICE_NAME_RESULT_OK == deviceName_parseLine("#NAME    ", arrName));
    M_CHECK('\0' == arrName[0]);
}

int main(void)
{
    this_testLine();
    this_testParse();
    M_CHECK(0 == strcmp("TOO_LONG", deviceName_getResultText(DEVICE_NAME_RESULT_TOO_LONG)));
    M_CHECK(0 == strcmp("?", deviceName_getResultText(DEVICE_NAME_RESULT_COUNT)));
    printf("%s\n", (0 == this_failCount) ? "deviceName: alle Tests OK" : "deviceName: FEHLER");
    return this_failCount;
}
