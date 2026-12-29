// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The player's body: walking, falling, swimming, and the hand on a door.
#pragma once
#include <stdint.h>

struct OlObject;
struct OlInput { float forward, side; bool run, jump, crouch; };  // forward and side: -1 to 1
struct OlBody {
	float x, y, z;               // y: the feet
	float vx, vy, vz;
	float yaw, pitch;            // degrees
	float radius, height, eye;   // eye: above the feet
	float step_left;             // how far the eye is behind after a step up or down
	int sector;
	bool on_ground, crouched;
};
extern OlBody ol_player;

// Somebody else who walks: not over a FENCE, not into water, not down a drop.
struct OlWalker {
	float x, y, z, vy;
	int sector;
	float radius, height, step;
	const OlObject* self;
	bool on_ground;
};
float ol_walk(OlWalker& w, float dx, float dz, float max_drop);  // how much of the way it got, 0 to 1
void ol_fall(OlWalker& w, float seconds);

void ol_move_start(void);        // at the level's PLAYER object
void ol_move_tick(const OlInput& in, float seconds);
bool ol_move_use(void);          // true: something answered
// Does a wall, a floor or a ceiling go through the player? With `push` the
// player first steps out of its way.
bool ol_move_blocked(bool push);
// Where the eye is, and the sector that it is in (above the water, or below).
void ol_move_eye(float* x, float* y, float* z, int* sector);
