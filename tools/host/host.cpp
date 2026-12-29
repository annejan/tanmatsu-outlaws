// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-only
//
// outlaws <folder with the LABs> <script> [output folder]
//
// A script has one command a line:
//   level <name>            load it and stand where the player starts
//   at <x> <y> <z> <yaw> [pitch]   put the camera there (y: the eye)
//   turn <degrees>          and pitch <degrees>
//   shot <name>             a picture, 800x480
//   size <width> <height> [pixel aspect]
//   bench                   the rest of the file is a script for ol_bench.cpp
//   round <name> <n>        n pictures all round
//   holes <step>            look around in every sector; count undrawn pixels
//   stand <x> <z> <yaw> [y]  put the player there
//   walk <seconds> [forward] [side] [run] [jump: 1, crouch: -1]   and film <name> <seconds> ... takes 8 pictures of it
//   use                     push what is in front of the player
//   give <id>               a key or a tool, by the number the script asks for
//   inf [name]              the elevators
//   roam <seconds> <seed>   walk by chance, run, jump, push what is in the way; count what goes wrong
//   doors                   open every door from each side and go through
#include <algorithm>
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <thread>
#include <vector>

#include "ol_bench.h"
#include "ol_enemy.h"
#include "ol_files.h"
#include "ol_film.h"
#include "ol_game.h"
#include "ol_inf.h"
#include "ol_level.h"
#include "ol_menu.h"
#include "ol_music.h"
#include "ol_save.h"
#include "ol_move.h"
#include "ol_port.h"
#include "ol_render.h"
#include "ol_sound.h"
#include "ol_things.h"

static const int MAX_W = 400, MAX_H = 240;
static int W = 400, H = 240;
static uint8_t s_pixels[MAX_W * MAX_H];
static OlCamera s_camera;
static FILE* s_wav;  // the sound of the game, 16 bits, 2 channels, 22050 a second
static std::string s_out = ".";

static double now(void)
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---- ol_port.h ---------------------------------------------------------------

uint64_t ol_time_us(void) { return uint64_t(now() * 1e6); }
void ol_sleep_ms(unsigned) {}
uint32_t ol_clock(void) { return uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()); }
static bool ol_quiet;
void ol_log(const char* format, ...)
{
	if (ol_quiet) { return; }
	va_list args;
	va_start(args, format);
	vprintf(format, args);
	va_end(args);
	printf("\n");
}
void* ol_alloc_for_card(size_t bytes) { return malloc(bytes); }
bool ol_video_size(int width, int height)
{
	if (width > MAX_W || height > MAX_H) { return false; }
	W = width;
	H = height;
	return true;
}
static uint8_t s_rgb[768];
void ol_video_show(const uint8_t*, const uint8_t* rgb) { memcpy(s_rgb, rgb, 768); }
bool ol_video_shot(const char* name)
{
	FILE* f = fopen((s_out + "/" + name + ".ppm").c_str(), "wb");
	if (!f) { return false; }
	fprintf(f, "P6\n800 480\n255\n");
	for (int y = 0; y < 480; y++)
	{
		for (int x = 0; x < 800; x++) { fwrite(s_rgb + s_pixels[y * H / 480 * W + x * W / 800] * 3, 1, 3, f); }
	}
	fclose(f);
	return true;
}
void ol_machine(OlMachine* out, bool) { *out = {}; }

// ------------------------------------------------------------------------------

// Pixels that nothing draws: those that differ with another colour below them.
static int undrawn(const OlCamera& c)
{
	static uint8_t one[MAX_W * MAX_H], two[MAX_W * MAX_H];
	ol_render_clear = 255;
	ol_render(one, c);
	ol_render_clear = 16;
	ol_render(two, c);
	ol_render_clear = -1;
	int n = 0;
	for (int i = 0; i < W * H; i++) { n += one[i] != two[i]; }
	return n;
}

static void shot(const std::string& name)
{
	const double t = now();
	ol_render(s_pixels, s_camera);
	const double ms = (now() - t) * 1000;
	const OlRenderStats r = ol_render_stats;
	printf("%s: sector %d, at %.1f %.1f %.1f yaw %.0f; %.2f ms, %d sectors, %d segments, %d windows, %d sprites, depth %d, %d holes\n",
	       name.c_str(), s_camera.sector, s_camera.x, s_camera.y, s_camera.z, s_camera.yaw, ms, r.sectors, r.segments, r.windows, r.sprites, r.depth, undrawn(s_camera));
	ol_video_show(s_pixels, ol_render_palette(s_camera.sector));
	ol_video_shot(name.c_str());
}

static std::vector<int> s_items;
static bool s_any_item, s_quiet;
static bool has_item(int id) { return s_any_item || std::find(s_items.begin(), s_items.end(), id) != s_items.end(); }
static void say(int n) { if (!s_quiet) printf("  message %d\n", n); }
static void event(const char* what) { if (!s_quiet) printf("  level: %s\n", what); }
static void sound(const char* wav, int sector, bool loop, bool on) { if (on && !s_quiet) { printf("  sound %s%s in sector %d (%s)\n", wav, loop ? ", loop" : "", sector, ol_level.s[sector].name.c_str()); } }

static void eye(void)
{
	s_camera.yaw = ol_player.yaw;
	s_camera.pitch = ol_player.pitch;
	ol_move_eye(&s_camera.x, &s_camera.y, &s_camera.z, &s_camera.sector);
}
static void run(float seconds, const OlInput& in)
{
	const float tick = 1 / 30.f;
	for (int i = int(seconds / tick + 0.5f); i > 0; i--)
	{
		ol_textures_tick(tick);
		ol_inf_tick(tick);
		ol_move_tick(in, tick);
	}
	eye();
}
static void where(const char* what)
{
	const OlBody& p = ol_player;
	const OlSector& s = ol_level.s[p.sector];
	printf("%s: at %.2f %.2f %.2f yaw %.0f, speed %.1f, sector %d (%s), floor %.2f%s%s\n", what, p.x, p.y, p.z, p.yaw, hypotf(p.vx, p.vz), p.sector,
	       s.name.c_str(), s.floor.at(p.x, p.z), p.on_ground ? "" : ", in the air", s.has(p.x, p.z) ? "" : ", OUTSIDE");
}

// ---- The game itself -----------------------------------------------------------

static void picture(const std::string& name)
{
	ol_game_draw(s_pixels);
	ol_video_show(s_pixels, ol_game_palette());
	ol_video_shot(name.c_str());
}
static void status(const char* what)
{
	const OlEnemyCount c = ol_enemy_count();
	printf("%s: at %.1f %.1f %.1f yaw %.0f pitch %.0f, sector %d; health %.2f, armour %.0f, weapon %d with %d and %d; outlaws %d, alive %d, awake %d; kills %d%s%s%s\n", what, ol_player.x,
	       ol_player.y, ol_player.z, ol_player.yaw, ol_player.pitch, ol_player.sector, ol_me.health, ol_me.armour, ol_weapon_slot(), ol_weapon_loaded(), ol_weapon_reserve(), c.all, c.alive,
	       c.awake, ol_me.kills, ol_game_state() == OL_DONE ? "; level done" : ol_game_state() == OL_DEAD ? "; dead" : "", ol_me.message_left > 0 ? "; says: " : "", ol_me.message_left > 0 ? ol_me.message.c_str() : "");
}
static void outlaws(void)
{
	OlEnemyInfo e;
	for (int i = 0; ol_enemy_info(i, &e); i++)
	{
		printf("  %d %s: %s, at %.1f %.1f %.1f yaw %.0f, sector %d, health %.1f, confidence %.1f, panic %.1f, %d shots, %d hits\n", i, e.name, e.state, e.x, e.y, e.z, e.yaw, e.sector,
		       e.health, e.confidence, e.panic, e.shots, e.hits);
	}
}
// Turns with whatever is held down; `film`: so many pictures of it.
static void act(float seconds, OlControls in, bool bot, const std::string& film, int pictures)
{
	const float tick = 1 / 30.f;
	const int n = std::max(1, int(seconds / tick + 0.5f));
	for (int i = 0; i < n; i++)
	{
		OlControls now = in;
		if (bot) { ol_test_player(now, tick); }
		ol_game_tick(now, tick);
		in.use = in.hand.reload = false;
		in.hand.choose = in.hand.turn = 0;
		in.item = {};
		if (s_wav) { static int16_t sound[2 * 735]; ol_sound_mix(sound, 735); fwrite(sound, 4, 735, s_wav); }
		if (pictures > 0 && (i + 1) % std::max(1, n / pictures) == 0) { picture(film + "_" + std::to_string(i / std::max(1, n / pictures))); }
	}
	eye();
}
static uint32_t difficulty(const char* name) { return !strcasecmp(name, "good") ? OL_GOOD : !strcasecmp(name, "ugly") ? OL_UGLY : OL_BAD; }

static void holes(int step)
{
	int bad = 0, views = 0;
	double worst = 0, total = 0;
	OlCamera slow = {};
	for (size_t i = 0; i < ol_level.s.size(); i++)
	{
		const OlSector& s = ol_level.s[i];
		if (s.w.empty() || (s.flags & SF_NO_WALLS)) { continue; }
		// Inside: a little way in from the middle of a wall.
		OlCamera c = {};
		c.sector = -1;
		for (const OlWall& w : s.w)
		{
			const OlVertex &a = s.v[w.v1], &b = s.v[w.v2];
			const float len = hypotf(b.x - a.x, b.z - a.z), in = 1.5f;
			c.x = (a.x + b.x) / 2 + (b.z - a.z) / len * in;
			c.z = (a.z + b.z) / 2 - (b.x - a.x) / len * in;
			if (len > 1 && s.has(c.x, c.z)) { c.sector = int(i); break; }
		}
		const float f = s.floor.at(c.x, c.z), top = s.ceil.at(c.x, c.z);
		if (c.sector < 0 || top - f < 2) { continue; }
		c.y = std::min(f + 5.f, (f + top) / 2);
		for (int yaw = 0; yaw < 360; yaw += step)
		{
			c.yaw = yaw;
			const double t = now();
			ol_render(s_pixels, c);
			const double ms = (now() - t) * 1000;
			if (ms > worst) { worst = ms; slow = c; }
			total += ms;
			views++;
			const int n = undrawn(c);
			if (n > 0)
			{
				if (bad++ < 12) { printf("  holes: %d pixels, at %.1f %.1f %.1f %d (sector %d)\n", n, c.x, c.y, c.z, yaw, c.sector); }
			}
		}
	}
	printf("%s: %d of %d views with holes; %.2f ms, at worst %.2f at %.1f %.1f %.1f %.0f\n", ol_level.name.c_str(), bad, views, total / std::max(1, views), worst, slow.x, slow.y, slow.z, slow.yaw);
}

static void stand(float x, float z, float yaw, float y)
{
	ol_game_stand(x, z, yaw, y);
	eye();
}

static void doors(void)
{
	s_any_item = s_quiet = true;
	int tried = 0, opened = 0, passed = 0;
	OlInfInfo e;
	for (int i = 0; ol_inf_info(i, &e); i++)
	{
		if (e.stops < 2 || (strcmp(e.kind, "spin") && strcmp(e.kind, "slide"))) { continue; }
		// From the middle of the long walls, two steps back.
		for (size_t k = 0; k < ol_level.s[e.sector].w.size(); k++)
		{
			ol_quiet = true;
			ol_game_level(std::string(ol_level.name).c_str(), 0);
			ol_quiet = false;
			const OlSector& s = ol_level.s[e.sector];
			const OlVertex a = s.v[s.w[k].v1], b = s.v[s.w[k].v2];
			const float len = hypotf(b.x - a.x, b.z - a.z), side = s.clockwise ? 1 : -1;
			if (len < 5 || s.w[k].adjoin < 0) { continue; }
			const float nx = -(b.z - a.z) / len * side, nz = (b.x - a.x) / len * side, mx = (a.x + b.x) / 2, mz = (a.z + b.z) / 2;
			// Beside what is behind the wall, not the top of the door.
			const float room = ol_level.s[s.w[k].adjoin].floor.at(mx + nx, mz + nz);
			stand(mx + nx * 2.5f, mz + nz * 2.5f, atan2f(-nx, -nz) * 180 / 3.14159265f, room + 2);
			if (!ol_level.s[ol_player.sector].has(ol_player.x, ol_player.z) || ol_move_blocked(false)) { continue; }
			tried++;
			const bool taken = ol_move_use();
			run(4, {});
			ol_inf_info(i, &e);
			const bool open = e.stop != 0;
			opened += open;
			// It may have pushed the player aside: from the same place again.
			stand(mx + nx * 2.5f, mz + nz * 2.5f, atan2f(-nx, -nz) * 180 / 3.14159265f, room + 2);
			run(1, { 1, 0, false, false, false });
			const float through = -(ol_player.x - mx) * nx - (ol_player.z - mz) * nz;
			passed += through > 2;
			if (!open || through <= 2) { printf("  %d %s %s, from %.1f %.1f yaw %.0f: %s, %s, %.1f past it\n", i, e.name, e.kind, mx + nx * 2.5f, mz + nz * 2.5f, ol_player.yaw, taken ? "taken" : "no answer", open ? "open" : "shut", through); }
		}
	}
	printf("%s: %d doors tried from a side, %d opened, %d walked through\n", ol_level.name.c_str(), tried, opened, passed);
	s_any_item = s_quiet = false;
}

static void roam(float seconds, int seed)
{
	s_any_item = s_quiet = true;
	srand(seed);
	const float tick = 1 / 30.f;
	std::vector<bool> seen(ol_level.s.size());
	int outside = 0, inside_wall = 0, jumps = 0, still = 0, n = 0, places = 0;
	double worst = 0, total = 0;
	OlInput in = { 1, 0, true, false, false };
	for (int i = 0; i < int(seconds / tick); i++)
	{
		OlBody& p = ol_player;
		if (i % 300 == 0)
		{
			// Somewhere else, where there is room.
			for (int guard = 0; guard < 200; guard++)
			{
				const OlSector& s = ol_level.s[rand() % ol_level.s.size()];
				if (s.w.empty() || (s.flags & SF_NO_WALLS)) { continue; }
				const OlWall& w = s.w[rand() % s.w.size()];
				const OlVertex &a = s.v[w.v1], &b = s.v[w.v2];
				const float len = std::max(0.01f, hypotf(b.x - a.x, b.z - a.z)), side = s.clockwise ? 1 : -1;
				const float px = (a.x + b.x) / 2 + (b.z - a.z) / len * side * 1.5f, pz = (a.z + b.z) / 2 - (b.x - a.x) / len * side * 1.5f;
				stand(px, pz, rand() % 360, s.floor.at(px, pz) + 0.5f);
				if (ol_level.s[p.sector].has(p.x, p.z) && !ol_move_blocked(false)) { break; }
			}
			places++;
		}
		if (i % 20 == 0 && (rand() % 4 == 0 || still > 10))
		{
			if (still > 10) { ol_move_use(); }
			ol_level.player->yaw = p.yaw = rand() % 360;
			in.run = rand() % 2;
			in.crouch = rand() % 12 == 0;
		}
		in.jump = rand() % 40 == 0;
		// A swinging door is not a leap of the player's own.
		const float x = p.x, y = p.y, z = p.z;
		ol_inf_tick(tick);
		const float x1 = ol_level.player->x, z1 = ol_level.player->z;
		const double t = now();
		ol_move_tick(in, tick);
		const double ms = (now() - t) * 1000;
		worst = std::max(worst, ms);
		total += ms;
		n++;
		const float d = hypotf(p.x - x, p.z - z);
		still = d < 0.05f ? still + 1 : 0;
		seen[p.sector] = true;
		jumps += hypotf(p.x - x1, p.z - z1) > 5;
		if (!ol_level.s[p.sector].has(p.x, p.z))
		{
			if (outside++ < 3) { printf("  outside at %.2f %.2f %.2f, from %.2f %.2f %.2f, sector %d\n", p.x, p.y, p.z, x, y, z, p.sector); }
		}
		if (ol_move_blocked(false) && inside_wall++ < 3) { printf("  in a wall at %.2f %.2f %.2f, from %.2f %.2f %.2f, sector %d\n", p.x, p.y, p.z, x, y, z, p.sector); }
	}
	printf("%s: %.0f s from %d places: %d of %zu sectors, %d ticks outside, %d in a wall, %d leaps; %.3f ms a tick, at worst %.3f\n", ol_level.name.c_str(), seconds, places,
	       int(std::count(seen.begin(), seen.end(), true)), seen.size(), outside, inside_wall, jumps, total / std::max(1, n), worst);
	s_any_item = s_quiet = false;
	eye();
}

// A page of the game's own menus, with made-up places: menu <look>
static void menu(const char* look)
{
	static uint16_t page[OL_PAGE_W * OL_PAGE_H];
	static uint8_t window[OL_WINDOW_W * OL_WINDOW_H], rgb[768], frame[400 * 240];
	if (!ol_menu_open()) { ol_log("menu: the pictures are not there"); return; }
	OlPage p;
	auto rows = [&](std::initializer_list<const char*> list) { for (const char* t : list) { p.rows.push_back({ t, "" }); } };
	if (!strcmp(look, "main"))
	{
		p.look = OL_LOOK_TRAIN;
		p.title = ol_word(6006, "");
		rows({ ol_word(6041, ""), ol_word(6000, ""), ol_word(6003, ""), "CHOOSE A LEVEL", ol_word(6004, ""), ol_word(6005, "") });
	}
	else if (!strcmp(look, "difficulty")) { p.look = OL_LOOK_FIRE; p.title = ol_word(6014, ""); rows({ ol_word(6010, ""), ol_word(6011, ""), ol_word(6012, ""), ol_word(6013, "") }); p.row = 1; }
	else if (!strcmp(look, "pause")) { p.title = ol_word(6040, ""); rows({ ol_word(6050, ""), ol_word(6054, ""), ol_word(6055, ""), ol_word(6053, ""), ol_word(6051, ""), ol_word(6052, ""), ol_word(6056, "") }); }
	else if (!strcmp(look, "load") || !strcmp(look, "save"))
	{
		p.look = *look == 'l' ? OL_LOOK_LOAD : OL_LOOK_SAVE;
		p.title = ol_word(*look == 'l' ? 6055 : 6054, "");
		rows({ "The town  12 min", "The hideout  4 min", "The town  9 min", "The canyon  41 min", "EMPTY", "EMPTY", "EMPTY", "EMPTY", "EMPTY", ol_word(6013, "") });
		for (int i = 4; i < 9; i++) { p.rows[i].dim = true; }
		p.row = 1;
		if (ol_level.player)
		{
			ol_video_size(400, 240);
			ol_render_size(400, 240, 1);
			ol_game_draw(frame);
			memcpy(rgb, ol_game_palette(), 768);
			for (int y = 0; y < OL_WINDOW_H; y++) { for (int x = 0; x < OL_WINDOW_W; x++) { window[y * OL_WINDOW_W + x] = frame[y * 240 / OL_WINDOW_H * 400 + 42 + x * 316 / OL_WINDOW_W]; } }
			p.window = window;
			p.window_rgb = rgb;
		}
	}
	else if (!strcmp(look, "volumes")) { p.look = OL_LOOK_VOLUMES; p.title = ol_word(7600, ""); int n = 90; for (int w : { 5109, 5110, 5111, 5112, 5113 }) { p.rows.push_back({ ol_word(w, ""), "", n -= 13 }); } rows({ ol_word(7601, "") }); p.pointer_x = 500; p.pointer_y = 300; }
	else if (!strcmp(look, "options")) { p.look = OL_LOOK_OPTIONS; p.title = ol_word(7500, ""); p.rows = { { "DISABLE CUTSCENES", "OFF" }, { "SUBTITLES", "ON" }, { "PICTURES A SECOND", "OFF" }, { "SCREEN SIZE 400 X 240", "1" }, { ol_word(7711, ""), "" } }; p.row = 1; }
	else if (!strcmp(look, "levels")) { p.look = OL_LOOK_LEVELS; p.title = ol_word(5107, ""); for (int i = 0; i < ol_level_count; i++) { p.rows.push_back({ ol_levels[i].title, "" }); } p.split = ol_campaign_count; rows({ ol_word(6013, "") }); p.row = 3; }
	else { p.look = OL_LOOK_PAPER; p.title = ol_word(900, ""); p.note = "The hideout"; p.row = -1; }
	ol_menu_draw(page, p);
	FILE* f = fopen((s_out + "/menu-" + look + ".ppm").c_str(), "wb");
	if (!f) { return; }
	fprintf(f, "P6\n%d %d\n255\n", int(OL_PAGE_W), int(OL_PAGE_H));
	for (uint16_t c : page) { const uint8_t rgb8[3] = { uint8_t((c >> 11) * 255 / 31), uint8_t((c >> 5 & 63) * 255 / 63), uint8_t((c & 31) * 255 / 31) }; fwrite(rgb8, 1, 3, f); }
	fclose(f);
}

// movie <file>: all of it as fast as it goes. Its sound to film.raw, its words
// and every 100th picture to files.
static void movie(std::string path)
{
	path.resize(std::min(path.size(), path.find_last_not_of("\r\n ") + 1));
	if (!ol_film_open(path.c_str(), 44100)) { ol_log("film: refused"); return; }
	FILE* raw = fopen((s_out + "/film.raw").c_str(), "wb");
	int pictures = 0;
	unsigned long frames = 0;
	float late = 0;
	std::string words;
	while (raw && !ol_film_ended())
	{
		while (ol_film_work()) {}
		int16_t block[512 * 2] = {};
		ol_film_mix(block, 512);
		fwrite(block, 4, 512, raw);
		frames += 512;
		const float away = fabsf(float(frames) / 44100 - ol_film_seconds());
		if (away > 0.05f) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); } else { late = std::max(late, away); }  // the sound is over: by the clock
		size_t size;
		const uint8_t* jpg = ol_film_picture(&size);
		if (jpg && pictures++ % 100 == 0)
		{
			char name[40];
			snprintf(name, sizeof name, "/film%04d.jpg", pictures - 1);
			if (FILE* f = fopen((s_out + name).c_str(), "wb")) { fwrite(jpg, 1, size, f); fclose(f); }
		}
		if (words != ol_film_words()) { words = ol_film_words(); if (!words.empty()) { printf("  %.2f %s\n", ol_film_seconds(), words.c_str()); } }
		if (frames > 44100u * 900) { ol_log("film: no end"); break; }
	}
	if (raw) { fclose(raw); }
	printf("film: %d pictures, %.2f s, the sound at most %.3f s away\n", pictures, float(frames) / 44100, late);
	ol_film_close();
}

int main(int argc, char** argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc < 3) { fprintf(stderr, "outlaws <folder with the LABs> <script> [output folder]\n"); return 2; }
	if (argc > 3) { s_out = argv[3]; }
	if (!ol_files_open(argv[1])) { fprintf(stderr, "no outlaws.lab in %s\n", argv[1]); return 1; }
	FILE* script = fopen(argv[2], "r");
	if (!script) { fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
	ol_render_size(W, H, 1);
	char line[256];
	while (fgets(line, sizeof line, script))
	{
		char cmd[32] = "", name[64] = "";
		float v[5] = {};
		if (sscanf(line, "%31s %63s", cmd, name) < 1 || cmd[0] == '#') { continue; }
		const int n = sscanf(line, "%*s %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4]);
		if (!strcmp(cmd, "level"))
		{
			ol_inf_host = { has_item, nullptr, say, event, sound, ol_move_blocked };
			if (!ol_game_level(name, OL_EVERYTHING)) { return 1; }
			printf("  script: %d elevators, %d triggers, %d scrolls, %d not found\n", ol_inf_stats.elevators, ol_inf_stats.triggers, ol_inf_stats.scrolls, ol_inf_stats.missing);
			eye();
		}
		else if (!strcmp(cmd, "size")) { ol_video_size(int(v[0]), int(v[1])); ol_render_size(W, H, v[2] > 0 ? v[2] : 1); }
		else if (!strcmp(cmd, "bench"))
		{
			// The rest of the file is for ol_bench.cpp.
			std::string text;
			while (fgets(line, sizeof line, script)) { text += line; }
			if (!ol_bench_run(text.data(), s_pixels, [] { return true; })) { return 1; }
		}
		else if (!strcmp(cmd, "at") && n >= 4)
		{
			s_camera = { v[0], v[1], v[2], v[3], n > 4 ? v[4] : 0, ol_sector_at(v[0], v[1], v[2]) };
		}
		else if (!strcmp(cmd, "turn")) { s_camera.yaw += v[0]; }
		else if (!strcmp(cmd, "pitch")) { s_camera.pitch = v[0]; }
		else if (!strcmp(cmd, "shot")) { shot(name); }
		else if (!strcmp(cmd, "round"))
		{
			int views = 4;
			sscanf(line, "%*s %*s %d", &views);
			for (int i = 0; i < views; i++) { shot(std::string(name) + "_" + std::to_string(i)); s_camera.yaw += 360.f / views; }
		}
		else if (!strcmp(cmd, "stand") && n >= 3)
		{
			stand(v[0], v[1], v[2], n > 3 ? v[3] : 1e6f);
			where("stand");
		}
		else if (!strcmp(cmd, "face")) { ol_level.player->yaw = ol_player.yaw = v[0]; ol_player.pitch = v[1]; eye(); }
		else if (!strcmp(cmd, "walk")) { run(v[0], { n > 1 ? v[1] : 1, v[2], v[3] > 0, v[4] > 0, v[4] < 0 }); where("walk"); }
		else if (!strcmp(cmd, "film"))
		{
			float w[5] = { 1, 1, 0, 0, 0 };
			sscanf(line, "%*s %*s %f %f %f %f %f", &w[0], &w[1], &w[2], &w[3], &w[4]);
			for (int i = 0; i < 8; i++) { shot(std::string(name) + "_" + std::to_string(i)); run(w[0] / 8, { w[1], w[2], w[3] > 0, w[4] > 0, w[4] < 0 }); }
			where("film");
		}
		else if (!strcmp(cmd, "use")) { printf("use: %s\n", ol_move_use() ? "taken" : "nothing"); }
		else if (!strcmp(cmd, "give")) { s_items.push_back(int(v[0])); }
		else if (!strcmp(cmd, "inf"))
		{
			OlInfInfo e;
			for (int i = 0; ol_inf_info(i, &e); i++)
			{
				if (*name && strcasecmp(name, e.name)) { continue; }
				const OlSector& s = ol_level.s[e.sector];
				printf("  %d %s: %s, sector %d at %.1f %.1f..%.1f %.1f, stop %d of %d, value %.2f%s%s\n", i, e.name, e.kind, e.sector, (s.min_x + s.max_x) / 2, s.floor.y, s.ceil.y,
				       (s.min_z + s.max_z) / 2, e.stop, e.stops, e.value, e.moving ? ", moving" : "", e.locked ? ", needs an item" : "");
			}
		}
		else if (!strcmp(cmd, "play"))
		{
			char how[16] = "bad";
			sscanf(line, "%*s %*s %15s", how);
			ol_game_new();
			if (!ol_game_level(name, difficulty(how))) { return 1; }
			eye();
			status("play");
		}
		else if (!strcmp(cmd, "save"))  // save <name> [picture]: with one behind the state, as the app does it
		{
			static OlSavePicture p;
			for (int i = 0; i < 768; i++) { p.rgb[i] = uint8_t(i); }
			for (int i = 0; i < OL_SAVE_W * OL_SAVE_H; i++) { p.px[i] = uint8_t(i * 7); }
			if (!ol_save_write((s_out + "/" + name).c_str(), 1, strstr(line, " picture") ? &p : nullptr)) { ol_log("not saved"); }
			status("save");
		}
		else if (!strcmp(cmd, "load"))
		{
			OlSaveInfo i;
			const std::string path = s_out + "/" + name;
			if (ol_save_info(path.c_str(), &i) == OL_SAVE_GOOD) { ol_log("load: %s, %x, %u s, health %.2f", i.level, i.difficulty, i.seconds, i.health); }
			if (ol_save_load(path.c_str())) { eye(); status("load"); } else { ol_log("not loaded"); }
			if (!ol_level.player) { ol_game_level("MILL", OL_BAD); }  // a refused one leaves no level
		}
		else if (!strcmp(cmd, "again")) { ol_game_again(); eye(); status("again"); }
		else if (!strcmp(cmd, "sound")) { ol_sound_open(22050); s_wav = fopen((s_out + "/" + name).c_str(), "wb"); }
		else if (!strcmp(cmd, "movie")) { movie(line + 6); }
		else if (!strcmp(cmd, "music"))  // music <level's script or trk02a> <seconds> <file.raw>
		{
			float seconds = 1;
			char file[32] = "music.raw";
			sscanf(line, "%*s %*s %f %31s", &seconds, file);
			ol_music_open(argv[1], 44100);
			ol_music_volume(100);
			if (!strncasecmp(name, "trk", 3)) { ol_music_track(name); } else { ol_music_script(name); }
			FILE* f = fopen((s_out + "/" + file).c_str(), "wb");
			for (int i = 0; i < int(seconds * 44100 / 512); i++)
			{
				int16_t block[1024] = {};
				while (ol_music_work()) {}
				ol_music_mix(block, 512);
				if (f) { fwrite(block, 4, 512, f); }
			}
			if (f) { fclose(f); }
			unsigned gaps, us;
			ol_music_stats(&gaps, &us);
			ol_log("music: %u gaps, %u us of work for %.0f s", gaps, us, seconds);
		}
		else if (!strcmp(cmd, "picture")) { picture(name); }
		else if (!strcmp(cmd, "menu")) { menu(name); }
		else if (!strcmp(cmd, "status")) { status("status"); }
		else if (!strcmp(cmd, "outlaws")) { outlaws(); }
		else if (!strcmp(cmd, "sees"))
		{
			OlEnemyInfo e;
			const OlPoint from = ol_player_eye();
			for (int i = 0; ol_enemy_info(i, &e); i++)
			{
				if (!ol_sees(from, ol_player.sector, { e.x, e.y + 4, e.z })) { continue; }
				const float dx = e.x - from.x, dy = e.y + 4 - from.y, dz = e.z - from.z, d = sqrtf(dx * dx + dy * dy + dz * dz);
				const OlTrace t = ol_trace(from, ol_player.sector, { dx / d, dy / d, dz / d }, d, true);
				printf("  %d %s %s at %.1f %.1f %.1f, %.0f away; a shot: %d after %.1f, sector %d wall %d at %.1f %.1f %.1f, flags %x\n", i, e.name, e.state, e.x, e.y, e.z, d, t.kind, t.t,
				       t.sector, t.wall, t.at.x, t.at.y, t.at.z, t.wall >= 0 ? ol_level.s[t.sector].w[t.wall].flags : 0);
			}
		}
		else if (!strcmp(cmd, "immortal")) { ol_me.immortal = true; }
		else if (!strcmp(cmd, "pocket")) { ol_give(name, std::max(1, atoi(line + 7 + strlen(name) + 1))); }
		else if (!strcmp(cmd, "health")) { ol_me.health = v[0] > 0 ? v[0] : float(atof(name)); }
		else if (!strcmp(cmd, "pockets")) { for (const OlCarried& c : ol_pockets) { printf("  %s %d\n", c.item.c_str(), c.count); } }
		else if (!strcmp(cmd, "act") || !strcmp(cmd, "bot"))
		{
			// act <seconds> [pictures] [w|s|a|d run jump crouch fire other reload use weapon=n name=x]
			OlControls in = {};
			float seconds = 1;
			std::string film = "act";
			int pictures = 0, k = 0;
			for (char* word = strtok(line, " \t\r\n"); word; word = strtok(nullptr, " \t\r\n"), k++)
			{
				if (k == 1) { seconds = float(atof(word)); }
				else if (k > 1 && *word >= '0' && *word <= '9') { pictures = atoi(word); }
				else if (!strcmp(word, "w")) { in.move.forward = 1; }
				else if (!strcmp(word, "s")) { in.move.forward = -1; }
				else if (!strcmp(word, "a")) { in.move.side = -1; }
				else if (!strcmp(word, "d")) { in.move.side = 1; }
				else if (!strcmp(word, "run")) { in.move.run = true; }
				else if (!strcmp(word, "jump")) { in.move.jump = true; }
				else if (!strcmp(word, "crouch")) { in.move.crouch = true; }
				else if (!strcmp(word, "fire")) { in.hand.fire = true; }
				else if (!strcmp(word, "other")) { in.hand.other = true; }
				else if (!strcmp(word, "reload")) { in.hand.reload = true; }
				else if (!strcmp(word, "use")) { in.use = true; }
				else if (!strcmp(word, "item+")) { in.item.turn = 1; }
				else if (!strcmp(word, "item")) { in.item.use = true; }
				else if (!strcmp(word, "lamp")) { in.item.lamp = true; }
				else if (!strncmp(word, "weapon=", 7)) { in.hand.choose = atoi(word + 7); }
				else if (!strncmp(word, "name=", 5)) { film = word + 5; }
			}
			act(seconds, in, cmd[0] == 'b', film, pictures);
			status(cmd);
		}
		else if (!strcmp(cmd, "roam")) { roam(v[0], int(v[1])); }
		else if (!strcmp(cmd, "doors")) { doors(); }
		else if (!strcmp(cmd, "holes")) { holes(n > 0 && v[0] > 0 ? int(v[0]) : 45); }
		else { fprintf(stderr, "what is: %s", line); return 2; }
	}
	fclose(script);
	if (s_wav) { fclose(s_wav); }
	ol_game_free();
	ol_sound_free(true);
	ol_items_free();
	return 0;
}
