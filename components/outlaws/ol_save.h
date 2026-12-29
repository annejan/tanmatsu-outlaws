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
// A picture for the menu, 8-bit with its own colours. It stands behind the
// state, where 0.1.0 does not look: both versions read each other's games.
enum { OL_SAVE_W = 282, OL_SAVE_H = 214 };
struct OlSavePicture { uint8_t rgb[768], px[OL_SAVE_W * OL_SAVE_H]; };
bool ol_save_write(const char* path, uint32_t number, const OlSavePicture* picture = nullptr);  // false: it is as it was before
bool ol_save_picture(const char* path, OlSavePicture* out);  // false: there is none
bool ol_save_load(const char* path);                     // false: no level is loaded
