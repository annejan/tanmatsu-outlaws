// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game as the badge's app, the PC program and the measuring script see
// it: a level, a turn of the clock, a picture.
#pragma once
#include <stdint.h>

#include "ol_move.h"
#include "ol_render.h"

struct OlControls {
	OlInput move;
	float turn, look;  // degrees since the last tick; look up is above 0
	bool centre;       // look straight ahead again
	bool use;          // went down since the last tick
};

struct OlLevelName { const char* file; const char* title; };
extern const OlLevelName ol_levels[];  // the campaign, then the single missions
extern const int ol_level_count, ol_campaign_count;

bool ol_game_level(const char* name, uint32_t difficulty);
void ol_game_free(void);
// Put the player on the floor at or below y.
void ol_game_stand(float x, float z, float yaw, float y);
void ol_game_tick(const OlControls& in, float seconds);
OlCamera ol_game_camera(void);
const uint8_t* ol_game_palette(void);  // for the picture drawn last
void ol_game_draw(uint8_t* pixels);
