// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// A straight line through the level: a shot, a look.
#pragma once
#include <stdint.h>

struct OlPoint { float x, y, z; };
struct OlTrace {
	enum Kind : uint8_t { OPEN, WALL, FLOOR, CEILING, SKY } kind;
	float t;           // the distance
	OlPoint at;
	int sector, wall;  // wall: of the sector, or -1
	int panes;         // glass that a shot goes through, the first four
	struct { int sector, wall; } pane[4];
	float water;       // where it went through the surface of water, or below 0
};
// dir has length 1. A shot stops at a picture in an opening that has no hole
// for it; a look only at one that hides what is behind.
OlTrace ol_trace(OlPoint from, int sector, OlPoint dir, float range, bool shot);
bool ol_sees(OlPoint from, int sector, OlPoint to);
OlPoint ol_direction(float yaw, float pitch);  // degrees
