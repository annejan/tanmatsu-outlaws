// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the player meets on the badge: the start menu, the game, the menu in
// it, the savegames.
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

#include "ol_badge.h"
#include "ol_enemy.h"
#include "ol_bench.h"
#include "ol_files.h"
#include "ol_game.h"
#include "ol_inf.h"
#include "ol_level.h"
#include "ol_music.h"
#include "ol_port.h"
#include "ol_save.h"
#include "ol_sound.h"
#include "ol_things.h"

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
	if (ol_pages_open()) { tpk_menu_ask(OL_TITLE, head, text, nullptr); }
}

void wait_page(const char* what, const char* note)
{
	if (!ol_pages_open()) { return; }
	tpk_menu_note(note, false);
	tpk_menu_list_show(what, nullptr, 0, -1);
	tpk_menu_note(nullptr, false);
}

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

enum Next { GO_ON, START_MENU, NEW_GAME, LOAD, AGAIN, NEXT_LEVEL, LEAVE };

// ---- What the player sets, kept in outlaws.cfg ---------------------------------

const char* const s_hard_names[] = { "good", "bad", "ugly" };  // the game's own words
const uint32_t s_hard_bits[] = { OL_GOOD, OL_BAD, OL_UGLY };
int s_hard = 1, s_last_level;
int s_music = 50;
char s_music_text[8];
void music_set(int percent) { s_music = percent < 0 ? 0 : percent > 100 ? 100 : percent; ol_music_volume(s_music); }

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
		else if (!strcmp(name, "music")) { music_set(value); }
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
	fprintf(file, "volume %d\nmusic %d\npicture %d\nspeed %d\ndifficulty %d\nlevel %d\n", ol_volume(), s_music, s_size, int(s_show_speed), s_hard, s_last_level);
	fclose(file);
}

enum { ROW_VOLUME, ROW_MUSIC, ROW_PICTURE, ROW_SPEED, ROW_HARD };
void option_row(tpk_row_t& row, int which)
{
	switch (which)
	{
	case ROW_VOLUME: row = { "Sound", ol_volume_text(), true, ol_volume() == 0, "The volume keys do the same" }; break;
	case ROW_MUSIC:
		snprintf(s_music_text, sizeof s_music_text, "%d", s_music);
		row = { "Music", s_music ? s_music_text : "off", true, s_music == 0, "Needs the tracks in the folder " OL_FOLDER "/music" };
		break;
	case ROW_PICTURE: row = { "Picture", s_sizes[s_size].name, true, false, "How many pixels are drawn: fewer is faster" }; break;
	case ROW_SPEED: row = { "Pictures a second", s_show_speed ? "shown" : "off", true, !s_show_speed, nullptr }; break;
	default: row = { "Difficulty", s_hard_names[s_hard], true, false, "For the next game or level that you start here" }; break;
	}
}
void option_change(int which, int by)
{
	const int n = int(sizeof(s_sizes) / sizeof(*s_sizes));
	switch (which)
	{
	case ROW_VOLUME: ol_volume_step(by); break;
	case ROW_MUSIC: music_set(s_music + by * 10); break;
	case ROW_PICTURE: s_size = (s_size + by + n) % n; break;
	case ROW_SPEED: s_show_speed = !s_show_speed; break;
	default: s_hard = (s_hard + by + 3) % 3; break;
	}
	settings_save();
}

// ---- Savegames: save0 is written by the game itself, the others by the player ----

const int SAVES = 9;
std::string save_path(int n) { return std::string(OL_GAME_DIR "/save") + char('0' + n) + ".ols"; }
std::string s_load;  // what LOAD loads

const char* title_of(const char* level)
{
	for (int i = 0; i < ol_level_count; i++) { if (!strcasecmp(ol_levels[i].file, level)) { return ol_levels[i].title; } }
	return level;
}

struct Saves {
	OlSaveInfo info[SAVES] = {};
	OlSaveKind kind[SAVES];
	std::string text[SAVES];
	int newest = -1;
	uint32_t number = 0;  // for the next one
	Saves()
	{
		for (int i = 0; i < SAVES; i++)
		{
			kind[i] = ol_save_info(save_path(i).c_str(), &info[i]);
			if (kind[i] != OL_SAVE_GOOD) { text[i] = kind[i] == OL_SAVE_NONE ? "(empty)" : "(of another version)"; continue; }
			int hard = 0;
			while (hard < 2 && s_hard_bits[hard] != info[i].difficulty) { hard++; }
			text[i] = std::string(title_of(info[i].level)) + ", " + s_hard_names[hard] + ", " + std::to_string(info[i].seconds / 60) + " min";
			if (newest < 0 || info[i].number > info[newest].number) { newest = i; }
			if (info[i].number >= number) { number = info[i].number + 1; }
		}
	}
};

bool can_save(void) { return ol_level.player && !ol_me.dead && ol_game_state() == OL_PLAYS; }

// So that "Go on" of the start menu goes on from here.
void save_by_itself(void)
{
	if (!can_save()) { return; }
	const Saves saves;
	// Nobody chose to write over a game of another version: it goes aside.
	if (saves.kind[0] == OL_SAVE_OTHER) { rename(save_path(0).c_str(), OL_GAME_DIR "/save0-other.ols"); }
	ol_save_write(save_path(0).c_str(), saves.number);
}

// CHOOSE: done, BACK, or CLOSE. For saving without the game's own place.
tpk_did_t choose_save(bool to_save)
{
	const Saves saves;
	const int first = to_save ? 1 : 0;
	// Loading begins at the newest one, saving at a free place or the oldest one.
	int row = to_save ? 0 : saves.newest < 0 ? 0 : saves.newest;
	for (int i = 1; to_save && i < SAVES; i++)
	{
		if (saves.kind[i] == OL_SAVE_NONE) { row = i - first; break; }
		if (saves.kind[i] == OL_SAVE_GOOD && saves.info[i].number < saves.info[row + first].number) { row = i - first; }
	}
	for (;;)
	{
		static const char* const names[SAVES] = { "Automatic", "Place 1", "Place 2", "Place 3", "Place 4", "Place 5", "Place 6", "Place 7", "Place 8" };
		tpk_row_t rows[SAVES];
		for (int i = first; i < SAVES; i++)
		{
			rows[i - first] = { names[i], saves.text[i].c_str(), false, saves.kind[i] != OL_SAVE_GOOD, i ? nullptr : "Written at the start of a level and when you leave the game" };
		}
		const tpk_did_t did = tpk_menu_list(to_save ? "Save the game" : "Load a game", rows, SAVES - first, &row);
		if (did == TPK_CLOSE || ol_leaving()) { return TPK_CLOSE; }
		if (did == TPK_BACK) { return did; }
		if (did != TPK_CHOOSE) { continue; }
		const int at = row + first;
		if (!to_save)
		{
			if (saves.kind[at] != OL_SAVE_GOOD)
			{
				tpk_menu_note(saves.kind[at] == OL_SAVE_NONE ? "There is no game in this place" : "This version cannot read that game", true);
				continue;
			}
			s_load = save_path(at);
			return did;
		}
		if (saves.kind[at] != OL_SAVE_NONE && tpk_menu_ask("Save the game", "Write over this game?", saves.text[at].c_str(), "Yes, write over it") != TPK_CHOOSE) { continue; }
		wait_page("Save the game", "Saving");
		const bool ok = ol_save_write(save_path(at).c_str(), saves.number);
		tpk_menu_note(ok ? "Saved" : "NOT saved: is the card full?", !ok);
		return did;
	}
}

Next pause_menu(void)
{
	if (!ol_pages_open()) { return GO_ON; }
	s_pad_anew = true;
	int row = 0;
	enum { GO, SAVE, LOADS, OPTIONS, START_AGAIN = OPTIONS + 4, TO_START, KEYS, OUT, ROWS };
	for (;;)
	{
		tpk_row_t rows[ROWS] = {};
		rows[GO] = { "Go on", nullptr, false, false, nullptr };
		rows[SAVE] = { "Save the game", can_save() ? nullptr : "not now", false, true, nullptr };
		rows[LOADS] = { "Load a game", nullptr, false, false, nullptr };
		for (int i = 0; i < 4; i++) { option_row(rows[OPTIONS + i], i); }
		rows[START_AGAIN] = { "Start this level again", nullptr, false, false, nullptr };
		rows[TO_START] = { "Back to the start menu", nullptr, false, false, "The game is saved by itself" };
		rows[KEYS] = { "Keys", nullptr, false, false, nullptr };
		rows[OUT] = { "Leave the game", nullptr, false, false, "The game is saved by itself" };
		const tpk_did_t did = tpk_menu_list("Outlaws", rows, ROWS, &row);
		if (did == TPK_BACK || did == TPK_CLOSE) { return GO_ON; }
		if (row >= OPTIONS && row < OPTIONS + 4) { option_change(row - OPTIONS, did == TPK_LEFT ? -1 : 1); continue; }
		if (did != TPK_CHOOSE) { continue; }
		switch (row)
		{
		case GO: return GO_ON;
		case SAVE:
			if (!can_save()) { break; }
			switch (choose_save(true)) { case TPK_CHOOSE: row = GO; break; case TPK_CLOSE: return GO_ON; default: break; }
			break;
		case LOADS:
			switch (choose_save(false)) { case TPK_CHOOSE: return LOAD; case TPK_CLOSE: return GO_ON; default: break; }
			break;
		case START_AGAIN: return AGAIN;
		case TO_START: return START_MENU;
		case KEYS: if (tpk_menu_keys() == TPK_CLOSE) { return GO_ON; } break;
		default: return LEAVE;
		}
	}
}

// how: LOAD, AGAIN (with what was in the pockets when this level began), or
// anything else for a level from its start.
Next play_level(Next how)
{
	const OlLevelName& level = ol_levels[s_last_level];
	wait_page(level.title, "Loading");
	if (how == LOAD)
	{
		if (!ol_save_load(s_load.c_str()))
		{
			message("This game cannot be loaded", "The file is damaged, or it was made with other files of the game.");
			return START_MENU;
		}
		for (int i = 0; i < ol_level_count; i++) { if (ol_level.name == ol_levels[i].file) { s_last_level = i; } }
	}
	else if (!(how == AGAIN ? ol_game_again() : ol_game_level(level.file, s_hard_bits[s_hard])))
	{
		message("This level is not on the card", "Copy the game's files again: README.md tells which.");
		return START_MENU;
	}
	if (how != LOAD && how != AGAIN) { save_by_itself(); }
	settings_save();
	set_size();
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
			const Next next = pause_menu();
			if (next != GO_ON) { return next; }
			if (ol_volume_changed()) { settings_save(); }
			set_size();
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
		if (s_show_speed) { number(speed, 4, 4, s_sizes[s_size].w, brightest(rgb)); }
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
		if (!ol_leaving() && can_save()) { wait_page("Outlaws", "Saving"); }
		save_by_itself();
		ol_game_free();
	}
	return next;
}

// ---- The start -----------------------------------------------------------------

tpk_did_t choose_level(void)
{
	int row = s_last_level;
	static tpk_row_t rows[40];
	for (;;)
	{
		int n = 0;
		for (; n < ol_level_count && n < 40; n++)
		{
			const bool there = ol_file_exists((std::string(ol_levels[n].file) + ".LVT").c_str());
			rows[n] = { ol_levels[n].title, there ? (n < ol_campaign_count ? nullptr : "extra") : "not on the card", false, true, nullptr };
		}
		const tpk_did_t did = tpk_menu_list("Choose a level", rows, n, &row);
		if (did == TPK_CLOSE || ol_leaving()) { return TPK_CLOSE; }
		if (did == TPK_BACK) { return did; }
		if (did == TPK_CHOOSE) { s_last_level = row; return did; }
	}
}

Next start_menu(void)
{
	if (!ol_pages_open()) { return LEAVE; }
	ol_music_track("trk03a");  // as in the original
	enum { GO, NEW, LOADS, LEVEL, OPTIONS, KEYS = OPTIONS + 5, OUT, ROWS };
	const Saves saves;
	int row = saves.newest < 0 ? NEW : GO;
	for (;;)
	{
		tpk_row_t rows[ROWS] = {};
		rows[GO] = { "Go on", saves.newest < 0 ? "(no game yet)" : saves.text[saves.newest].c_str(), false, saves.newest < 0, "With the game that was saved last" };
		rows[NEW] = { "New game", nullptr, false, false, nullptr };
		rows[LOADS] = { "Load a game", nullptr, false, false, nullptr };
		rows[LEVEL] = { "Choose a level", nullptr, false, false, "Any level, also the extra ones, with the first pockets" };
		for (int i = 0; i < 5; i++) { option_row(rows[OPTIONS + i], i); }
		rows[KEYS] = { "Keys", nullptr, false, false, nullptr };
		rows[OUT] = { "Leave", nullptr, false, false, nullptr };
		const tpk_did_t did = tpk_menu_list("Outlaws", rows, ROWS, &row);
		if (did == TPK_CLOSE || ol_leaving()) { return LEAVE; }
		if (did == TPK_BACK) { row = OUT; continue; }
		if (row >= OPTIONS && row < KEYS) { option_change(row - OPTIONS, did == TPK_LEFT ? -1 : 1); continue; }
		if (did != TPK_CHOOSE) { continue; }
		switch (row)
		{
		case GO:
			if (saves.newest < 0) { row = NEW; break; }
			s_load = save_path(saves.newest);
			return LOAD;
		case NEW: s_last_level = 0; return NEW_GAME;
		case LOADS:
			switch (choose_save(false)) { case TPK_CHOOSE: return LOAD; case TPK_CLOSE: return LEAVE; default: break; }
			break;
		case LEVEL:
			switch (choose_level()) { case TPK_CHOOSE: return NEW_GAME; case TPK_CLOSE: return LEAVE; default: break; }
			break;
		case KEYS: if (tpk_menu_keys() == TPK_CLOSE) { return LEAVE; } break;
		default: return LEAVE;
		}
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
#ifndef OL_RELEASE
	if (measure()) { return; }
#endif
	if (start_check()) { return; }
	music_set(s_music);
	settings_load();
	const int rate = ol_sound_out_start();
	ol_sound_open(rate);
	if (rate) { ol_music_open(OL_GAME_DIR, rate); }
	Next next = START_MENU;
	while (!ol_leaving() && next != LEAVE)
	{
		if (next == NEXT_LEVEL)
		{
			if (s_last_level + 1 >= ol_campaign_count) { next = START_MENU; continue; }
			s_last_level++;
		}
		if (next == START_MENU) { next = start_menu(); continue; }
		if (next == NEW_GAME) { ol_game_new(); }
		next = play(next);
	}
	if (ol_volume_changed()) { settings_save(); }
}
