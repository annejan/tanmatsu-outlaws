// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stddef.h>
#include "freertos/FreeRTOS.h"
typedef struct queue* QueueHandle_t;
#ifdef __cplusplus
extern "C" {
#endif
QueueHandle_t xQueueCreate(int count, size_t size);
BaseType_t    xQueueReceive(QueueHandle_t queue, void* out, TickType_t wait);
BaseType_t    xQueueSend(QueueHandle_t queue, const void* item, TickType_t wait);
void          xQueueReset(QueueHandle_t queue);
#ifdef __cplusplus
}
#endif
