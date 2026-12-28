/** @file FreeRTOS.h  @brief PC-Ersatz fuer den PC-Test des taskMonitor */
#ifndef STUB_FREERTOS_H
#define STUB_FREERTOS_H
#include <stdint.h>
typedef int         portMUX_TYPE;
typedef int         BaseType_t;
typedef unsigned    UBaseType_t;
#define portMUX_INITIALIZER_UNLOCKED    0
#define portENTER_CRITICAL(LOCK)        ((void)(LOCK))
#define portEXIT_CRITICAL(LOCK)         ((void)(LOCK))
#endif
