/**
 * @file    test_diagnose.c
 * @brief   PC-Test der Diagnoselogik: Steuerzeilen, Grenzen, Kartennamen, Ergebnistexte.
 *
 *          Bauen und starten aus dem Repo-Verzeichnis:
 *          gcc -std=c99 -Wall -Wextra -Wconversion -I05_BPLC_extensionCardManager
 *              test/test_native_diagnose/test_diagnose.c 05_BPLC_extensionCardManager/diagnoseLogic.c -o test_diagnose
 */
#include "diagnoseLogic.h"

#include <stdio.h>
#include <string.h>

static int this_failCount = 0;

#define M_CHECK(COND) \
    do { if(!(COND)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #COND); this_failCount++; } } while(0)

static sDiagnoseCommand_t this_command;

/** Wertet eine Zeile aus und liefert die Befehlsart */
static eDiagnoseCommand_t this_parse(const char* const CP_LINE)
{
    diagnoseLogic_parseLine(CP_LINE, &this_command);
    return this_command.command;
}

static void this_testValidLines(void)
{
    M_CHECK(DIAGNOSE_COMMAND_WRITE_OUTPUT == this_parse("#DIAG OUT REL11revA 1 3 255"));
    M_CHECK(0 == strcmp("REL11revA", this_command.arrCardName));
    M_CHECK(1u == this_command.address);
    M_CHECK(3u == this_command.channel);
    M_CHECK(255u == this_command.value);
    M_CHECK(!this_command.hasValue2);

    M_CHECK(DIAGNOSE_COMMAND_WRITE_OUTPUT == this_parse("#DIAG OUT MOT11 2 1 200 2"));
    M_CHECK(200u == this_command.value);
    M_CHECK(this_command.hasValue2);
    M_CHECK(2u == this_command.value2);

    M_CHECK(DIAGNOSE_COMMAND_WRITE_OUTPUT == this_parse("#DIAG OUT DO11 8 8 0\r"));
    M_CHECK(DIAGNOSE_COMMAND_WRITE_OUTPUT == this_parse("#DIAG OUT PPO11revA 1 1 65535  "));
}

static void this_testInvalidLines(void)
{
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse(NULL));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse(""));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#VEC OUT REL11 1 1 1"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG IN REL11 1 1 1"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 1 1"));
    //Grenzen von Adresse und Kanal
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 0 1 1"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 9 1 1"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 1 0 1"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 1 9 1"));
    //Wertebereich
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 1 1 65536"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT MOT11 1 1 10 256"));
    //Kein stilles Abschneiden von Nachkommastellen oder Zusatztext
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 1 1 1.5"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 1 1 1 2 3"));
    M_CHECK(DIAGNOSE_COMMAND_INVALID == this_parse("#DIAG OUT REL11 1 1 1 x"));
    //Ungueltige Zeile hinterlaesst keinen alten Namen
    M_CHECK('\0' == this_command.arrCardName[0]);
    //Ohne Ergebnisspeicher kein Absturz
    diagnoseLogic_parseLine("#DIAG OUT REL11 1 1 1", NULL);
}

static void this_testCardNames(void)
{
    M_CHECK(diagnoseLogic_isCardNameMatch("REL11revA", "REL11revA"));
    M_CHECK(diagnoseLogic_isCardNameMatch("REL11", "REL11revA"));
    M_CHECK(diagnoseLogic_isCardNameMatch("MCU11revC", "MCU11revC"));
    M_CHECK(!diagnoseLogic_isCardNameMatch("REL1", "REL11revA"));
    M_CHECK(!diagnoseLogic_isCardNameMatch("REL11revB", "REL11revA"));
    M_CHECK(!diagnoseLogic_isCardNameMatch("DO11", "DIN11revA"));
    M_CHECK(!diagnoseLogic_isCardNameMatch("", "REL11revA"));
    M_CHECK(!diagnoseLogic_isCardNameMatch(NULL, "REL11revA"));
    M_CHECK(!diagnoseLogic_isCardNameMatch("REL11", NULL));
}

static void this_testResultNames(void)
{
    M_CHECK(0 == strcmp("OK", diagnoseLogic_getWriteResultName(DIAGNOSE_WRITE_OK)));
    M_CHECK(0 == strcmp("NOT_IN_DIAGNOSE", diagnoseLogic_getWriteResultName(DIAGNOSE_WRITE_NOT_IN_DIAGNOSE)));
    M_CHECK(0 == strcmp("VALUE_OUT_OF_RANGE", diagnoseLogic_getWriteResultName(DIAGNOSE_WRITE_VALUE_OUT_OF_RANGE)));
    M_CHECK(0 == strcmp("?", diagnoseLogic_getWriteResultName(DIAGNOSE_WRITE_RESULT_COUNT)));
}

int main(void)
{
    this_testValidLines();
    this_testInvalidLines();
    this_testCardNames();
    this_testResultNames();

    if(0 == this_failCount)
    {
        printf("OK\n");
    }
    else
    {
        printf("%d Fehler\n", this_failCount);
    }
    return this_failCount;
}
