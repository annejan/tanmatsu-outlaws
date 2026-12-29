// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game as the badge's app, the PC program and the measuring script see
// it: a level, a turn of the clock, a picture.
#pragma once
#include <stdint.h>

#include "ol_items.h"
#include "ol_move.h"
#include "ol_render.h"
#include "ol_weapon.h"

struct OlControls {
	OlInput move;
	float turn, look;  // degrees since the last tick; look up is above 0
	bool centre;       // look straight ahead again
	bool use;          // went down since the last tick
	OlTrigger hand;
	OlItemKeys item;
};

struct OlLevelName { const char* file; const char* title; };
extern const OlLevelName ol_levels[];  // the campaign, then the single missions
extern const int ol_level_count, ol_campaign_count;

// Difficulty: which objects are there, and how good the outlaws are. EVERYTHING
// is for walks and measurements: the level is empty of life.
enum OlDifficulty : uint32_t { OL_EVERYTHING = 0, OL_GOOD = 0x10000000u, OL_BAD = 0x20000000u, OL_UGLY = 0x80000000u };
bool ol_game_level(const char* name, uint32_t difficulty);
bool ol_game_again(void);         // the same level with what was in the pockets at its start
void ol_game_new(void);           // empties the pockets
enum OlGameState { OL_PLAYS, OL_DEAD, OL_DONE };
void ol_game_note(const char* text);  // a line over the picture, for now
OlGameState ol_game_state(void);  // DEAD and DONE: after the last picture of it had its time
void ol_game_free(void);
float ol_game_seconds(void);      // played since the first level
// Put the player on the floor at or below y.
void ol_game_stand(float x, float z, float yaw, float y);
void ol_game_tick(const OlControls& in, float seconds);
OlCamera ol_game_camera(void);
const uint8_t* ol_game_palette(void);  // for the picture drawn last
void ol_game_draw(uint8_t* pixels);
