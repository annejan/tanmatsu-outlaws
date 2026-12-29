// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "freertos/FreeRTOS.h"
typedef void* TaskHandle_t;
#ifdef __cplusplus
extern "C" {
#endif
BaseType_t   xTaskCreatePinnedToCore(void (*run)(void*), const char* name, int stack, void* arg, int priority, TaskHandle_t* out, int core);
void         vTaskDelete(TaskHandle_t task);
void         vTaskDelay(TickType_t ticks);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
#ifdef __cplusplus
}
#endif
