// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_save.h"
#include "ol_game.h"
#include "ol_level.h"
#include "ol_port.h"
#include "ol_state.h"
#include "ol_things.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace {

const uint32_t MAGIC = 0x31534c4f, VERSION = 1;  // "OLS1"; another VERSION: an older one is not read
const size_t MOST = 4 << 20;

struct Head { uint32_t magic, version, size, sum; OlSaveInfo info; };

uint32_t sum(const uint8_t* d, size_t n, uint32_t h = 2166136261u)
{
	for (size_t i = 0; i < n; i++) { h = (h ^ d[i]) * 16777619u; }
	return h;
}
uint32_t sum_of(const Head& h, const uint8_t* body) { return sum(body, h.size, sum((const uint8_t*)&h.info, sizeof h.info)); }

std::string beside(const char* path) { return std::string(path) + ".new"; }

bool read_head(FILE* f, Head& h)
{
	if (fread(&h, 1, sizeof h, f) != sizeof h || h.magic != MAGIC || h.version != VERSION || h.size > MOST) { return false; }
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

bool ol_save_info(const char* path, OlSaveInfo* out)
{
	FILE* f = open(path);
	if (!f) { return false; }
	Head h;
	const bool ok = read_head(f, h);
	fclose(f);
	if (ok) { *out = h.info; }
	return ok;
}

bool ol_save_write(const char* path, uint32_t number)
{
	const uint64_t start = ol_time_us();
	OlState s;
	ol_game_io(s);
	Head h = {};
	h.magic = MAGIC;
	h.version = VERSION;
	h.size = uint32_t(s.at);
	h.info.number = number;
	snprintf(h.info.level, sizeof h.info.level, "%s", ol_level.name.c_str());
	h.info.difficulty = ol_level.difficulty;
	h.info.seconds = uint32_t(ol_game_seconds());
	h.info.health = ol_me.health;
	uint8_t* all = (uint8_t*)ol_alloc_for_card(sizeof h + s.at);
	if (!all) { ol_log("save: no memory for %u bytes", unsigned(s.at)); return false; }
	OlState w;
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
		ok = !fclose(f) && ok;
	}
	free(all);
	// The old one goes only when the new one is whole.
	if (ok) { remove(path); ok = !rename(fresh.c_str(), path); }
	else if (f) { remove(fresh.c_str()); }
	ol_log("save %s: %s, %u bytes in %u ms", path, ok ? "written" : "FAILED", unsigned(s.at), unsigned((ol_time_us() - start) / 1000));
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
		s.data = body;
		s.size = h.size;
		s.loading = true;
		ol_game_io(s);
		ok = s.ok && s.at == s.size;
		if (!ok) { ol_log("load %s: of another edition of the level", path); ol_game_free(); }
	}
	free(body);
	return ok;
}
