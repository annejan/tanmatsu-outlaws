// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the player meets, in four files: ol_app.cpp runs the game, ol_player.cpp
// keeps the settings and the savegames, ol_menus.cpp has the game's own menus,
// ol_plain_menus.cpp those for a card without their pictures.
#pragma once
#include <stdint.h>
#include <string>

#include "ol_save.h"

// NEW_STORY: the campaign from its start, with the films. NEW_GAME: one level.
enum Next { GO_ON, START_MENU, NEW_STORY, NEW_GAME, LOAD, AGAIN, NEXT_LEVEL, LEAVE };

// ---- ol_player.cpp ---------------------------------------------------------

struct Size { int w, h; float aspect; const char* name; };
extern const Size s_sizes[];
extern const int s_size_count;
extern const char* const s_hard_names[3];  // the game's own words
extern const uint32_t s_hard_bits[3];

// Kept in outlaws.cfg. The volume of all is ol_volume().
struct Settings {
	int size = 0, hard = 1, level = 0;
	int music = 50, effects = 100, taunts = 100, movie = 80;  // percent
	bool speed = true, films = true, subtitles = true;
};
extern Settings s_set;
void settings_load(void);
void settings_save(void);
void settings_use(void);  // the volumes, after a change
void set_size(void);      // of the picture

const int SAVES = 9;      // save0 is written by the game itself, the others by the player
std::string save_path(int n);
extern std::string s_load;  // what LOAD loads
struct Saves {
	OlSaveInfo info[SAVES] = {};
	OlSaveKind kind[SAVES];
	std::string text[SAVES];   // level, difficulty, minutes
	std::string brief[SAVES];  // level, minutes
	int newest = -1;
	uint32_t number = 0;       // for the next one
	Saves();
	int place(void) const;     // for a new one: the first free place, or the oldest
};
bool can_save(void);
bool save_to(int place, uint32_t number);  // with a picture
void save_by_itself(void);                 // so that "continue" goes on from here

// ---- The menus: ol_menus.cpp, and with "plain_" before it ol_plain_menus.cpp --

void message(const char* head, const char* text);
void wait_page(const char* what, bool loading);  // or saving
Next pause_menu(void);
Next start_menu(void);
void plain_message(const char* head, const char* text);
void plain_wait_page(const char* what, const char* note);
Next plain_pause_menu(void);
Next plain_start_menu(void);

// ---- ol_films.cpp ----------------------------------------------------------

// Plays /outlaws/films/<name>.avi until its end or until the player has seen
// enough. A film that is not there or not whole: nothing, at once.
void film_show(const std::string& name);
