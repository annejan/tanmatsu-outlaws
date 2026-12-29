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
struct OlChor { float fps; int dirs, frames; uint32_t grid; };
struct OlSprite {
	std::string name;
	uint8_t* data = nullptr;
	std::vector<OlCell> cells;
	std::vector<OlFrame> frames;
	std::vector<OlChor> chors;
	// The frame of an animation after `seconds`, seen from one of `dirs` sides.
	int frame(int chor, int dir, float seconds) const;
	// One column, the bottom pixel first.
	void column(const OlCell& c, int x, uint8_t* out) const;
};
OlSprite* ol_sprite_load(const char* name);
void ol_sprites_free(void);
size_t ol_images_bytes(void);
size_t ol_sprites_bytes(void);
