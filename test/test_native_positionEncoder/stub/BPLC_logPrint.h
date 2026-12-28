/**
 * @file    BPLC_logPrint.h
 * @brief   Leerer Log-Ersatz fuer den PC-Test, digitalInput meldet nur lange Entprellzeiten.
 */
#ifndef BPLC_LOGPRINT_STUB_H
#define BPLC_LOGPRINT_STUB_H

#include "Arduino.h"

#define __FILENAME__ __FILE__

class BPLC_logPrint
{
    public:
    void printLog(String TEXT, String FILE, const uint16_t LINE){(void)TEXT; (void)FILE; (void)LINE;}
};

#endif
