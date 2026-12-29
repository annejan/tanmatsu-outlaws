// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The menus of 0.1.0, from the port kit. They serve a card that was made by the
// tools of 0.1.0, without the pictures of the game's own menus, and the message
// that files are missing. The pages are open when these are called.
#include "ol_app.h"

#include <stdio.h>

#include "ol_badge.h"
#include "ol_files.h"
#include "ol_game.h"

void plain_message(const char* head, const char* text)
{
	tpk_menu_ask(OL_TITLE, head, text, nullptr);
}

void plain_wait_page(const char* what, const char* note)
{
	tpk_menu_note(note, false);
	tpk_menu_list_show(what, nullptr, 0, -1);
	tpk_menu_note(nullptr, false);
}

namespace {

char s_music_text[8];
enum { ROW_VOLUME, ROW_MUSIC, ROW_PICTURE, ROW_SPEED, ROW_HARD };
void option_row(tpk_row_t& row, int which)
{
	switch (which)
	{
	case ROW_VOLUME: row = { "Sound", ol_volume_text(), true, ol_volume() == 0, "The volume keys do the same" }; break;
	case ROW_MUSIC:
		snprintf(s_music_text, sizeof s_music_text, "%d", s_set.music);
		row = { "Music", s_set.music ? s_music_text : "off", true, s_set.music == 0, "Needs the tracks in the folder " OL_FOLDER "/music" };
		break;
	case ROW_PICTURE: row = { "Picture", s_sizes[s_set.size].name, true, false, "How many pixels are drawn: fewer is faster" }; break;
	case ROW_SPEED: row = { "Pictures a second", s_set.speed ? "shown" : "off", true, !s_set.speed, nullptr }; break;
	default: row = { "Difficulty", s_hard_names[s_set.hard], true, false, "For the next game or level that you start here" }; break;
	}
}
void option_change(int which, int by)
{
	const int n = s_size_count;
	switch (which)
	{
	case ROW_VOLUME: ol_volume_step(by); break;
	case ROW_MUSIC: s_set.music = s_set.music + by * 10 < 0 ? 0 : s_set.music + by * 10 > 100 ? 100 : s_set.music + by * 10; settings_use(); break;
	case ROW_PICTURE: s_set.size = (s_set.size + by + n) % n; break;
	case ROW_SPEED: s_set.speed = !s_set.speed; break;
	default: s_set.hard = (s_set.hard + by + 3) % 3; break;
	}
	settings_save();
}

// CHOOSE: done, BACK, or CLOSE. For saving without the game's own place.
tpk_did_t choose_save(bool to_save)
{
	const Saves saves;
	const int first = to_save ? 1 : 0;
	// Loading begins at the newest one, saving at a free place or the oldest one.
	int row = to_save ? saves.place() - first : saves.newest < 0 ? 0 : saves.newest;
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
		plain_wait_page("Save the game", "Saving");
		const bool ok = save_to(at, saves.number);
		tpk_menu_note(ok ? "Saved" : "NOT saved: is the card full?", !ok);
		return did;
	}
}

tpk_did_t choose_level(void)
{
	int row = s_set.level;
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
		if (did == TPK_CHOOSE) { s_set.level = row; return did; }
	}
}

}  // namespace

Next plain_pause_menu(void)
{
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

Next plain_start_menu(void)
{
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
		case NEW: s_set.level = 0; return NEW_STORY;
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
