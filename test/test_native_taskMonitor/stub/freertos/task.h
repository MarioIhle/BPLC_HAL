/** @file task.h  @brief PC-Ersatz fuer den PC-Test des taskMonitor */
#ifndef STUB_TASK_H
#define STUB_TASK_H
#include "freertos/FreeRTOS.h"
typedef void* TaskHandle_t;
TaskHandle_t    xTaskGetCurrentTaskHandle(void);
BaseType_t      xTaskGetAffinity(TaskHandle_t TASK);
UBaseType_t     uxTaskPriorityGet(TaskHandle_t TASK);
UBaseType_t     uxTaskGetStackHighWaterMark(TaskHandle_t TASK);
#endif
