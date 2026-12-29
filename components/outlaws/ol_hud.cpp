// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game's own pictures, made for 640 by 480 and here at half that size.
// INTERFLR.NWX is the bar of the game's small picture, 320 wide, its frame starts at the middle of the bottom edge,
// and so do those of the weapons.
#include "ol_hud.h"
#include "ol_files.h"
#include "ol_image.h"
#include "ol_items.h"
#include "ol_level.h"
#include "ol_move.h"
#include "ol_port.h"
#include "ol_render.h"
#include "ol_things.h"
#include "ol_weapon.h"

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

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

// A cell at the size of the screen. To unpack one takes longer than to draw it.
struct Scaled
{
	const OlSprite* sprite = nullptr;
	int cell = -1, screen_w = 0, screen_h = 0, w = 0, h = 0;
	unsigned used = 0;
	std::vector<uint8_t> px;
	std::vector<int16_t> from, to;  // of each row, what is not empty
};
Scaled s_scaled[24];
float scale_x(const OlSprite* s) { return s_w / (s == s_bar ? 400.f : 800.f); }
float scale_y(const OlSprite* s) { return s_h / (s == s_bar ? 240.f : 480.f); }
unsigned s_use;

const Scaled& scaled(const OlSprite* s, int cell)
{
	Scaled* oldest = &s_scaled[0];
	for (Scaled& k : s_scaled)
	{
		if (k.sprite == s && k.cell == cell && k.screen_w == s_w && k.screen_h == s_h) { k.used = ++s_use; return k; }
		if (k.used < oldest->used) { oldest = &k; }
	}
	Scaled& k = *oldest;
	const OlCell& c = s->cells[cell];
	const float sx = scale_x(s), sy = scale_y(s);
	k.sprite = s;
	k.cell = cell;
	k.screen_w = s_w;
	k.screen_h = s_h;
	k.used = ++s_use;
	k.w = std::max(1, int(c.w * sx + 0.5f));
	k.h = std::max(1, int(c.h * sy + 0.5f));
	k.px.assign(size_t(k.w) * k.h, 0);
	k.from.assign(k.h, int16_t(k.w));
	k.to.assign(k.h, 0);
	static uint8_t line[2048];
	if (c.flags & 2)
	{
		for (int j = 0; j < k.h; j++)
		{
			s->row(c, std::min(int((j + 0.5f) / sy), c.h - 1), line);
			for (int i = 0; i < k.w; i++) { k.px[j * k.w + i] = line[std::min(int((i + 0.5f) / sx), c.w - 1)]; }
		}
	}
	else
	{
		for (int i = 0; i < k.w; i++)
		{
			s->column(c, std::min(int((i + 0.5f) / sx), c.w - 1), line);
			for (int j = 0; j < k.h; j++) { k.px[j * k.w + i] = line[c.h - 1 - std::min(int((j + 0.5f) / sy), c.h - 1)]; }
		}
	}
	for (int j = 0; j < k.h; j++)
	{
		for (int i = 0; i < k.w; i++) { if (k.px[j * k.w + i]) { k.from[j] = std::min(k.from[j], int16_t(i)); k.to[j] = int16_t(i + 1); } }
	}
	return k;
}

// x and y: the place of the frame's anchor in the picture. (These pictures
// are never mirrored: bit 0x100 of the frame's flags is not looked at.)
void draw(uint8_t* out, const OlSprite* s, int frame, float x, float y, const uint8_t* light, const uint8_t (*shades)[256])
{
	if (!s || frame < 0 || frame >= int(s->frames.size()) || s->frames[frame].cell < 0) { return; }
	const OlFrame& f = s->frames[frame];
	const OlCell& cell = s->cells[f.cell];
	if (!cell.w || !cell.h) { return; }
	const Scaled& k = scaled(s, f.cell);
	const int left = int(lroundf(x + f.x * scale_x(s))), top = int(lroundf(y + f.y * scale_y(s)));
	for (int j = std::max(0, -top); j < k.h && top + j < s_h; j++)
	{
		const int from = std::max(int(k.from[j]), -left), to = std::min(int(k.to[j]), s_w - left);
		const uint8_t* p = &k.px[size_t(j) * k.w];
		uint8_t* q = out + (top + j) * s_w + left;
		for (int i = from; i < to; i++)
		{
			const uint8_t v = p[i];
			if (v >= 16) { q[i] = light ? light[v] : v; }
			else if (v) { q[i] = shades[v][q[i]]; }
		}
	}
}

int darkest(const uint8_t* rgb)
{
	int best = 16;
	for (int i = 16; i < 256; i++) { if (rgb[i * 3] + rgb[i * 3 + 1] + rgb[i * 3 + 2] < rgb[best * 3] + rgb[best * 3 + 1] + rgb[best * 3 + 2]) { best = i; } }
	return best;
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

// The view through the scope: the ring of the game's picture with its cross in
// the middle and the glass almost as high as the screen, black beside it. The
// original leaves the ring small, with the zoomed picture only in the glass:
// on this screen that would be 50 pixels.
void scope(uint8_t* out, const OlSprite* s, int frame)
{
	const OlFrame& f = s->frames[frame];
	// In the picture of the gun; the cross is 189 above the frame's anchor.
	const float GLASS = 51, CROSS_X = float(-f.x), CROSS_Y = float(-189 - f.y);
	const OlCell& c = s->cells[f.cell];
	const float r = s_h * 0.40f, k = GLASS / r, aspect = (s_w / 400.f) / (s_h / 240.f);
	static uint8_t line[2048];
	if (!(c.flags & 2) || !c.w) { return; }
	const int black = darkest(ol_render_palette(ol_player.sector));
	for (int y = 0; y < s_h; y++)
	{
		const int j = int(CROSS_Y + (y + 0.5f - s_h / 2) * k);
		if (j < 0 || j >= c.h) { memset(line, 0, c.w); } else { s->row(c, j, line); }
		uint8_t* q = out + y * s_w;
		const float dy = y + 0.5f - s_h / 2;
		for (int x = 0; x < s_w; x++)
		{
			const float dx = (x + 0.5f - s_w / 2) / aspect;
			const int i = int(CROSS_X + dx * k);
			const uint8_t v = i >= 0 && i < c.w ? line[i] : 0;
			if (v >= 16) { q[x] = v; }
			else if (dx * dx + dy * dy > r * r) { q[x] = uint8_t(black); }
		}
	}
}

}  // namespace

void ol_hud_load(void)
{
	if (s_bar) { return; }
	s_bar = load("INTERFLR.NWX");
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
	const bool shows = ol_weapon_picture(&weapon, &frame, &drop);
	if (shows && ol_weapon_zoom() > 1) { scope(out, weapon, frame); }
	else if (shows)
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
	const OlSprite* item = ol_items_card();
	draw(out, item, chor_frame(item, 0), s_w / 2.f + (437 - 320) * unit, base, nullptr, shades);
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
