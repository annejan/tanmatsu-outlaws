// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game's fonts, LAF: a table from the character to a glyph, the glyphs, at
// the end their pixels. Some are of one colour, those of the menus have the
// numbers 1 (the edge) to 8 (inside) for the shades of a letter.
#pragma once
#include <stdint.h>

struct OlGlyph { const uint8_t* px; int w, h, x, y, advance; };  // x, y: from the text's place to the picture
struct OlFont {
	OlFont() = default;
	OlFont(const OlFont&) = delete;
	~OlFont();
	bool load(const char* name);   // false: not there, or not as expected
	bool ok(void) const { return data != nullptr; }
	OlGlyph glyph(char ch) const;  // px null: nothing to draw
	int width(const char* text) const;
	int height = 0;                // of a line

private:
	uint8_t* data = nullptr;
	int ascent = 0, first = 0, last = -1, glyphs = 0, pixels = 0;
};
