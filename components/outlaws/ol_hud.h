// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What is drawn over the picture: the weapon, the bar with its cards, a line
// of text.
#pragma once
#include <stdint.h>

void ol_hud_load(void);                 // once; it stays
void ol_hud_draw(uint8_t* pixels, int sector);
int  ol_text_width(const char* text);
void ol_text(uint8_t* pixels, int x, int y, const char* text, uint8_t colour);
