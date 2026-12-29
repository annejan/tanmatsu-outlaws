// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Savegames: one file each, in a format of our own. Players' games from 0.1.0
// on count. When the state of a module changes, VERSION in ol_save.cpp goes
// up, and either the module reads the older one too (OlState::version) or
// OLDEST goes up with it: then the menu says that a game is of another version.
#pragma once
#include <stdint.h>

struct OlSaveInfo {
	uint32_t number;      // the highest is the newest: the badge may not know the date
	char level[16];
	uint32_t difficulty, seconds;
	float health;
};
enum OlSaveKind { OL_SAVE_NONE, OL_SAVE_OTHER, OL_SAVE_GOOD };  // OTHER: a file that this version cannot read
OlSaveKind ol_save_info(const char* path, OlSaveInfo* out);     // of the head alone; *out only for a GOOD one
bool ol_save_write(const char* path, uint32_t number);   // false: it is as it was before
bool ol_save_load(const char* path);                     // false: no level is loaded
