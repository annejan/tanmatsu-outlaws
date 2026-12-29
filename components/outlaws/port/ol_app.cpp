// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The app on the badge: levels one after the other, with the menus, the films
// and the savegames around them.
//
// Two files in the game's folder start something else, once. autorun.txt, not
// in a release: a script that measures (ol_bench.h). startcheck.txt, a number
// of seconds: the first level is shown without a sound, startcheck-done.txt
// says how that went, and the app leaves.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>

#include "ol_app.h"
#include "ol_badge.h"
#include "ol_enemy.h"
#include "ol_bench.h"
#include "ol_files.h"
#include "ol_game.h"
#include "ol_inf.h"
#include "ol_level.h"
#include "ol_menu.h"
#include "ol_music.h"
#include "ol_port.h"
#include "ol_sound.h"
#include "ol_story.h"
#include "ol_things.h"

namespace {

bool turn(void)
{
	ol_progress();
	return !ol_leaving();
}

#ifndef OL_RELEASE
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
#endif

bool start_check(void)
{
	FILE* file = fopen(OL_GAME_DIR "/startcheck.txt", "r");
	if (!file) { return false; }
	int seconds = 10;
	if (fscanf(file, "%d", &seconds) != 1 || seconds < 1 || seconds > 600) { seconds = 10; }
	fclose(file);
	remove(OL_GAME_DIR "/startcheck.txt");
	const uint64_t start = ol_time_us();
	ol_game_new();
	const bool loaded = ol_game_level(ol_levels[0].file, OL_BAD);
	const unsigned load = unsigned((ol_time_us() - start) / 1000);
	int pictures = 0;
	uint64_t last = ol_time_us();
	const uint64_t end = last + seconds * 1000000ull;
	while (loaded && last < end && turn())
	{
		const uint64_t now = ol_time_us();
		ol_game_tick({}, fminf(float(now - last) * 1e-6f, 0.2f));
		last = now;
		ol_game_draw(ol_frame);
		ol_video_show(ol_frame, ol_game_palette());
		pictures++;
	}
	OlMachine m;
	ol_machine(&m, false);
	file = fopen(OL_GAME_DIR "/startcheck-done.txt", "w");
	if (file)
	{
		fprintf(file, "version %s\nlevel %s in %u ms\npictures %d in %d s\nfree internal %u, PSRAM %u\nstack never used %u\n", ol_version(), loaded ? "loaded" : "NOT loaded", load, pictures,
		        seconds, m.internal, m.psram, m.stack);
		fclose(file);
	}
	ol_game_free();
	return true;
}

// ---- The game ----------------------------------------------------------------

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
	static uint8_t mouse_old;  // as s_pad_old, for a click in a menu
	mouse_old = uint8_t(buttons & (s_pad_anew ? 0xff : mouse_old));
	buttons = uint8_t(buttons & ~mouse_old);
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
	out.item.turn = int(hit[OL_KEY_ITEM_NEXT]) - int(hit[OL_KEY_ITEM_BEFORE]);
	out.item.use = hit[OL_KEY_ITEM_USE];
	out.item.lamp = hit[OL_KEY_LAMP];
	for (int i = 0; i < 9; i++) { if (hit[OL_KEY_WEAPON_1 + i]) { out.hand.choose = i + 1; } }
	return hit[OL_KEY_MENU];
}

void show_films(const char* before_level)
{
	if (!s_set.films) { return; }
	for (const std::string& name : ol_story_films(before_level)) { if (!ol_leaving()) { film_show(name); } }
}

// how: LOAD, AGAIN (with what was in the pockets when this level began), or
// anything else for a level from its start.
Next play_level(Next how)
{
	const OlLevelName& level = ol_levels[s_set.level];
	wait_page(level.title, true);
	if (how == LOAD)
	{
		if (!ol_save_load(s_load.c_str()))
		{
			message(ol_word(6112, "This game cannot be loaded"), "The file is damaged, or it was made with other files of the game.");
			return START_MENU;
		}
		for (int i = 0; i < ol_level_count; i++) { if (ol_level.name == ol_levels[i].file) { s_set.level = i; } }
	}
	else if (!(how == AGAIN ? ol_game_again() : ol_game_level(level.file, s_hard_bits[s_set.hard])))
	{
		message(ol_word(6110, "This level is not on the card"), "Copy the game's files again: README.md tells which.");
		return START_MENU;
	}
	if (how != LOAD && how != AGAIN) { save_by_itself(); }
	settings_save();
	// The level is there and saved: who leaves during the film goes on behind it.
	if (how == NEW_STORY && s_set.films) { film_show("op_cr"); }  // the opening credits: not in the list
	if (how == NEW_STORY || how == NEXT_LEVEL) { show_films(level.file); }
	set_size();
	ol_menu_close();
	ol_pages_close();
	s_pad_anew = true;
	uint64_t last = ol_time_us(), second = last;
	int pictures = 0, speed = 0;
	bool fired = true;
	// Ten seconds of play are a line in the log.
	uint64_t line = last;
	ol_bench_begin(ol_level.name.c_str());
	while (turn())
	{
		const uint64_t now = ol_time_us();
		const float seconds = fminf(float(now - last) * 1e-6f, 0.2f);
		last = now;
		OlControls in;
		if (controls(in, seconds))
		{
			s_pad_anew = true;
			const Next next = pause_menu();
			if (next != GO_ON) { return next; }
			if (ol_volume_changed()) { settings_save(); }
			set_size();
			ol_menu_close();
			ol_pages_close();
			line = last = ol_time_us();
			ol_bench_begin(ol_level.name.c_str());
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
			unsigned gaps, music;
			ol_music_stats(&gaps, &music);
			const OlEnemyCount c = ol_enemy_count();
			ol_log("  sound: %u us of 10 s, one block %u at most; %u KB of effects; outlaws %d of %d, awake %d", unsigned(total), unsigned(longest), ol_sound_bytes() >> 10, c.alive,
			       c.all, c.awake);
			ol_log("  music: %u us of 10 s, %u gaps", music, gaps);
			ol_bench_begin(ol_level.name.c_str());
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
		if (s_set.speed) { number(speed, 4, 4, s_sizes[s_set.size].w, brightest(rgb)); }
		ol_video_show(ol_frame, rgb);
		// The panel shows 60 a second.
		const uint64_t spent = ol_time_us() - now;
		if (spent < 16000) { ol_sleep_ms(unsigned(16600 - spent) / 1000); }
	}
	return LEAVE;
}

Next play(Next how)
{
	const Next next = play_level(how);
	if (next == START_MENU || next == LEAVE)
	{
		// The power button leaves no time for a page.
		if (!ol_leaving() && can_save()) { wait_page("Outlaws", false); }
		save_by_itself();
		ol_game_free();
	}
	return next;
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
#ifndef OL_RELEASE
	if (measure()) { return; }
#endif
	if (start_check()) { return; }
	settings_load();
	struct stat films;
	if (!stat(OL_GAME_DIR "/films", &films)) { ol_jpeg_open(); }
	const int rate = ol_sound_out_start();
	ol_sound_open(rate);
	if (rate) { ol_music_open(OL_GAME_DIR, rate); }
	Next next = START_MENU;
	while (!ol_leaving() && next != LEAVE)
	{
		if (next == NEXT_LEVEL)
		{
			if (s_set.level + 1 >= ol_campaign_count)
			{
				// Only the end of the campaign has films; an extra level has none.
				if (s_set.level + 1 == ol_campaign_count) { show_films(""); }
				next = START_MENU;
				continue;
			}
			s_set.level++;
		}
		if (next == START_MENU) { next = start_menu(); continue; }
		if (next == NEW_GAME || next == NEW_STORY) { ol_game_new(); }
		next = play(next);
	}
	ol_menu_close();
	if (ol_volume_changed()) { settings_save(); }
}
