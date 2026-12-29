// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the player meets on the badge: the list of levels, the walk, the menu
// in it. With a file autorun.txt in the game's folder the app measures
// instead (ol_bench.h) and leaves; the file is renamed, so that the next
// start is a normal one.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "ol_badge.h"
#include "ol_enemy.h"
#include "ol_bench.h"
#include "ol_files.h"
#include "ol_game.h"
#include "ol_inf.h"
#include "ol_port.h"
#include "ol_sound.h"

namespace {

struct Size { int w, h; float aspect; const char* name; };
const Size s_sizes[] = { { 400, 240, 1, "400 x 240" }, { 320, 192, 1, "320 x 192" }, { 400, 200, 1.2f, "400 x 200" } };
int s_size;
bool s_show_speed = true;

void set_size(void)
{
	const Size& s = s_sizes[s_size];
	ol_video_size(s.w, s.h);
	ol_render_size(s.w, s.h, s.aspect);
}

void message(const char* head, const char* text)
{
	ol_log("%s", head);
	if (ol_pages_open()) { tpk_menu_ask("Outlaws TEST", head, text, nullptr); }
}

void loading(const char* what)
{
	if (!ol_pages_open()) { return; }
	tpk_menu_note("Loading", false);
	tpk_menu_list_show(what, nullptr, 0, -1);
	tpk_menu_note(nullptr, false);
}

bool turn(void)
{
	ol_progress();
	return !ol_leaving();
}

bool measure(void)
{
	FILE* file = fopen(OL_GAME_DIR "/autorun.txt", "rb");
	if (!file) { return false; }
	char* text = (char*)calloc(1, 8192);
	const size_t size = text ? fread(text, 1, 8191, file) : 0;
	fclose(file);
	remove(OL_GAME_DIR "/autorun-done.txt");
	rename(OL_GAME_DIR "/autorun.txt", OL_GAME_DIR "/autorun-done.txt");
	if (size < 4) { free(text); return false; }
	ol_log("Running autorun.txt, %u bytes", unsigned(size));
	const bool ok = ol_bench_run(text, ol_frame, turn);
	ol_log("The script %s", ok ? "came to its end" : "stopped early");
	free(text);
	return true;
}

// ---- The walk ----------------------------------------------------------------

// Digits of 3x5, for the speed.
void number(int value, int x, int y, int width, uint8_t colour)
{
	static const uint16_t digits[10] = { 0x7b6f, 0x2492, 0x73e7, 0x73cf, 0x5bc9, 0x79cf, 0x79ef, 0x7249, 0x7bef, 0x7bcf };
	char text[12];
	snprintf(text, sizeof text, "%d", value);
	for (const char* c = text; *c; c++, x += 8)
	{
		if (*c < '0' || *c > '9') { continue; }
		for (int i = 0; i < 15; i++)
		{
			if (!(digits[*c - '0'] >> (14 - i) & 1)) { continue; }
			for (int k = 0; k < 4; k++) { ol_frame[(y + i / 3 * 2 + k / 2) * width + x + i % 3 * 2 + k % 2] = colour; }
		}
	}
}

uint8_t brightest(const uint8_t* rgb)
{
	int best = 0, sum = -1;
	for (int i = 0; i < 256; i++) { const int s = rgb[i * 3] + rgb[i * 3 + 1] + rgb[i * 3 + 2]; if (s > sum) { sum = s; best = i; } }
	return uint8_t(best);
}

bool s_pad_was[OL_KEY_COUNT];
bool s_pad_old[OL_KEY_COUNT];  // down since before the game went on: nothing until it is let go
bool s_pad_anew = true;        // the menu was open

// True: the player wants the menu.
bool controls(OlControls& out, float seconds)
{
	ol_pad_t pad;
	int dx, dy;
	uint8_t buttons;
	ol_mouse(&dx, &dy, &buttons);
	ol_pad(&pad);
	bool down[OL_KEY_COUNT], hit[OL_KEY_COUNT];
	for (int i = 0; i < OL_KEY_COUNT; i++)
	{
		s_pad_old[i] = pad.keys[i] && (s_pad_anew || s_pad_old[i]);
		if (s_pad_old[i]) { pad.keys[i] = 0; }
		down[i] = ol_key_down(i) || pad.keys[i];
		hit[i] = ol_key_hit(i) || (pad.keys[i] && !s_pad_was[i]);
		s_pad_was[i] = pad.keys[i];
	}
	s_pad_anew = false;
	auto both = [&](int more, int less) { return float(down[more]) - float(down[less]); };
	out = {};
	out.move.forward = fmaxf(-1, fminf(1, both(OL_KEY_FORWARD, OL_KEY_BACK) + pad.ly));
	out.move.side = fmaxf(-1, fminf(1, both(OL_KEY_STEP_RIGHT, OL_KEY_STEP_LEFT) + pad.lx));
	out.move.run = down[OL_KEY_RUN];
	out.move.jump = down[OL_KEY_JUMP] || hit[OL_KEY_JUMP];
	out.move.crouch = down[OL_KEY_CROUCH];
	// A key turns slowly at first, to aim by taps.
	static float held;
	const float turning = both(OL_KEY_RIGHT, OL_KEY_LEFT);
	held = turning != 0 ? held + seconds : 0;
	const float rate = (held < 0.12f ? 60.f : 140.f) * (out.move.run ? 1.4f : 1.f);
	out.turn = (turning * rate + pad.rx * fabsf(pad.rx) * 200) * seconds + dx * 0.15f;
	out.look = (both(OL_KEY_LOOK_UP, OL_KEY_LOOK_DOWN) * 60 + pad.ry * fabsf(pad.ry) * 100) * seconds - dy * 0.1f;
	out.centre = hit[OL_KEY_CENTRE];
	out.use = hit[OL_KEY_USE];
	out.hand.fire = down[OL_KEY_FIRE] || hit[OL_KEY_FIRE] || (buttons & 1);
	out.hand.other = down[OL_KEY_FIRE2] || hit[OL_KEY_FIRE2] || (buttons & 2);
	out.hand.reload = hit[OL_KEY_RELOAD];
	out.hand.turn = int(hit[OL_KEY_NEXT]) - int(hit[OL_KEY_BEFORE]);
	for (int i = 0; i < 9; i++) { if (hit[OL_KEY_WEAPON_1 + i]) { out.hand.choose = i + 1; } }
	return hit[OL_KEY_MENU];
}

enum Next { GO_ON, LEVELS, AGAIN, NEXT_LEVEL, LEAVE };

// ---- What the player sets, kept in outlaws.cfg ---------------------------------

const char* const s_hard_names[] = { "good", "bad", "ugly" };  // the game's own words
const uint32_t s_hard_bits[] = { OL_GOOD, OL_BAD, OL_UGLY };
int s_hard = 1, s_last_level;

void settings_load(void)
{
	FILE* file = fopen(OL_GAME_DIR "/outlaws.cfg", "r");
	if (!file) { return; }
	char line[80], name[32];
	int value;
	while (fgets(line, sizeof line, file))
	{
		if (sscanf(line, "%31s %d", name, &value) != 2) { continue; }
		if (!strcmp(name, "volume")) { ol_volume_set(value); }
		else if (!strcmp(name, "picture") && value >= 0 && value < int(sizeof(s_sizes) / sizeof(*s_sizes))) { s_size = value; }
		else if (!strcmp(name, "speed")) { s_show_speed = value != 0; }
		else if (!strcmp(name, "difficulty") && value >= 0 && value < 3) { s_hard = value; }
		else if (!strcmp(name, "level") && value >= 0 && value < ol_level_count) { s_last_level = value; }
	}
	fclose(file);
}
void settings_save(void)
{
	FILE* file = fopen(OL_GAME_DIR "/outlaws.cfg", "w");
	if (!file) { return; }
	fprintf(file, "volume %d\npicture %d\nspeed %d\ndifficulty %d\nlevel %d\n", ol_volume(), s_size, int(s_show_speed), s_hard, s_last_level);
	fclose(file);
}

enum { ROW_VOLUME, ROW_PICTURE, ROW_SPEED, ROW_HARD };
void option_row(tpk_row_t& row, int which)
{
	switch (which)
	{
	case ROW_VOLUME: row = { "Sound", ol_volume_text(), true, ol_volume() == 0, "The volume keys do the same" }; break;
	case ROW_PICTURE: row = { "Picture", s_sizes[s_size].name, true, false, "How many pixels are drawn: fewer is faster" }; break;
	case ROW_SPEED: row = { "Pictures a second", s_show_speed ? "shown" : "off", true, !s_show_speed, nullptr }; break;
	default: row = { "Difficulty", s_hard_names[s_hard], true, false, "For the next level that you start here" }; break;
	}
}
void option_change(int which, int by)
{
	const int n = int(sizeof(s_sizes) / sizeof(*s_sizes));
	switch (which)
	{
	case ROW_VOLUME: ol_volume_step(by); break;
	case ROW_PICTURE: s_size = (s_size + by + n) % n; break;
	case ROW_SPEED: s_show_speed = !s_show_speed; break;
	default: s_hard = (s_hard + by + 3) % 3; break;
	}
	settings_save();
}

Next pause_menu(void)
{
	if (!ol_pages_open()) { return GO_ON; }
	s_pad_anew = true;
	int row = 0;
	for (;;)
	{
		tpk_row_t rows[8] = { { "Go on", nullptr, false, false, nullptr }, {}, {}, {}, { "Start this level again", nullptr, false, false, nullptr },
			                  { "Another level", nullptr, false, false, nullptr }, { "Keys", nullptr, false, false, nullptr },
			                  { "Leave the game", nullptr, false, false, nullptr } };
		for (int i = 0; i < 3; i++) { option_row(rows[1 + i], i); }
		const tpk_did_t did = tpk_menu_list("Outlaws", rows, 8, &row);
		if (did == TPK_BACK || did == TPK_CLOSE) { return GO_ON; }
		if (row >= 1 && row <= 3) { option_change(row - 1, did == TPK_LEFT ? -1 : 1); continue; }
		if (did != TPK_CHOOSE) { continue; }
		if (row == 0) { return GO_ON; }
		if (row == 4) { return AGAIN; }
		if (row == 5) { return LEVELS; }
		if (row == 6) { if (tpk_menu_keys() == TPK_CLOSE) { return GO_ON; } continue; }
		return LEAVE;
	}
}

// again: with what was in the pockets when this level began.
Next play(const OlLevelName& level, bool again)
{
	loading(level.title);
	ol_sound_open(ol_sound_out_start());
	if (!(again ? ol_game_again() : ol_game_level(level.file, s_hard_bits[s_hard])))
	{
		message("This level is not on the card", "Copy the game's files again: README.md tells which.");
		return LEVELS;
	}
	set_size();
	ol_pages_close();
	s_pad_anew = true;
	uint64_t last = ol_time_us(), second = last;
	int pictures = 0, speed = 0;
	bool fired = true;
	// Ten seconds of play are a line in the log.
	uint64_t line = last;
	ol_bench_begin(level.file);
	while (turn())
	{
		const uint64_t now = ol_time_us();
		const float seconds = fminf(float(now - last) * 1e-6f, 0.2f);
		last = now;
		OlControls in;
		if (controls(in, seconds))
		{
			const Next next = pause_menu();
			if (next != GO_ON) { return next; }
			if (ol_volume_changed()) { settings_save(); }
			set_size();
			ol_pages_close();
			line = last = ol_time_us();
			ol_bench_begin(level.file);
			continue;
		}
		const uint32_t from = ol_clock();
		ol_game_tick(in, seconds);
		const OlGameState state = ol_game_state();
		if (state != OL_PLAYS)
		{
			ol_game_note(state == OL_DEAD ? "Fire: start this level again" : "Fire: on to the next level");
			if (in.hand.fire && !fired) { return state == OL_DEAD ? AGAIN : NEXT_LEVEL; }
		}
		fired = in.hand.fire;
		const uint32_t game = ol_clock() - from;
		ol_game_draw(ol_frame);
		ol_bench_add(game, ol_game_camera());
		if (now - line > 10000000)
		{
			ol_bench_end();
			uint32_t total, longest;
			ol_sound_out_stats(&total, &longest);
			const OlEnemyCount c = ol_enemy_count();
			ol_log("  sound: %u us of 10 s, one block %u at most; %u KB of effects; outlaws %d of %d, awake %d", unsigned(total), unsigned(longest), ol_sound_bytes() >> 10, c.alive,
			       c.all, c.awake);
			ol_bench_begin(level.file);
			line = now;
		}
		pictures++;
		if (now - second >= 1000000)
		{
			speed = int(pictures * 1e6f / float(now - second) + 0.5f);
			second = now;
			pictures = 0;
		}
		const uint8_t* rgb = ol_game_palette();
		if (s_show_speed) { number(speed, 4, 4, s_sizes[s_size].w, brightest(rgb)); }
		ol_video_show(ol_frame, rgb);
		// The panel shows 60 a second.
		const uint64_t spent = ol_time_us() - now;
		if (spent < 16000) { ol_sleep_ms(unsigned(16600 - spent) / 1000); }
	}
	return LEAVE;
}

// ---- The list of levels --------------------------------------------------------

int choose_level(int at)
{
	if (!ol_pages_open()) { return -1; }
	int row = at;
	static tpk_row_t rows[40];
	for (;;)
	{
		int n = 0;
		for (; n < ol_level_count && n < 28; n++)
		{
			const bool there = ol_file_exists((std::string(ol_levels[n].file) + ".LVT").c_str());
			rows[n] = { ol_levels[n].title, there ? (n < ol_campaign_count ? nullptr : "extra") : "not on the card", false, true, nullptr };
		}
		const int options = n;
		for (int i = 0; i < 4; i++) { option_row(rows[n++], i); }
		rows[n++] = { "Keys", nullptr, false, false, nullptr };
		rows[n++] = { "Leave the game", nullptr, false, false, nullptr };
		const tpk_did_t did = tpk_menu_list("Choose a level", rows, n, &row);
		if (did == TPK_CLOSE || ol_leaving()) { return -1; }
		if (row >= options && row < options + 4) { if (did != TPK_BACK) { option_change(row - options, did == TPK_LEFT ? -1 : 1); } continue; }
		if (did == TPK_BACK) { row = n - 1; continue; }  // to "Leave the game"
		if (did != TPK_CHOOSE) { continue; }
		if (row < options) { return row; }
		if (row == options + 4) { if (tpk_menu_keys() == TPK_CLOSE) { return -1; } continue; }
		return -1;
	}
}

}  // namespace

extern "C" void ol_app_run(bool card)
{
	if (!card)
	{
		message("There is no SD card", "Put in the card with the folder " OL_FOLDER " and start again.");
		return;
	}
	if (!ol_files_open(OL_GAME_DIR))
	{
		message("The game's files are not on the card", "Copy tanmatsu.lab, or the .lab files of the game,\nto the folder " OL_FOLDER " on the SD card.");
		return;
	}
	ol_inf_host = { nullptr, nullptr, nullptr, nullptr, nullptr, ol_move_blocked };
	set_size();
	if (measure()) { return; }
	settings_load();
	Next next = LEVELS;
	while (!ol_leaving() && next != LEAVE)
	{
		if (next == NEXT_LEVEL && s_last_level + 1 < ol_campaign_count) { s_last_level++; }
		else if (next != AGAIN)
		{
			const int level = choose_level(s_last_level);
			if (level < 0) { break; }
			s_last_level = level;
			ol_game_new();  // a level from the list begins with the first pockets
		}
		settings_save();
		next = play(ol_levels[s_last_level], next == AGAIN);
	}
	if (ol_volume_changed()) { settings_save(); }
}
