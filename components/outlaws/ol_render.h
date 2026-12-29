// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>

struct OlCamera { float x, y, z, yaw, pitch; int sector; };  // degrees; pitch up is above 0
struct OlRenderStats { int sectors, segments, windows, sprites, depth; };
// Where the time of a picture goes, in ol_clock()'s units. The rest of `all`
// is the walk through the sectors.
struct OlRenderTime { uint32_t all, clip, walls, flats, sky, sprites; };

// At most 400x240. pixel_aspect: how tall a pixel is on the screen, as a part
// of its width.
void ol_render_size(int width, int height, float pixel_aspect);
void ol_render_get_size(int* width, int* height);
// After ol_level_load().
void ol_render_level(void);
void ol_render_zoom(float zoom);     // 1: as the eye sees it; after ol_render_size()
void ol_render_lamp(int flicker);    // a light at the camera, 1 (bright) to 4; below 0: none
void ol_render(uint8_t* pixels, const OlCamera& camera);
const uint8_t* ol_render_palette(int sector);  // 256 times r, g, b
// For what is drawn over the picture: the colours of a light level, 0 to 31,
// and 16 tables that lay a shade over a colour.
const uint8_t* ol_render_light(int sector, int level);
const uint8_t (*ol_render_shades(int sector))[256];
extern OlRenderStats ol_render_stats;
extern OlRenderTime ol_render_time;
extern int ol_render_clear;  // fill the picture with this colour first; -1: do not
