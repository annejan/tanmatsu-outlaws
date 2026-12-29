// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_game.h"
#include "ol_files.h"
#include "ol_inf.h"
#include "ol_level.h"
#include "ol_port.h"

#include <algorithm>
#include <math.h>
#include <string>

const OlLevelName ol_levels[] = {
	{ "HIDEOUT", "The hideout" }, { "TOWN", "The town" }, { "TRAIN", "The train" }, { "CANYON", "The canyon" },
	{ "MILL", "The sawmill" }, { "SIMMS", "Simms" }, { "MINER", "The mine" }, { "CLIFF", "The cliff" },
	{ "RANCH", "The ranch" },
	{ "TOWNEX", "The town, larger" }, { "CIVLWAR1", "Civil war 1" }, { "CIVLWAR2", "Civil war 2" },
	{ "WHARF", "The wharf" }, { "ICECAVES", "The ice caves" }, { "VILLA", "The villa" }, { "OFFICE", "The office" },
};
const int ol_level_count = int(sizeof(ol_levels) / sizeof(*ol_levels)), ol_campaign_count = 9;

static int s_drawn_sector;

bool ol_game_level(const char* name, uint32_t difficulty)
{
	const uint64_t start = ol_time_us();
	unsigned kb, ms;
	ol_files_stats(&kb, &ms);
	ol_game_free();
	if (!ol_level_load(name, difficulty) || !ol_level.player) { ol_log("level %s: not loaded", name); return false; }
	const uint64_t level = ol_time_us();
	ol_inf_load(name);
	const uint64_t script = ol_time_us();
	ol_render_level();
	ol_move_start();
	const uint64_t end = ol_time_us();
	ol_files_stats(&kb, &ms);
	size_t walls = 0;
	for (const OlSector& s : ol_level.s) { walls += s.w.size(); }
	ol_log("level %s: %u sectors, %u walls, %u objects; textures %u KB, sprites %u KB", name, unsigned(ol_level.s.size()), unsigned(walls),
	       unsigned(ol_level.objects.size()), unsigned(ol_images_bytes() >> 10), unsigned(ol_sprites_bytes() >> 10));
	ol_log("  loaded in %u ms: level and pictures %u, script %u, tables %u; of that %u ms to read %u KB", unsigned((end - start) / 1000),
	       unsigned((level - start) / 1000), unsigned((script - level) / 1000), unsigned((end - script) / 1000), ms, kb);
	return true;
}

void ol_game_free(void)
{
	ol_inf_free();
	ol_level_free();
}

void ol_game_stand(float x, float z, float yaw, float y)
{
	OlBody& p = ol_player;
	OlObject& o = *ol_level.player;
	o.x = p.x = x;
	o.z = p.z = z;
	o.yaw = p.yaw = yaw;
	p.pitch = p.vx = p.vy = p.vz = 0;
	p.sector = std::max(0, ol_sector_at(x, y, z));
	o.y = p.y = ol_level.s[p.sector].floor.at(x, z);
	ol_object_move(&o, p.sector);
}

void ol_game_tick(const OlControls& in, float seconds)
{
	OlBody& p = ol_player;
	p.yaw = fmodf(p.yaw + in.turn + 720, 360);
	ol_level.player->yaw = p.yaw;
	p.pitch = in.centre ? 0 : std::clamp(p.pitch + in.look, -45.f, 45.f);
	if (in.use) { ol_move_use(); }
	// Short steps: a slow picture must not carry the player through a wall.
	const int steps = std::clamp(int(ceilf(seconds * 30 - 0.01f)), 1, 8);
	for (int i = 0; i < steps; i++)
	{
		const float s = std::min(seconds / steps, 1 / 30.f);
		ol_textures_tick(s);
		ol_inf_tick(s);
		ol_move_tick(in.move, s);
	}
}

OlCamera ol_game_camera(void)
{
	OlCamera c = {};
	c.yaw = ol_player.yaw;
	c.pitch = ol_player.pitch;
	ol_move_eye(&c.x, &c.y, &c.z, &c.sector);
	return c;
}

const uint8_t* ol_game_palette(void) { return ol_render_palette(s_drawn_sector); }

void ol_game_draw(uint8_t* pixels)
{
	const OlCamera c = ol_game_camera();
	s_drawn_sector = c.sector;
	ol_render(pixels, c);
}
