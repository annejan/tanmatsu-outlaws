// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The player's health and pockets, and what lies and stands in a level: things
// to pick up, things that break, explosions, what a shot hits.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

#include "ol_trace.h"

struct OlItem;
struct OlObject;
struct OlState;

struct OlMe {
	float health = 10, armour = 0;    // of 10, and of 150
	float badge = 0;                  // seconds left of the sheriff's star
	bool dead = false;
	float dead_for = 0;
	float red = 0, gold_flash = 0;    // for the picture: 1 just hurt, just took something
	int gold = 0, kills = 0, secrets = 0;
	std::string message;
	float message_left = 0;
	bool lamp = false;                // the lantern is lit
	bool immortal = false;            // for tests
};
extern OlMe ol_me;

// What is carried.
struct OlCarried { std::string item; int count; };
extern std::vector<OlCarried> ol_pockets;
void ol_me_state(OlState& s, OlMe& me, std::vector<OlCarried>& pockets);
int  ol_have(const char* item);
bool ol_give(const char* item, int count);     // false: nothing of it fitted
bool ol_take(const char* item, int count);
bool ol_have_use(int use_id);                  // a key, by the number that a lock asks for
void ol_take_use(int use_id);
void ol_new_game(void);                        // the marshal's first pockets

void ol_say(int number, int count = 0);        // a line of LOCAL.MSG
std::string ol_message(int number, int count = 0);  // the same, only the text; "": no such line
// place: where it hit, 0.5 to 1.5, for what the armour lets through.
void ol_hurt(float points, float place, bool past_armour);

void ol_things_load(void);                     // after ol_level_load()
void ol_things_free(void);
void ol_things_tick(float seconds);
bool ol_things_use(void);                      // the hand on a thing that turns
OlPoint ol_player_eye(void);

// One bullet or blow. True: it hit somebody.
bool ol_shoot(OlPoint from, int sector, OlPoint dir, float range, float damage, bool blow);
void ol_break_panes(const OlTrace& t);
void ol_explode(OlPoint at, int sector, bool by_enemy, const OlObject* spare);
OlObject* ol_effect(const char* nwx, OlPoint at, int sector);  // plays its picture once and is gone
void ol_effects_free(void);                    // all that ol_effect() made
void ol_drop(const char* item, OlPoint at, int sector);  // a thing to pick up
void ol_throw_stick(OlPoint from, float yaw, float pitch, bool lit, float speed = 60, bool by_enemy = false);
float ol_random(float from, float to);
int ol_random_int(int n);                      // 0 to n - 1
// The first place of a line in an upright cylinder; below 0: it goes past.
float ol_line_in_body(OlPoint from, OlPoint dir, float x, float y, float z, float radius, float height);
