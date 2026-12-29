// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>

struct OlCamera { float x, y, z, yaw, pitch; int sector; };  // degrees; pitch up is above 0
struct OlRenderStats { int sectors, segments, windows, sprites, depth; };

void ol_render_size(int width, int height);
// After ol_level_load().
void ol_render_level(void);
void ol_render(uint8_t* pixels, const OlCamera& camera);
const uint8_t* ol_render_palette(int sector);  // 256 times r, g, b
extern OlRenderStats ol_render_stats;
extern int ol_render_clear;  // fill the picture with this colour first; -1: do not
