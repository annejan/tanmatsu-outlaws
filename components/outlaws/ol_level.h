// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// A level: sectors and walls (LVT), objects (OBT) and what they are (ITM).
// Heights go up. x and z are the plan, one unit is 8 texels of a wall.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

#include "ol_image.h"

enum OlSectorFlags : uint32_t {
	SF_SKY = 0x1, SF_SKY_FLOOR = 0x2, SF_SKY_TOP = 0x4, SF_SKY_BOTTOM = 0x8, SF_NO_WALLS = 0x10,
	SF_NO_SLIP = 0x20, SF_VEL_FLOOR_ONLY = 0x40, SF_WATER = 0x80, SF_DOOR = 0x100, SF_DOOR_REVERSE = 0x200,
	SF_HURTS_LITTLE = 0x40000, SF_HURTS = 0x80000, SF_KILLS = 0x100000, SF_FLOOR_HURTS_LITTLE = 0x200000,
	SF_FLOOR_HURTS = 0x400000, SF_FLOOR_KILLS = 0x800000, SF_SECRET = 0x2000000,
	SF_SLOPED_FLOOR = 0x40000000u, SF_SLOPED_CEILING = 0x80000000u,
};
enum OlWallFlags : uint32_t {
	WF_MID = 0x1, WF_FLIP = 0x4, WF_ANCHOR = 0x8, WF_TINT = 0x20, WF_MORPHS = 0x40, WF_SCROLL_TOP = 0x80,
	WF_SCROLL_MID = 0x100, WF_SCROLL_BOTTOM = 0x200, WF_SCROLL_SIGN = 0x400, WF_NO_PASS = 0x800,
	WF_FENCE = 0x2000, WF_SHATTER = 0x4000, WF_SHOTS_PASS = 0x8000,
};

struct OlPlane {
	float y = 0;
	int tex = -1;
	float ox = 0, oy = 0, angle = 0;
	int ref_sector = -1, ref_wall = -1;  // the hinge of a slope
	float slope = 0;                     // 4096 is 90 degrees
	bool sloped = false;
	float scroll_x = 0, scroll_z = 0;    // how far a script moved the texture's corner
	// Worked out by ol_plane_update(): height = a*x + b*z + c, texel = ...
	float a = 0, b = 0, c = 0;
	float ux = 0, uz = 0, u0 = 0, vx = 0, vz = 0, v0 = 0;
	float at(float x, float z) const { return a * x + b * z + c; }
};
struct OlPart { int tex = -1; float x = 0, y = 0; };
struct OlWall {
	uint32_t id = 0;
	int v1 = 0, v2 = 0;
	OlPart mid, top, bot, sign;
	int adjoin = -1, mirror = -1, dadjoin = -1, dmirror = -1;
	uint32_t flags = 0, flags2 = 0;
	int light = 0;
};
struct OlVertex { float x, z; };
struct OlObject;
struct OlSector {
	uint32_t id = 0;
	std::string name;
	int ambient = 31, palette = 0, cmap = 0, vadjoin = -1, layer = 0;
	float friction = 1, gravity = -60, vel_x = 0, vel_y = 0, vel_z = 0;
	uint32_t flags = 0, flags2 = 0;
	OlPlane floor, ceil;
	std::vector<OlVertex> v;
	std::vector<OlWall> w;
	std::vector<OlObject*> objects;
	float min_x = 0, max_x = 0, min_z = 0, max_z = 0;
	bool clockwise = true;
	bool has(float x, float z) const;
	int below(void) const;  // the open sector under the floor, or -1
	int above(void) const;
};

struct OlItem {
	std::string name, func, anim;
	OlSprite* sprite = nullptr;
	std::vector<std::pair<std::string, std::string>> data;
	bool kept = false;             // stays when the level goes
	float real(const char* key, float otherwise) const;
	int num(const char* key, int otherwise = 0) const { return int(real(key, float(otherwise))); }
	const char* str(const char* key) const;  // "": not there
};
struct OlObject {
	OlItem* item = nullptr;
	uint32_t id = 0;
	int sector = -1;
	float x = 0, y = 0, z = 0, yaw = 0, pitch = 0;  // degrees; yaw 0 looks along +z, 90 along +x
	uint32_t flags = 0, flags2 = 0;
	int chor = 0;
	float time = 0;
	bool hidden = false;
	int born = 0;                  // its place in the level's file, from 1; 0: made later
	bool once = false;             // its animation runs once and holds the last picture
	float radius = 0, height = 0;  // what stands in the way of a body; 0: nothing does
	bool on_difficulty(uint32_t bit) const { const uint32_t d = flags2 & 0xf0000000u; return !d || !bit || (d & bit); }
};
struct OlShade { uint8_t r, g, b, percent; char kind; };

struct OlLevel {
	std::string name, music;
	std::vector<std::string> palettes, cmaps;
	OlShade shades[16] = {};
	float parallax_x = 1024, parallax_y = 1024;
	std::vector<OlSector> s;
	std::vector<OlObject*> objects;
	OlObject* player = nullptr;
	int born = 0;                  // objects in the level's file
	uint32_t difficulty = 0;
	uint32_t edition = 0;          // from its shape and its objects: another version of the level has another
};
extern OlLevel ol_level;

bool ol_level_load(const char* name, uint32_t difficulty);
void ol_level_free(void);
OlItem* ol_item(const char* name);           // "gpistol" or "gpistol.itm"
OlItem* ol_item_keep(const char* name);      // stays when the level goes
OlItem* ol_item_of(const char* nwx);        // an item that is only a picture; it stays
bool ol_item_known(const char* name);        // is there such a file?
void ol_items_free(void);                    // the kept ones too
OlObject* ol_object_new(OlItem* item, int sector, float x, float y, float z, float yaw);
void ol_object_delete(OlObject* o);
int  ol_object_index(const OlObject* o);     // in ol_level.objects
void ol_planes_update(int sector);  // after a height, a slope or a vertex changed
void ol_bounds_update(int sector);
// The sector at a point: the highest floor at or below y. -1: outside.
int  ol_sector_at(float x, float y, float z);
void ol_object_move(OlObject* o, int sector);
