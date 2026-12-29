// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_save.h"
#include "ol_game.h"
#include "ol_level.h"
#include "ol_port.h"
#include "ol_state.h"
#include "ol_things.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace {

const uint32_t MAGIC = 0x31534c4f;            // "OLS1"
const uint32_t VERSION = 2, OLDEST = 2;       // 2: the first release, 0.1.0. Version 1 was in test builds only.
const size_t MOST = 4 << 20;

// 64 bytes, little endian. The state follows, `size` bytes.
struct Head
{
	uint32_t magic, version, size;
	uint32_t sum;      // of all after this field, with the state
	uint32_t edition;  // OlLevel::edition: the numbers in the state mean this one's walls and objects
	OlSaveInfo info;
	uint32_t spare[3];  // 0
};
static_assert(sizeof(OlSaveInfo) == 32 && sizeof(Head) == 64, "the file's layout");

uint32_t sum(const uint8_t* d, size_t n, uint32_t h = 2166136261u)
{
	for (size_t i = 0; i < n; i++) { h = (h ^ d[i]) * 16777619u; }
	return h;
}
uint32_t sum_of(const Head& h, const uint8_t* body)
{
	return sum(body, h.size, sum((const uint8_t*)&h.edition, sizeof h - offsetof(Head, edition)));
}

// Behind the state, or not there.
struct Behind { uint32_t magic, w, h, sum; };
const uint32_t PICTURE = 0x3143504f;  // "OPC1"

std::string beside(const char* path) { return std::string(path) + ".new"; }

bool read_head(FILE* f, Head& h)
{
	if (fread(&h, 1, sizeof h, f) != sizeof h || h.magic != MAGIC || h.version < OLDEST || h.version > VERSION || h.size > MOST) { return false; }
	h.info.level[sizeof h.info.level - 1] = 0;
	return true;
}

// The file, or the new one that lost its power before it got its name.
FILE* open(const char* path)
{
	FILE* f = fopen(path, "rb");
	if (!f && !rename(beside(path).c_str(), path)) { f = fopen(path, "rb"); }
	return f;
}

}  // namespace

OlSaveKind ol_save_info(const char* path, OlSaveInfo* out)
{
	FILE* f = open(path);
	if (!f) { return OL_SAVE_NONE; }
	Head h;
	const bool ok = read_head(f, h);
	fclose(f);
	if (!ok) { return OL_SAVE_OTHER; }
	*out = h.info;
	return OL_SAVE_GOOD;
}

bool ol_save_write(const char* path, uint32_t number, const OlSavePicture* picture)
{
	const uint64_t start = ol_time_us();
	OlState s;
	s.version = VERSION;
	ol_game_io(s);
	Head h = {};
	h.magic = MAGIC;
	h.version = VERSION;
	h.size = uint32_t(s.at);
	h.edition = ol_level.edition;
	h.info.number = number;
	snprintf(h.info.level, sizeof h.info.level, "%s", ol_level.name.c_str());
	h.info.difficulty = ol_level.difficulty;
	h.info.seconds = uint32_t(ol_game_seconds());
	h.info.health = ol_me.health;
	uint8_t* all = (uint8_t*)ol_alloc_for_card(sizeof h + s.at);
	if (!all) { ol_log("save: no memory for %u bytes", unsigned(s.at)); return false; }
	OlState w;
	w.version = VERSION;
	w.data = all + sizeof h;
	ol_game_io(w);
	h.sum = sum_of(h, w.data);
	memcpy(all, &h, sizeof h);
	const std::string fresh = beside(path);
	FILE* f = fopen(fresh.c_str(), "wb");
	bool ok = f && w.at == s.at;
	if (f)
	{
		setvbuf(f, nullptr, _IONBF, 0);
		ok = ok && fwrite(all, 1, sizeof h + s.at, f) == sizeof h + s.at;
		if (picture)
		{
			const Behind b = { PICTURE, OL_SAVE_W, OL_SAVE_H, sum((const uint8_t*)picture, sizeof *picture) };
			ok = ok && fwrite(&b, 1, sizeof b, f) == sizeof b && fwrite(picture, 1, sizeof *picture, f) == sizeof *picture;
		}
		ok = !fclose(f) && ok;
	}
	free(all);
	// The old one goes only when the new one is whole.
	if (ok) { remove(path); ok = !rename(fresh.c_str(), path); }
	else if (f) { remove(fresh.c_str()); }
	ol_log("save %s: %s, %u bytes in %u ms", path, ok ? "written" : "FAILED", unsigned(s.at), unsigned((ol_time_us() - start) / 1000));
	return ok;
}

bool ol_save_picture(const char* path, OlSavePicture* out)
{
	FILE* f = open(path);
	if (!f) { return false; }
	Head h;
	Behind b;
	const bool ok = read_head(f, h) && !fseek(f, long(sizeof h + h.size), SEEK_SET) && fread(&b, 1, sizeof b, f) == sizeof b && b.magic == PICTURE && b.w == OL_SAVE_W && b.h == OL_SAVE_H &&
	                fread(out, 1, sizeof *out, f) == sizeof *out && sum((const uint8_t*)out, sizeof *out) == b.sum;
	fclose(f);
	return ok;
}

bool ol_save_load(const char* path)
{
	FILE* f = open(path);
	if (!f) { return false; }
	Head h;
	uint8_t* body = nullptr;
	bool ok = read_head(f, h) && (body = (uint8_t*)ol_alloc_for_card(h.size + 1)) != nullptr;
	if (ok)
	{
		setvbuf(f, nullptr, _IONBF, 0);
		ok = fread(body, 1, h.size, f) == h.size && sum_of(h, body) == h.sum;
	}
	fclose(f);
	if (!ok) { ol_log("load %s: a damaged file", path); }
	else if ((ok = ol_game_level(h.info.level, h.info.difficulty)))
	{
		OlState s;
		s.version = h.version;
		s.data = body;
		s.size = h.size;
		s.loading = true;
		if ((ok = h.edition == ol_level.edition))
		{
			ol_game_io(s);
			ok = s.ok && s.at == s.size;
		}
		if (!ok) { ol_log("load %s: of another edition of the level", path); ol_game_free(); }
	}
	free(body);
	return ok;
}
