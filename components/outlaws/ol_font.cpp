// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_font.h"
#include "ol_files.h"
#include "ol_port.h"

#include <stdlib.h>
#include <string.h>

static int32_t le32(const uint8_t* p) { int32_t v; memcpy(&v, p, 4); return v; }

OlFont::~OlFont() { free(data); }

bool OlFont::load(const char* name)
{
	size_t size = 0;
	uint8_t* d = ol_file_load(name, &size);
	if (!d) { return false; }
	const int from_char = size > 40 ? le32(d + 24) : 0, to_char = size > 40 ? le32(d + 28) : -1;
	bool ok = size > 40 && from_char >= 0 && to_char >= from_char && to_char < 256 && size >= size_t(32 + (to_char - from_char + 1) * 2);
	const int table = 32 + (to_char - from_char + 1) * 2, bytes = ok ? int(size) - le32(d + 4) : 0;
	ok = ok && bytes > table && bytes <= int(size);
	for (int i = 0; ok && i <= to_char - from_char; i++)
	{
		uint16_t at;
		memcpy(&at, d + 32 + i * 2, 2);
		const uint8_t* g = d + table + at * 16;
		ok = size_t(table) + at * 16 + 16 <= size;
		if (!ok) { break; }
		const int64_t from = bytes + int64_t(le32(g)), w = le32(g + 8), h = le32(g + 12);
		ok = from >= 0 && w >= 0 && h >= 0 && w < 256 && h < 256 && from + w * h <= int64_t(size);
	}
	if (!ok) { ol_log("font %s: not as expected", name); free(d); return false; }
	free(data);
	data = d;
	height = le32(d + 8);
	ascent = le32(d + 12);
	glyphs = table;
	pixels = bytes;
	first = from_char;
	last = to_char;
	return true;
}

OlGlyph OlFont::glyph(char ch) const
{
	const int code = uint8_t(ch);
	if (!data || code < first || code > last) { return { nullptr, 0, 0, 0, 0, 4 }; }
	uint16_t at;
	memcpy(&at, data + 32 + (code - first) * 2, 2);
	const uint8_t* g = data + glyphs + at * 16;
	return { data + pixels + le32(g), le32(g + 8), le32(g + 12), int8_t(g[5]), ascent + int8_t(g[6]), int8_t(g[4]) };
}

int OlFont::width(const char* text) const
{
	int w = 0;
	for (; *text; text++) { w += glyph(*text).advance; }
	return w;
}
