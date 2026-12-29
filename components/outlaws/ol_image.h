// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Pictures: PCX textures, ATX (a texture with a script) and NWX sprites.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

struct OlPcx {
	int w = 0, h = 0;
	std::vector<uint8_t> px;  // rows, the top one first
	uint8_t palette[768] = {};
};
bool ol_pcx_load(const char* name, OlPcx& out);

// A picture as the renderer reads it: columns, the bottom pixel first, both
// sides a power of two. Colour 0 is see-through.
struct OlImage {
	uint8_t* px = nullptr;
	int w = 0, h = 0;            // as the level counts texels
	uint8_t log_w = 0, log_h = 0;  // as stored
	float su = 1, sv = 1;        // stored texels for one of the level's
	bool holes = false;          // has colour 0
	bool shades = false;         // has colours 1 to 15 that let light through
};

struct OlAtxStep {
	enum Op : uint8_t { RATE, TEXTURE, STOP, GOTO, SOUND } op;
	int image;      // TEXTURE: in ol_images
	float value;    // RATE: pictures a second; GOTO: the step
	std::string name;
};
struct OlTexture {
	std::string name;
	int image = -1;              // the picture now
	std::vector<OlAtxStep> steps;  // empty: a plain picture
	int step = 0;
	float rate = 10, wait = 0;
	bool stopped = false;
	bool own = false;            // the copy of one wall
	bool placeholder = false;    // DEFAULT: never drawn
};
extern std::vector<OlImage> ol_images;
extern std::vector<OlTexture> ol_textures;
int  ol_texture_load(const char* name);  // -1: none
void ol_textures_free(void);
void ol_textures_tick(float seconds);
// A wall's own texture, that waits at a STOP, goes on (or goes to a step).
// It becomes a copy when others use it too. False: this one never waits.
bool ol_texture_step(int& texture, int to);

struct OlCell { int w, h; uint32_t flags; uint32_t data, size; };
struct OlFrame { int cell, x, y; uint32_t flags; };
// A command in an animation, that comes after `at` pictures were shown.
struct OlChorStep { int at; int op, value; };
enum OlChorOp { CHOR_END = -1, CHOR_LOOP = -2, CHOR_SOUND = -3, CHOR_GOTO = -4, CHOR_EVENT = -5, CHOR_GONE = -8 };
struct OlChor {
	float fps; int dirs, frames; uint32_t grid;
	int length;                      // pictures of one side
	bool loops;
	std::vector<OlChorStep> steps;   // without END and LOOP
	float seconds(void) const { return length / (fps > 0 ? fps : 1); }
};
struct OlSprite {
	std::string name;
	uint8_t* data = nullptr;
	size_t size = 0;
	bool kept = false;           // stays when the level goes
	std::vector<OlCell> cells;
	std::vector<OlFrame> frames;
	std::vector<OlChor> chors;
	// The frame of an animation after `seconds`, seen from one of `dirs` sides.
	// With `hold` one that does not loop stays at its last picture.
	int frame(int chor, int dir, float seconds, bool hold = false) const;
	// One column, the bottom pixel first.
	void column(const OlCell& c, int x, uint8_t* out) const;
	// One row from the left, 0 is the top one. Only for a cell of rows (flag 2).
	void row(const OlCell& c, int y, uint8_t* out) const;
};
// The next command of an animation that is due after `seconds`; `cursor` starts
// at 0 and counts on, also through the rounds of one that loops.
bool ol_chor_step(const OlChor& c, float seconds, int& cursor, OlChorStep& out);
OlSprite* ol_sprite_load(const char* name);
// A plain picture in the place of a 3D model: w times h, the bottom row first.
OlSprite* ol_sprite_make(const char* name, int w, int h, const uint8_t* pixels);
void ol_sprites_free(bool all);  // or only those that are not kept
size_t ol_images_bytes(void);
size_t ol_sprites_bytes(void);
