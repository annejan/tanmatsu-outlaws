// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The level's script (INF): doors, lifts, switches, scrolling textures.
#pragma once
#include <stdint.h>

enum OlInfEvent : uint32_t {
	EV_CROSS_FRONT = 1, EV_CROSS_BACK = 2, EV_ENTER = 4, EV_LEAVE = 8, EV_NUDGE_FRONT = 16, EV_NUDGE_BACK = 32,
	EV_EXPLOSION = 64, EV_SHOOT = 256, EV_LAND = 512,
	EV_OBJECT = 16384,  // from the animation of a thing in the sector
};

// What the script asks of the game. Any may be null.
struct OlInfHost {
	bool (*has_item)(int id);
	void (*use_item)(int id);             // it stays in the lock
	void (*user_message)(int number);     // a line of LOCAL.MSG
	void (*level_event)(const char* what);  // END_LEVEL, SPAWN_LEVEL <name>, TRIGGER_MOVIE <name>
	void (*sound)(const char* wav, int sector, bool loop, bool on);
	// Is a wall or a floor in the player? With `push`: not if there is room to step aside.
	bool (*in_the_way)(bool push);
};
extern OlInfHost ol_inf_host;

struct OlInfStats { int elevators, triggers, scrolls, moving, missing; };
extern OlInfStats ol_inf_stats;

void ol_inf_load(const char* level);  // after ol_level_load()
void ol_inf_free(void);
void ol_inf_tick(float seconds);
// True: something in the level listens to it.
bool ol_inf_sector_event(int sector, uint32_t event);
bool ol_inf_wall_event(int sector, int wall, uint32_t event);
// Tells the walls that listen to it that somebody went through them.
void ol_inf_crossed(float x0, float z0, float x1, float z1);
// For tests: the n-th elevator. False: no such one.
struct OlInfInfo { const char* name; const char* kind; int sector, stop, stops; float value; bool moving, locked; };
bool ol_inf_info(int n, OlInfInfo* out);
