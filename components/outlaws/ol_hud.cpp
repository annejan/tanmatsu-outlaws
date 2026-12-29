// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game's own pictures, made for 640 by 480 and here at half that size:
// INTERFAC.NWX is the bar, its frame starts at the middle of the bottom edge,
// and so do those of the weapons.
#include "ol_hud.h"
#include "ol_files.h"
#include "ol_image.h"
#include "ol_level.h"
#include "ol_port.h"
#include "ol_render.h"
#include "ol_things.h"
#include "ol_weapon.h"

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace {

int s_w = 400, s_h = 240;
const int CARDS = 38;  // how far above the edge the cards stand: by eye, not certain
OlSprite *s_bar, *s_numbers, *s_health, *s_heart;

// LAF: a table from the character to a glyph, the glyphs, at the end their pixels.
struct Font { uint8_t* data = nullptr; int ascent = 0, first = 0, last = -1, glyphs = 0, pixels = 0; };
Font s_font;

int32_t le32(const uint8_t* p) { int32_t v; memcpy(&v, p, 4); return v; }

OlSprite* load(const char* name)
{
	OlSprite* s = ol_sprite_load(name);
	if (s) { s->kept = true; }
	return s;
}

// x and y: the place of the frame's anchor in the picture.
void draw(uint8_t* out, const OlSprite* s, int frame, float x, float y, const uint8_t* light, const uint8_t (*shades)[256])
{
	if (!s || frame < 0 || frame >= int(s->frames.size()) || s->frames[frame].cell < 0) { return; }
	const OlFrame& f = s->frames[frame];
	const OlCell& c = s->cells[f.cell];
	const float sx = s_w / 800.f, sy = s_h / 480.f;
	const float left = x + f.x * sx, top = y + f.y * sy;
	const int x0 = std::max(0, int(ceilf(left - 0.5f))), x1 = std::min(s_w, int(ceilf(left + c.w * sx - 0.5f)));
	const int y0 = std::max(0, int(ceilf(top - 0.5f))), y1 = std::min(s_h, int(ceilf(top + c.h * sy - 0.5f)));
	if (x0 >= x1 || y0 >= y1) { return; }
	static uint8_t line[2048];
	const bool rows = c.flags & 2, mirror = f.flags & 0x100;
	auto put = [&](uint8_t* p, uint8_t v) {
		if (v >= 16) { *p = light ? light[v] : v; }
		else if (v) { *p = shades[v][*p]; }
	};
	if (rows)
	{
		const uint32_t step = uint32_t(65536 / sx), from = uint32_t(std::max(0.f, (x0 + 0.5f - left) / sx) * 65536);
		for (int j = y0; j < y1; j++)
		{
			s->row(c, std::clamp(int((j + 0.5f - top) / sy), 0, c.h - 1), line);
			uint32_t u = from;
			for (int i = x0; i < x1; i++, u += step)
			{
				const int k = std::min(int(u >> 16), c.w - 1);
				put(out + j * s_w + i, line[mirror ? c.w - 1 - k : k]);
			}
		}
		return;
	}
	for (int i = x0; i < x1; i++)
	{
		const int k = std::clamp(int((i + 0.5f - left) / sx), 0, c.w - 1);
		s->column(c, mirror ? c.w - 1 - k : k, line);
		for (int j = y0; j < y1; j++) { put(out + j * s_w + i, line[c.h - 1 - std::clamp(int((j + 0.5f - top) / sy), 0, c.h - 1)]); }
	}
}

int chor_frame(const OlSprite* s, int chor) { return s && chor >= 0 && chor < int(s->chors.size()) ? s->frame(chor, 0, 0, true) : -1; }

// The cards stand behind the bar, their middle at x of the original's 640.
void cards(uint8_t* out, int value, int x, const uint8_t (*shades)[256])
{
	char text[8];
	const int n = snprintf(text, sizeof text, "%d", std::clamp(value, 0, 999));
	for (int i = 0; i < n; i++)
	{
		// Each digit has two cards: one with the shadow of the card beside it.
		const int digit = text[i] - '0';
		draw(out, s_numbers, chor_frame(s_numbers, digit + (i ? 10 : 0)), s_w / 2.f + (x - 320 + (i * 2 - n + 1) * 14) * (s_w / 800.f), s_h - CARDS * (s_h / 480.f), nullptr, shades);
	}
}

const uint8_t* glyph(char ch, int* advance)
{
	const int code = uint8_t(ch);
	if (!s_font.data || code < s_font.first || code > s_font.last) { *advance = 4; return nullptr; }
	uint16_t at;
	memcpy(&at, s_font.data + 32 + (code - s_font.first) * 2, 2);
	const uint8_t* g = s_font.data + s_font.glyphs + at * 16;
	*advance = int8_t(g[4]);
	return g;
}

}  // namespace

void ol_hud_load(void)
{
	if (s_bar) { return; }
	s_bar = load("INTERFAC.NWX");
	s_numbers = load("NUMBERS.NWX");
	s_health = load("INTNERGY.NWX");
	s_heart = load("INTHEART.NWX");
	const char* name = "INFO.LAF";
	size_t size = 0;
	uint8_t* d = ol_file_load(name, &size);
	if (!d) { return; }
	const int first = size > 40 ? le32(d + 24) : 0, last = size > 40 ? le32(d + 28) : -1;
	bool ok = size > 40 && first >= 0 && last >= first && last < 256 && size >= size_t(32 + (last - first + 1) * 2);
	const int glyphs = 32 + (last - first + 1) * 2, pixels = ok ? int(size) - le32(d + 4) : 0;
	ok = ok && pixels > glyphs && pixels <= int(size);
	for (int i = 0; ok && i <= last - first; i++)
	{
		uint16_t at;
		memcpy(&at, d + 32 + i * 2, 2);
		const uint8_t* g = d + glyphs + at * 16;
		ok = size_t(glyphs) + at * 16 + 16 <= size;
		if (!ok) { break; }
		const int64_t from = pixels + int64_t(le32(g)), w = le32(g + 8), h = le32(g + 12);
		ok = from >= 0 && w >= 0 && h >= 0 && w < 256 && h < 256 && from + w * h <= int64_t(size);
	}
	if (!ok) { ol_log("font %s: not as expected", name); free(d); return; }
	s_font.data = d;
	s_font.ascent = le32(d + 12);
	s_font.glyphs = glyphs;
	s_font.pixels = pixels;
	s_font.first = first;
	s_font.last = last;
}

int ol_text_width(const char* text)
{
	int w = 0, advance;
	for (; *text; text++) { glyph(*text, &advance); w += advance; }
	return w;
}

void ol_text(uint8_t* out, int x, int y, const char* text, uint8_t colour)
{
	for (; *text; text++)
	{
		int advance;
		const uint8_t* g = glyph(*text, &advance);
		if (g)
		{
			const uint8_t* p = s_font.data + s_font.pixels + le32(g);
			const int w = le32(g + 8), h = le32(g + 12), gx = x + int8_t(g[5]), gy = y + s_font.ascent + int8_t(g[6]);
			for (int j = 0; j < h; j++)
			{
				for (int i = 0; i < w; i++)
				{
					if (!p[j * w + i] || gx + i < 0 || gx + i >= s_w || gy + j < 0 || gy + j >= s_h) { continue; }
					out[(gy + j) * s_w + gx + i] = colour;
				}
			}
		}
		x += advance;
	}
}

void ol_hud_draw(uint8_t* out, int sector)
{
	ol_render_get_size(&s_w, &s_h);
	const uint8_t (*shades)[256] = ol_render_shades(sector);
	const OlSprite* weapon;
	int frame;
	float drop;
	if (ol_weapon_picture(&weapon, &frame, &drop))
	{
		// It is lit as the room, but never black.
		const int level = std::clamp(ol_level.s[sector].ambient + 4, 10, 31);
		draw(out, weapon, frame, s_w / 2.f, s_h * (1 + drop * 0.45f), level >= 31 ? nullptr : ol_render_light(sector, level), shades);
	}
	const float unit = s_w / 800.f, base = s_h - CARDS * (s_h / 480.f);
	const int loaded = ol_weapon_loaded(), reserve = ol_weapon_reserve();
	if (loaded >= 0) { cards(out, loaded, 82, shades); }
	if (reserve >= 0) { cards(out, reserve, 205, shades); }
	// Health: a heart when it is full, a skull when it is over, else its card in steps of 5.
	const float x = s_w / 2.f + (557 - 320) * unit;
	if (ol_me.dead) { draw(out, s_heart, 2, x, base, nullptr, shades); }
	else if (ol_me.health >= 9.99f) { draw(out, s_heart, 0, x, base, nullptr, shades); }
	else { draw(out, s_health, std::clamp(int(ol_me.health * 2 + 0.999f), 1, 19), x, base, nullptr, shades); }
	draw(out, s_bar, 0, s_w / 2.f, float(s_h), nullptr, shades);
	if (ol_me.message_left > 0 && !ol_me.message.empty())
	{
		const char* text = ol_me.message.c_str();
		const uint8_t* rgb = ol_render_palette(sector);
		int light = 16, dark = 16;
		for (int i = 16; i < 256; i++)
		{
			auto sum = [&](int c) { return rgb[c * 3] + rgb[c * 3 + 1] + rgb[c * 3 + 2]; };
			if (sum(i) > sum(light)) { light = i; }
			if (sum(i) < sum(dark)) { dark = i; }
		}
		const int at = std::max(4, (s_w - ol_text_width(text)) / 2);
		ol_text(out, at + 1, 9, text, uint8_t(dark));
		ol_text(out, at, 8, text, uint8_t(light));
	}
}
