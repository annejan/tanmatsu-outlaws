// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Savegames: one file each, in a format of our own.
#pragma once
#include <stdint.h>

struct OlSaveInfo {
	uint32_t number;      // the highest is the newest: the badge may not know the date
	char level[16];
	uint32_t difficulty, seconds;
	float health;
};
bool ol_save_info(const char* path, OlSaveInfo* out);    // false: there is none, or it is of no use
bool ol_save_write(const char* path, uint32_t number);   // false: it is as it was before
bool ol_save_load(const char* path);                     // false: no level is loaded
