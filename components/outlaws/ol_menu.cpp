// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Which picture belongs to which menu: by its name, its boxes and the words
// that fit them (NOTES.md, "The menus"). The original was not seen running.
#include "ol_menu.h"
#include "ol_files.h"
#include "ol_font.h"
#include "ol_image.h"
#include "ol_port.h"

#include <algorithm>
#include <map>
#include <stdlib.h>
#include <string.h>

namespace {

const int W = 640, H = 480, LEFT = (OL_PAGE_W - W) / 2;

struct Box { int x, y, w, h; };
struct Look {
	const char* pcx;
	int middle;      // of the title and of the rows of a plain list
	int title;       // the height between the two ornaments
};
const Look s_looks[] = {
	{ "NMM.PCX", 196, 79 }, { "MD220C.PCX", 426, 79 }, { "MC220.PCX", 433, 79 }, { "LOADMENU.PCX", 195, 99 }, { "SAVEMENU.PCX", 195, 99 },
	{ "VOLUMES.PCX", 321, 79 }, { "NC2.PCX", 321, 79 }, { "SMD216.PCX", 321, 79 }, { "PARCH1.PCX", 320, 34 }, { "PARCH1.PCX", 320, 200 },
};

struct Menu {
	OlFont title, title_small, row, small, box, tiny;  // FL3X, MF3X, SF3, SUBTITLE, F24, INFO
	uint16_t* back = nullptr;                    // the picture of `look`
	const char* pcx = nullptr;
	OlSprite* pointer = nullptr;
	uint8_t rgb[768];
	std::map<int, std::string> words;
};
Menu* s_menu;
uint16_t* s_out;

uint16_t rgb565(int r, int g, int b) { return uint16_t((r & 0xf8) << 8 | (g & 0xfc) << 3 | b >> 3); }

// The shades of a letter: 0 is not drawn, 1 is the edge. The original's own
// table for them is not in a file: chosen by eye.
struct Ink { uint16_t shade[9]; };
Ink ink(int r, int g, int b, int edge_r, int edge_g, int edge_b)
{
	Ink out = {};
	out.shade[1] = rgb565(edge_r, edge_g, edge_b);
	for (int i = 2; i < 9; i++)
	{
		const int k = 70 + i * 6;  // percent
		out.shade[i] = rgb565(std::min(255, r * k / 100), std::min(255, g * k / 100), std::min(255, b * k / 100));
	}
	return out;
}
const Ink s_plain = ink(126, 26, 10, 38, 14, 4), s_chosen = ink(255, 214, 110, 60, 18, 4), s_dim = ink(112, 74, 26, 84, 52, 18),
          s_head = ink(96, 20, 8, 30, 10, 2), s_small = ink(30, 6, 2, 0, 0, 0), s_small_dim = ink(110, 58, 20, 0, 0, 0);

void put(int x, int y, uint16_t c) { if (x >= 0 && x < OL_PAGE_W && y >= 0 && y < OL_PAGE_H) { s_out[y * OL_PAGE_W + x] = c; } }

// A font of one colour takes `ink`'s inside.
int text(const OlFont& f, int x, int y, const std::string& t, const Ink& ink, bool one_colour = false, bool shadow = false)
{
	if (one_colour && &ink == &s_chosen && !shadow) { text(f, x + 1, y + 1, t, s_small, true, true); }
	for (char ch : t)
	{
		const OlGlyph g = f.glyph(ch);
		for (int j = 0; g.px && j < g.h; j++)
		{
			for (int i = 0; i < g.w; i++)
			{
				const uint8_t v = g.px[j * g.w + i];
				if (v) { put(LEFT + x + g.x + i, y + g.y + j, ink.shade[one_colour ? 6 : v < 9 ? v : 8]); }
			}
		}
		x += g.advance;
	}
	return x;
}
// The letters' own height in a line, for the middle: from a capital.
void in_box(const OlFont& f, const Box& b, const std::string& t, const Ink& ink, int align, bool one_colour)  // -1 left, 0 middle, 1 right
{
	const OlGlyph m = f.glyph('E');
	const int w = f.width(t.c_str()), y = b.y + (b.h - m.h) / 2 - m.y;
	text(f, align < 0 ? b.x : align ? b.x + b.w - w : b.x + (b.w - w) / 2, y, t, ink, one_colour);
}
// Cut what is too wide.
std::string fit(const OlFont& f, std::string t, int w)
{
	if (f.width(t.c_str()) <= w) { return t; }
	while (!t.empty() && f.width((t + "...").c_str()) > w) { t.pop_back(); }
	return t + "...";
}

bool background(OlLook look)
{
	Menu& m = *s_menu;
	const char* pcx = s_looks[look].pcx;
	if (m.pcx == pcx) { return true; }
	OlPcx p;
	if (!ol_pcx_load(pcx, p) || p.w != W || p.h != H) { return false; }
	uint16_t lut[256];
	for (int i = 0; i < 256; i++) { lut[i] = rgb565(p.palette[i * 3], p.palette[i * 3 + 1], p.palette[i * 3 + 2]); }
	for (int i = 0; i < W * H; i++) { m.back[i] = lut[p.px[i]]; }
	memcpy(m.rgb, p.palette, sizeof m.rgb);
	m.pcx = pcx;
	return true;
}

// Where a row stands, in the picture of 640 by 480; w 0: nowhere.
Box place(const OlPage& p, int i)
{
	const int n = int(p.rows.size());
	const bool button = i == n - 1;
	switch (p.look)
	{
	case OL_LOOK_TRAIN: case OL_LOOK_FIRE: case OL_LOOK_DESERT:
	{
		const int step = std::min(52, 325 / std::max(n, 1));
		const int top = 148 + std::max(0, (325 - step * n) / 3), half = p.look == OL_LOOK_TRAIN ? 190 : 185;
		return { s_looks[p.look].middle - half, top + i * step, half * 2, step };
	}
	case OL_LOOK_LOAD: case OL_LOOK_SAVE: return button ? Box { 437, 408, 137, 27 } : Box { 398, 36 + 40 * i, 207, 35 };
	case OL_LOOK_VOLUMES:
	{
		static const int y[] = { 189, 248, 294, 340, 384 };
		return button ? Box { 473, 423, 137, 26 } : i < 5 ? Box { 30, y[i] - 19, 566, 38 } : Box {};
	}
	case OL_LOOK_OPTIONS:
	{
		static const int y[] = { 173, 206, 239, 273, 306, 339, 372 };
		return button ? Box { 473, 432, 137, 27 } : i < 14 ? Box { i < 7 ? 60 : 343, y[i % 7], i < 7 ? 275 : 260, 27 } : Box {};
	}
	case OL_LOOK_LEVELS:
		if (button) { return { 440, 428, 137, 27 }; }
		return i < p.split ? Box { 48, 222 + 14 * i, 235, 14 } : Box { 367, 222 + 14 * (i - p.split), 235, 14 };
	case OL_LOOK_KEYS: return button ? Box { 250, 448, 140, 24 } : Box {};
	default: return {};
	}
}

void window(const OlPage& p)
{
	const int x0 = LEFT + 55, y0 = 204;
	if (p.window)
	{
		uint16_t lut[256];
		for (int i = 0; i < 256; i++) { lut[i] = rgb565(p.window_rgb[i * 3], p.window_rgb[i * 3 + 1], p.window_rgb[i * 3 + 2]); }
		for (int y = 0; y < OL_WINDOW_H; y++) { for (int x = 0; x < OL_WINDOW_W; x++) { put(x0 + x, y0 + y, lut[p.window[y * OL_WINDOW_W + x]]); } }
	}
	else if (!p.window_text.empty()) { in_box(s_menu->small, { 55, 204, OL_WINDOW_W, OL_WINDOW_H }, p.window_text, s_chosen, 0, true); }
}

void pointer(int x, int y)
{
	const OlSprite* s = s_menu->pointer;
	if (!s || x < 0 || s->cells.empty()) { return; }
	const OlCell& c = s->cells[0];
	uint8_t line[1024];
	for (int i = 0; i < ((c.flags & 2) ? c.h : c.w); i++)
	{
		if (c.flags & 2) { s->row(c, i, line); } else { s->column(c, i, line); }
		for (int k = 0; k < ((c.flags & 2) ? c.w : c.h); k++)
		{
			const uint8_t v = line[k];
			if (!v) { continue; }
			const uint16_t colour = rgb565(s_menu->rgb[v * 3], s_menu->rgb[v * 3 + 1], s_menu->rgb[v * 3 + 2]);
			if (c.flags & 2) { put(x + k, y + i, colour); } else { put(x + i, y + c.h - 1 - k, colour); }
		}
	}
}

}  // namespace

bool ol_menu_open(void)
{
	if (s_menu) { return true; }
	for (const Look& l : s_looks) { if (!ol_file_exists(l.pcx)) { return false; } }
	s_menu = new Menu;
	Menu& m = *s_menu;
	m.back = (uint16_t*)malloc(W * H * 2);
	m.pointer = ol_sprite_load("CURSOR.NWX");
	if (m.pointer) { m.pointer->kept = true; }
	if (m.back && m.title.load("FL3X.LAF") && m.title_small.load("MF3X.LAF") && m.row.load("SF3.LAF") && m.small.load("SUBTITLE.LAF") && m.box.load("F24.LAF") && m.tiny.load("INFO.LAF")) { return true; }
	ol_menu_close();
	return false;
}

void ol_menu_close(void)
{
	if (!s_menu) { return; }
	free(s_menu->back);
	delete s_menu;
	s_menu = nullptr;
}

const char* ol_word(int number, const char* otherwise)
{
	if (!s_menu) { return otherwise; }
	std::map<int, std::string>& words = s_menu->words;
	if (words.empty())
	{
		words[-1] = "";
		// 6000    9:      "MAIN GAME"
		uint8_t* all = ol_file_load("LOCAL.MSG", nullptr);
		for (const char* at = (const char*)all; at && *at;)
		{
			const char* end = strchr(at, '\n');
			if (!end) { end = at + strlen(at); }
			const char* from = (const char*)memchr(at, '"', size_t(end - at));
			const char* to = from ? (const char*)memchr(from + 1, '"', size_t(end - from - 1)) : nullptr;
			const int n = atoi(at);
			if (to && n >= 900 && n < 10000) { words[n].assign(from + 1, to); }
			at = *end ? end + 1 : end;
		}
		free(all);
	}
	const auto found = words.find(number);
	return found == words.end() || found->second.empty() ? otherwise : found->second.c_str();
}

int ol_menu_at(const OlPage& p, int x, int y)
{
	for (int i = 0; i < int(p.rows.size()); i++)
	{
		const Box b = place(p, i);
		if (b.w && x - LEFT >= b.x && x - LEFT < b.x + b.w && y >= b.y && y < b.y + b.h) { return i; }
	}
	return -1;
}

const int SLIDE_X = 246, SLIDE_W = 346;
int ol_menu_percent_at(const OlPage&, int, int x) { return std::clamp((x - LEFT - SLIDE_X) * 100 / SLIDE_W, 0, 100); }

void ol_menu_draw(uint16_t* page, const OlPage& p)
{
	if (!s_menu || !background(p.look)) { return; }
	Menu& m = *s_menu;
	s_out = page;
	for (int y = 0; y < H; y++)
	{
		uint16_t* line = page + y * OL_PAGE_W;
		memset(line, 0, LEFT * 2);
		memcpy(line + LEFT, m.back + y * W, W * 2);
		memset(line + LEFT + W, 0, LEFT * 2);
	}
	const int middle = s_looks[p.look].middle;
	const bool wide = p.look == OL_LOOK_KEYS, paper = p.look == OL_LOOK_PAPER;
	const OlFont& head = m.title.width(p.title.c_str()) <= 360 && !wide ? m.title : m.title_small;
	in_box(head, { middle - 320, s_looks[p.look].title - 40, 640, 80 }, p.title, s_head, 0, false);
	if (p.look == OL_LOOK_LOAD || p.look == OL_LOOK_SAVE) { window(p); }
	const int n = int(p.rows.size());
	for (int i = 0; i < n; i++)
	{
		const OlRow& r = p.rows[i];
		const Box b = place(p, i);
		if (!b.w) { continue; }
		const bool list = p.look == OL_LOOK_TRAIN || p.look == OL_LOOK_FIRE || p.look == OL_LOOK_DESERT;
		const Ink& c = i == p.row ? s_chosen : r.dim ? (list ? s_dim : s_small_dim) : list ? s_plain : s_small;
		const bool button = i == n - 1;
		switch (p.look)
		{
		case OL_LOOK_TRAIN: case OL_LOOK_FIRE: case OL_LOOK_DESERT: in_box(m.row, b, r.text, c, 0, false); break;
		case OL_LOOK_LOAD: case OL_LOOK_SAVE: in_box(m.box, b, fit(m.box, r.text, b.w - 12), c, 0, true); break;
		case OL_LOOK_VOLUMES:
			if (button) { in_box(m.box, b, r.text, c, 0, true); break; }
			in_box(m.box, { b.x, b.y, 205, b.h }, r.text, c, 1, true);
			{
				const int x = SLIDE_X + SLIDE_W * std::clamp(r.percent, 0, 100) / 100, y = b.y + b.h / 2;
				for (int j = -11; j <= 11; j++)
				{
					for (int k = -6; k <= 6; k++) { put(LEFT + x + k, y + j, abs(j) > 9 || abs(k) > 4 ? c.shade[1] : c.shade[k < 0 ? 8 : 4]); }
				}
			}
			break;
		case OL_LOOK_OPTIONS:
			if (button) { in_box(m.box, b, r.text, c, 0, true); break; }
			in_box(m.box, { b.x, b.y, 54, b.h }, r.value, c, 0, true);
			in_box(m.box, { b.x + 64, b.y, b.w - 64, b.h }, fit(m.box, r.text, b.w - 64), c, -1, true);
			break;
		case OL_LOOK_LEVELS: in_box(button ? m.box : m.tiny, b, r.text, c, button ? 0 : -1, true); break;
		default: in_box(m.box, b, r.text, c, 0, true); break;
		}
	}
	if (p.look == OL_LOOK_LEVELS && p.row >= 0 && p.row < n) { in_box(m.box, { 190, 384, 367, 26 }, p.rows[p.row].text, s_chosen, 0, true); }
	if (p.look == OL_LOOK_KEYS)
	{
		static const int x[] = { 40, 222, 418 };
		for (size_t i = 0; i < p.table.size(); i++) { text(m.small, x[i % 3], 66 + int(i / 3) * 22, p.table[i], i % 3 ? s_small : s_plain, true); }
	}
	if (!p.note.empty()) { in_box(m.small, { middle - 320, paper ? 270 : 456, 640, 20 }, p.note, s_small, 0, true); }
	pointer(p.pointer_x, p.pointer_y);
}
