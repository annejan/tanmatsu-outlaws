// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_game.h"
#include "ol_enemy.h"
#include "ol_files.h"
#include "ol_hud.h"
#include "ol_inf.h"
#include "ol_level.h"
#include "ol_music.h"
#include "ol_port.h"
#include "ol_sound.h"
#include "ol_state.h"
#include "ol_things.h"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <string>
#include <strings.h>

const OlLevelName ol_levels[] = {
	{ "HIDEOUT", "The hideout" }, { "TOWN", "The town" }, { "TRAIN", "The train" }, { "CANYON", "The canyon" },
	{ "MILL", "The sawmill" }, { "SIMMS", "Simms" }, { "MINER", "The mine" }, { "CLIFF", "The cliff" },
	{ "RANCH", "The ranch" },
	{ "TOWNEX", "The town, larger" }, { "CIVLWAR1", "Civil war 1" }, { "CIVLWAR2", "Civil war 2" },
	{ "WHARF", "The wharf" }, { "ICECAVES", "The ice caves" }, { "VILLA", "The villa" }, { "OFFICE", "The office" },
};
const int ol_level_count = int(sizeof(ol_levels) / sizeof(*ol_levels)), ol_campaign_count = 9;

static int s_drawn_sector;
static bool s_alive, s_new = true, s_done;
static float s_done_for, s_seconds;
static std::string s_name;
static OlMe s_me_then;                      // at the start of the level
static std::vector<OlCarried> s_pockets_then;
static OlHands s_hands_then;

static void script_sound(const char* wav, int sector, bool loop, bool on)
{
	const OlSector& s = ol_level.s[sector];
	const OlPoint at = { (s.min_x + s.max_x) / 2, s.floor.y + 4, (s.min_z + s.max_z) / 2 };
	if (loop) { ol_sound_loop(wav, sector, at, on); }
	else if (on) { ol_sound_at(wav, at); }
}
static void script_says(int number) { ol_say(number); }
static void script_event(const char* what)
{
	ol_log("the script: %s", what);
	if (!strncasecmp(what, "END_LEVEL", 9)) { s_done = true; }
}

void ol_game_new(void) { s_new = true; }
void ol_game_note(const char* text) { ol_me.message = text; ol_me.message_left = 0.5f; }
OlGameState ol_game_state(void) { return s_done && s_done_for > 3 ? OL_DONE : ol_me.dead && ol_me.dead_for > 1.5f ? OL_DEAD : OL_PLAYS; }

bool ol_game_level(const char* name, uint32_t difficulty)
{
	const uint64_t start = ol_time_us();
	unsigned kb, ms;
	ol_files_stats(&kb, &ms);
	const std::string wanted = name;  // it may be the old level's own
	name = wanted.c_str();
	ol_game_free();
	if (!ol_level_load(name, difficulty) || !ol_level.player) { ol_log("level %s: not loaded", name); return false; }
	const uint64_t level = ol_time_us();
	ol_inf_load(name);
	const uint64_t script = ol_time_us();
	ol_render_level();
	ol_move_start();
	s_alive = difficulty != OL_EVERYTHING;
	s_done = false;
	s_done_for = 0;
	if (s_alive)
	{
		ol_inf_host = { ol_have_use, ol_take_use, script_says, script_event, script_sound, ol_move_blocked };
		ol_hud_load();
		ol_music_script(ol_level.music.c_str());
		if (s_new) { ol_new_game(); ol_weapon_new_game(); s_new = false; s_seconds = 0; }
		// The marshal comes to the ranch with empty hands.
		if (!strcasecmp(wanted.c_str(), "RANCH")) { ol_pockets.clear(); }
		ol_me.dead = false;
		ol_me.health = std::max(ol_me.health, 5.f);  // not certain what a new level gives
		ol_me.message_left = ol_me.red = 0;
		s_name = wanted;
		s_me_then = ol_me;
		s_pockets_then = ol_pockets;
		s_hands_then = ol_weapon_hands();
		ol_weapon_start(s_hands_then);
		ol_things_load();
		ol_items_start();
	}
	else { ol_render_lamp(-1); }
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

bool ol_game_again(void)
{
	ol_me = s_me_then;
	ol_pockets = s_pockets_then;
	ol_weapon_start(s_hands_then);
	return ol_game_level(s_name.c_str(), ol_level.difficulty);
}

void ol_game_free(void)
{
	ol_things_free();
	ol_sound_free(false);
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
	const float zoom = s_alive ? ol_weapon_zoom() : 1;
	p.yaw = fmodf(p.yaw + in.turn / zoom + 720, 360);
	ol_level.player->yaw = p.yaw;
	p.pitch = in.centre ? 0 : std::clamp(p.pitch + in.look / zoom, -45.f, 45.f);
	const bool acts = !ol_me.dead || !s_alive;
	if (in.use && acts && !(s_alive && ol_things_use())) { ol_move_use(); }
	OlTrigger hand = in.hand;
	OlItemKeys item = in.item;
	// Short steps: a slow picture must not carry the player through a wall.
	const int steps = std::clamp(int(ceilf(seconds * 30 - 0.01f)), 1, 8);
	for (int i = 0; i < steps; i++)
	{
		const float s = std::min(seconds / steps, 1 / 30.f);
		ol_textures_tick(s);
		ol_inf_tick(s);
		ol_move_tick(acts ? in.move : OlInput{ 0, 0, false, false, true }, s);  // the dead lie low
		if (!s_alive) { continue; }
		if (acts) { ol_weapon_tick(hand, s); }
		hand.reload = false;  // a press counts once
		hand.choose = hand.turn = 0;
		ol_items_tick(item, s);
		item = {};
		ol_enemies_tick(s);
		ol_things_tick(s);
		s_done |= ol_enemy_count().boss_down;
		s_seconds += s;
		if (s_done) { s_done_for += s; }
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

// Red after a hit, a little brighter when something was picked up.
const uint8_t* ol_game_palette(void)
{
	const uint8_t* rgb = ol_render_palette(s_drawn_sector);
	const int red = s_alive ? int(std::max(ol_me.red, ol_me.dead ? 0.5f : 0.f) * 160) : 0, gold = s_alive ? int(ol_me.gold_flash * 40) : 0;
	if (red <= 0 && gold <= 0) { return rgb; }
	static uint8_t mixed[768];
	for (int i = 0; i < 768; i++)
	{
		const int to = i % 3 == 0 ? 255 : red ? 0 : i % 3 == 1 ? 220 : 120, k = red ? red : gold;
		mixed[i] = uint8_t(rgb[i] + (to - rgb[i]) * k / 256);
	}
	return mixed;
}

void ol_game_draw(uint8_t* pixels)
{
	const OlCamera c = ol_game_camera();
	s_drawn_sector = c.sector;
	ol_render_zoom(s_alive ? ol_weapon_zoom() : 1);
	ol_render(pixels, c);
	if (s_alive) { ol_hud_draw(pixels, c.sector); }
}

float ol_game_seconds(void) { return s_seconds; }

void ol_game_io(OlState& s)
{
	if (!s.loading) { ol_effects_free(); }  // smoke and the like is over in a moment: it does not come along
	ol_level_state(s);
	ol_things_state(s);
	ol_inf_state(s);
	ol_enemies_state(s);
	ol_weapon_state(s);
	ol_items_state(s);
	OlBody& p = ol_player;
	s.io(p.x, p.y, p.z, p.vx, p.vy, p.vz, p.yaw, p.pitch, p.radius, p.height, p.eye, p.step_left, p.sector, p.on_ground, p.crouched);
	if (!s.in(p.sector, ol_level.s.size())) { p.sector = 0; }
	ol_me_state(s, ol_me, ol_pockets);
	// What "start this level again" goes back to
	ol_me_state(s, s_me_then, s_pockets_then);
	s.io(s_hands_then.slot);
	for (int& m : s_hands_then.magazine) { s.io(m); }
	s.io(s_done, s_done_for, s_seconds);
}
