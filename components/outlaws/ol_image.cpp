// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The formats are from OutlawsVR (OutlawsFormats.cpp); the storage is ours.
#include "ol_image.h"
#include "ol_files.h"
#include "ol_port.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

std::vector<OlImage> ol_images;
std::vector<OlTexture> ol_textures;
static std::vector<std::string> s_image_names;
static std::vector<OlSprite*> s_sprites;
static size_t s_image_bytes, s_sprite_bytes;

static int32_t i32(const uint8_t* p) { int32_t v; memcpy(&v, p, 4); return v; }
static int u16(const uint8_t* p) { return p[0] | p[1] << 8; }

bool ol_pcx_load(const char* name, OlPcx& out)
{
	size_t size;
	uint8_t* d = ol_file_load(name, &size);
	if (!d) { return false; }
	const int w = u16(d + 8) - u16(d + 4) + 1, h = u16(d + 10) - u16(d + 6) + 1, stride = u16(d + 66);
	if (size < 897 || d[0] != 10 || d[3] != 8 || d[65] != 1 || w < 1 || h < 1 || w > 2048 || h > 2048 || stride < w)
	{
		free(d);
		return false;
	}
	out.w = w;
	out.h = h;
	out.px.assign(size_t(w) * h, 0);
	size_t at = 128;
	const size_t total = size_t(stride) * h;
	for (size_t o = 0; o < total && at < size;)
	{
		int n = 1;
		uint8_t c = d[at++];
		if (d[2] == 1 && (c & 0xc0) == 0xc0) { n = c & 63; c = at < size ? d[at++] : 0; }
		for (; n > 0 && o < total; n--, o++) { if (o % stride < size_t(w)) { out.px[o / stride * w + o % stride] = c; } }
	}
	memcpy(out.palette, d + size - 768, 768);
	free(d);
	return true;
}

static int log2_up(int n) { int l = 0; while ((1 << l) < n) { l++; } return l; }

static int image_load(const char* name)
{
	const std::string key = ol_upper(name);
	for (size_t i = 0; i < s_image_names.size(); i++) { if (s_image_names[i] == key) { return int(i); } }
	OlPcx pcx;
	if (!ol_pcx_load(name, pcx)) { return -1; }
	int w = pcx.w, h = pcx.h;
	// Some 1997 textures are a small picture in the corner of a 640x480 one.
	if (w == 640 && h == 480)
	{
		const uint8_t empty = pcx.px.back();
		int cw = 0, ch = 0;
		for (int y = 0; y < h; y++)
		{
			for (int x = 0; x < w; x++) { if (pcx.px[y * w + x] != empty) { cw = std::max(cw, x + 1); ch = y + 1; } }
		}
		if (cw && cw <= 256 && ch <= 256) { w = 1 << log2_up(cw); h = 1 << log2_up(ch); }
	}
	OlImage im;
	im.w = w;
	im.h = h;
	im.log_w = log2_up(w);
	im.log_h = log2_up(h);
	const int sw = 1 << im.log_w, sh = 1 << im.log_h;
	im.su = float(sw) / w;
	im.sv = float(sh) / h;
	im.px = (uint8_t*)malloc(size_t(sw) * sh);
	if (!im.px) { return -1; }
	s_image_bytes += size_t(sw) * sh;
	for (int x = 0; x < sw; x++)
	{
		for (int y = 0; y < sh; y++)
		{
			const uint8_t c = pcx.px[(h - 1 - y * h / sh) * pcx.w + x * w / sw];
			im.px[(x << im.log_h) + y] = c;
			if (c == 0) { im.holes = true; }
			else if (c < 16) { im.shades = true; }
		}
	}
	ol_images.push_back(im);
	s_image_names.push_back(key);
	return int(ol_images.size() - 1);
}

int ol_texture_load(const char* name)
{
	OlTexture t;
	t.name = ol_upper(name);
	t.placeholder = !strncmp(t.name.c_str(), "DEFAULT.", 8);
	const size_t len = t.name.size();
	if (len > 4 && t.name.compare(len - 4, 4, ".ATX") == 0)
	{
		OlText text(name);
		while (text.line())
		{
			const std::string op = ol_upper(text.str(0));
			if (op == "RATE") { t.steps.push_back({ OlAtxStep::RATE, -1, std::max(1.f, text.real(1, 10)), "" }); }
			else if (op == "TEXTURE")
			{
				std::string file = text.str(1);
				if (file.find('.') == std::string::npos) { file += ".PCX"; }
				t.steps.push_back({ OlAtxStep::TEXTURE, image_load(file.c_str()), 0, "" });
				if (t.image < 0) { t.image = t.steps.back().image; }
			}
			else if (op == "STOP") { t.steps.push_back({ OlAtxStep::STOP, -1, 0, "" }); }
			else if (op.compare(0, 4, "GOTO") == 0)  // "GOTO1" too
			{
				t.steps.push_back({ OlAtxStep::GOTO, -1, text.count > 1 ? text.real(1) : float(atof(op.c_str() + 4)), "" });
			}
			else if (op == "START_SOUND") { t.steps.push_back({ OlAtxStep::SOUND, -1, 0, text.str(text.count - 1) }); }
		}
	}
	else { t.image = image_load(name); }
	if (t.image < 0) { ol_log("texture %s: not loaded", name); }
	ol_textures.push_back(t);
	return int(ol_textures.size() - 1);
}

void ol_textures_free(void)
{
	for (OlImage& i : ol_images) { free(i.px); }
	ol_images.clear();
	s_image_names.clear();
	ol_textures.clear();
	s_image_bytes = 0;
}

void ol_textures_tick(float seconds)
{
	for (OlTexture& t : ol_textures)
	{
		if (t.steps.size() < 2 || t.stopped) { continue; }
		t.wait -= seconds;
		for (int guard = 0; t.wait <= 0 && !t.stopped && guard < 64; guard++)
		{
			if (t.step >= int(t.steps.size())) { t.step = 0; }
			const OlAtxStep& s = t.steps[t.step++];
			switch (s.op)
			{
				case OlAtxStep::RATE: t.rate = s.value; break;
				case OlAtxStep::TEXTURE: if (s.image >= 0) { t.image = s.image; } t.wait += 1 / t.rate; break;
				case OlAtxStep::STOP: t.stopped = true; break;
				case OlAtxStep::GOTO: t.step = std::clamp(int(s.value), 0, int(t.steps.size()) - 1); break;
				case OlAtxStep::SOUND: break;
			}
		}
	}
}

bool ol_texture_step(int& texture, int to)
{
	const OlTexture from = ol_textures[texture];
	bool stops = false;
	for (const OlAtxStep& s : from.steps) { stops |= s.op == OlAtxStep::STOP; }
	if (!stops) { return false; }
	if (!from.own)
	{
		texture = int(ol_textures.size());
		ol_textures.push_back(from);
	}
	OlTexture& t = ol_textures[texture];
	t.own = true;
	t.stopped = false;
	t.wait = 0;
	if (to >= 0) { t.step = std::min(to, int(t.steps.size()) - 1); }
	return true;
}

OlSprite* ol_sprite_load(const char* name)
{
	const std::string key = ol_upper(name);
	for (OlSprite* s : s_sprites) { if (s->name == key) { return s; } }
	size_t size;
	uint8_t* d = ol_file_load(name, &size);
	if (!d) { return nullptr; }
	OlSprite* s = new OlSprite;
	s->name = key;
	s->data = d;
	auto fits = [&](int64_t at, int64_t len) { return at >= 0 && len >= 0 && at + len <= int64_t(size); };
	auto part = [&](int field, const char* tag, int& count) -> int {
		const int at = i32(d + field);
		if (!fits(at, 12) || memcmp(d + at, tag, 4)) { return -1; }
		count = i32(d + at + 4);
		return at + 12;
	};
	bool ok = size > 32 && !memcmp(d, "WAXF", 4);
	int count = 0, at = ok ? part(20, "CELT", count) : -1;
	for (int i = 0; ok && i < count; i++)
	{
		if (!(ok = at >= 0 && fits(at, 20))) { break; }
		const OlCell c = { i32(d + at + 8), i32(d + at + 12), uint32_t(i32(d + at + 16)), uint32_t(at + 20), uint32_t(i32(d + at + 4)) };
		ok = c.w >= 0 && c.h >= 0 && c.w <= 1024 && c.h <= 1024 && fits(c.data, c.size) && c.size >= 4u * ((c.flags & 2) ? c.h : c.w);
		s->cells.push_back(c);
		at = c.data + c.size;
	}
	at = ok ? part(24, "FRMT", count) : -1;
	for (int i = 0; ok && i < count; i++)
	{
		if (!(ok = at >= 0 && fits(at, 24))) { break; }
		const int nodes = i32(d + at + 20);
		at += 24;
		if (!(ok = nodes >= 0 && nodes < 1000 && fits(at, nodes * 16))) { break; }
		OlFrame f = { -1, 0, 0, 0 };
		if (nodes) { f = { i32(d + at), i32(d + at + 4), i32(d + at + 8), uint32_t(i32(d + at + 12)) }; }
		if (f.cell >= int(s->cells.size())) { f.cell = -1; }
		if (f.cell >= 0)
		{
			if (f.flags & 0x100) { f.x = 2 - f.x - s->cells[f.cell].w; }
			if (f.flags & 0x200) { f.y = 2 - f.y - s->cells[f.cell].h; }
		}
		s->frames.push_back(f);
		at += nodes * 16;
	}
	at = ok ? part(28, "CHOT", count) : -1;
	for (int i = 0; ok && i < count; i++)
	{
		if (!(ok = at >= 0 && fits(at, 32))) { break; }
		const OlChor c = { float(i32(d + at + 16)), i32(d + at + 24), i32(d + at + 28), uint32_t(at + 32) };
		ok = c.dirs > 0 && c.frames > 0 && c.dirs <= 64 && c.frames <= 4096 && fits(c.grid, int64_t(c.dirs) * c.frames * 2);
		s->chors.push_back(c);
		at = c.grid + c.dirs * c.frames * 2;
	}
	if (!ok)
	{
		ol_log("sprite %s: damaged", name);
		free(d);
		delete s;
		return nullptr;
	}
	s_sprite_bytes += size;
	s_sprites.push_back(s);
	return s;
}

void ol_sprites_free(void)
{
	for (OlSprite* s : s_sprites) { free(s->data); delete s; }
	s_sprites.clear();
	s_sprite_bytes = 0;
}

int OlSprite::frame(int chor, int dir, float seconds) const
{
	if (chor < 0 || chor >= int(chors.size())) { return -1; }
	const OlChor& c = chors[chor];
	// Numbers below zero are commands with two arguments.
	int list[64], n = 0;
	for (int i = 0; i < c.frames && n < 64;)
	{
		int16_t v;
		memcpy(&v, data + c.grid + (dir % c.dirs * c.frames + i) * 2, 2);
		if (v >= 0) { list[n++] = v; i++; }
		else { i += 3; }
	}
	if (!n) { return -1; }
	const int f = list[int(seconds * std::max(1.f, c.fps)) % n];
	return f < int(frames.size()) ? f : -1;
}

void OlSprite::column(const OlCell& c, int x, uint8_t* out) const
{
	const uint8_t* d = data + c.data;
	const uint8_t* end = d + c.size;
	auto unpack = [&](int offset, int n, auto put) {
		const uint8_t* p = offset >= 0 && uint32_t(offset) < c.size ? d + offset : end;
		for (int i = 0; i < n && p < end;)
		{
			const int ctl = *p++;
			const int run = std::min(1 + (ctl >> 1), n - i);
			if (ctl & 1) { const uint8_t v = p < end ? *p++ : 0; for (int k = 0; k < run; k++) { put(i + k, v); } }
			else { for (int k = 0; k < run && p < end; k++) { put(i + k, *p++); } }
			i += run;
		}
	};
	if (c.flags & 2)  // rows, the top one first: the slow way
	{
		for (int y = 0; y < c.h; y++)
		{
			unpack(i32(d + y * 4), x + 1, [&](int i, uint8_t v) { if (i == x) { out[c.h - 1 - y] = v; } });
		}
	}
	else { unpack(i32(d + x * 4), c.h, [&](int i, uint8_t v) { out[i] = v; }); }
}
size_t ol_images_bytes(void) { return s_image_bytes; }
size_t ol_sprites_bytes(void) { return s_sprite_bytes; }
