// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
#define ESP_ERR_NOT_SUPPORTED 0x106
#ifdef __cplusplus
extern "C" {
#endif
const char* esp_err_to_name(esp_err_t err);
#ifdef __cplusplus
}
#endif
