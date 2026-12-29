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
// After ol_level_load().
void ol_render_level(void);
void ol_render(uint8_t* pixels, const OlCamera& camera);
const uint8_t* ol_render_palette(int sector);  // 256 times r, g, b
extern OlRenderStats ol_render_stats;
extern OlRenderTime ol_render_time;
extern int ol_render_clear;  // fill the picture with this colour first; -1: do not
