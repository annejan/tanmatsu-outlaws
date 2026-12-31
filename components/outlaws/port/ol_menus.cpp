// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game's own menus (ol_menu.h draws them), asked by keys, gamepad or
// mouse. Without their pictures on the card: ol_plain_menus.cpp.
#include "ol_app.h"

#include <algorithm>
#include <memory>

#include "ol_act.h"
#include "ol_badge.h"
#include "ol_files.h"
#include "ol_game.h"
#include "ol_menu.h"
#include "ol_music.h"
#include "ol_port.h"
extern "C" {
#include "tpk_menu_port.h"
}

namespace {

enum Did { CHOOSE, LEFT, RIGHT, SLIDE, BACK, CLOSE, CHANGED };  // CHANGED: a value changed, make the rows anew
int s_slid;  // SLIDE: to these percent

bool changes(const OlRow& r) { return r.percent >= 0 || !r.value.empty(); }

// The next row that can be chosen, round the ends.
void go(OlPage& p, int by)
{
	const int n = int(p.rows.size());
	for (int i = p.row + by, k = 0; k < n; i += by, k++)
	{
		i = (i + n) % n;
		if (!p.rows[i].dim) { p.row = i; return; }
	}
}

// From one list to the other, on the page with two.
void go_across(OlPage& p, int by)
{
	const int last = int(p.rows.size()) - 1;
	const bool second = p.row >= p.split;
	if (p.row == last || second == (by > 0)) { return; }
	const int to = second ? std::min(p.row - p.split, p.split - 1) : std::min(p.row + p.split, last - 1);
	if (!p.rows[to].dim) { p.row = to; }
}

void show(OlPage& p)
{
	p.pointer_x = act_pointer ? act_x : -1;
	p.pointer_y = act_y;
	uint16_t* page = ol_page();
	ol_menu_draw(page, p);
	ol_page_show(page);
}

// Until the player does something with the chosen row. moved: null, or called
// when another row is chosen.
Did ask(OlPage& p, void (*moved)(OlPage&) = nullptr)
{
	p.row = std::clamp(p.row, 0, int(p.rows.size()) - 1);
	if (p.rows[p.row].dim) { go(p, 1); }
	int seen = -1;
	for (bool draw = true;;)
	{
		if (seen != p.row) { seen = p.row; draw = true; if (moved) { moved(p); } }
		if (draw) { show(p); draw = false; }
		if (ol_leaving()) { return CLOSE; }
		const Act act = act_next();
		OlRow& r = p.rows[p.row];
		switch (act)
		{
		case ACT_UP: go(p, -1); draw = true; break;
		case ACT_DOWN: go(p, 1); draw = true; break;
		case ACT_LEFT: case ACT_RIGHT:
			if (changes(r)) { return act == ACT_LEFT ? LEFT : RIGHT; }
			if (p.look == OL_LOOK_LEVELS) { go_across(p, act == ACT_LEFT ? -1 : 1); }
			draw = true;
			break;
		case ACT_CHOOSE:
			if (r.percent < 0) { return changes(r) ? RIGHT : CHOOSE; }
			break;
		case ACT_BACK: return BACK;
		case ACT_CLOSE: case ACT_POWER: return CLOSE;
		case ACT_VOLUME: return CHANGED;
		case ACT_POINT: case ACT_DRAG: case ACT_CLICK:
		{
			const int at = ol_menu_at(p, act_x, act_y);
			draw = true;
			if (act == ACT_DRAG && r.percent >= 0) { s_slid = ol_menu_percent_at(p, p.row, act_x); return SLIDE; }
			if (at < 0 || p.rows[at].dim) { break; }
			p.row = at;
			if (act != ACT_CLICK) { break; }
			if (p.rows[at].percent >= 0) { s_slid = ol_menu_percent_at(p, at, act_x); return SLIDE; }
			return changes(p.rows[at]) ? RIGHT : CHOOSE;
		}
		default: break;
		}
	}
}

void add(OlPage& p, int word, const char* otherwise, bool dim = false) { p.rows.push_back({ ol_word(word, otherwise), "", -1, dim }); }

// ---- Options --------------------------------------------------------------------

Did volumes(void)
{
	OlPage p;
	p.look = OL_LOOK_VOLUMES;
	p.title = ol_word(7600, "VOLUME CONTROL");
	for (;;)
	{
		int* const percents[] = { nullptr, &s_set.movie, &s_set.effects, &s_set.taunts, &s_set.music };
		p.rows.clear();
		for (int i = 0; i < 5; i++) { p.rows.push_back({ ol_word(5109 + i, "Volume"), "", percents[i] ? *percents[i] : ol_volume() }); }
		add(p, 7601, "ACCEPT");
		const Did did = ask(p);
		if (did == CHANGED) { continue; }
		if (did == CHOOSE || did == BACK || did == CLOSE) { settings_save(); return did; }
		int* percent = percents[p.row];
		if (!percent)
		{
			if (did == SLIDE) { ol_volume_set(s_slid); } else { ol_volume_step(did == LEFT ? -1 : 1); }
			continue;
		}
		*percent = did == SLIDE ? s_slid : std::clamp(*percent + (did == LEFT ? -10 : 10), 0, 100);
		settings_use();
	}
}

Did keys(void)
{
	OlPage p;
	p.look = OL_LOOK_KEYS;
	p.title = ol_word(6070, "CONTROLS");
	int count;
	const tpk_key_row_t* k = ol_key_rows(&count);
	for (int i = 0; i < count; i++) { for (const char* t : { k[i].what, k[i].badge, k[i].pad }) { p.table.push_back(t); } }
	add(p, 7508, "DONE");
	for (;;) { const Did did = ask(p); if (did != CHANGED) { return did; } }
}

Did others(void)
{
	OlPage p;
	p.look = OL_LOOK_OPTIONS;
	p.title = ol_word(7500, "OPTIONS");
	const std::string on = ol_word(5114, "ON"), off = ol_word(5115, "OFF");
	for (;;)
	{
		enum { FILMS, WORDS, SIZE, SPEED };
		p.rows.clear();
		p.rows.push_back({ "FILMS", s_set.films ? on : off });
		p.rows.push_back({ "SUBTITLES", s_set.subtitles ? on : off });
		p.rows.push_back({ "PICTURE " + std::string(s_sizes[s_set.size].name), std::to_string(s_set.size + 1) });
		p.rows.push_back({ "SHOW THE SPEED", s_set.speed ? on : off });
		add(p, 7508, "DONE");
		const Did did = ask(p);
		if (did == CHANGED) { continue; }
		if (did != LEFT && did != RIGHT) { return did; }
		switch (p.row)
		{
		case FILMS: s_set.films = !s_set.films; break;
		case WORDS: s_set.subtitles = !s_set.subtitles; break;
		case SIZE: s_set.size = (s_set.size + (did == LEFT ? -1 : 1) + s_size_count) % s_size_count; break;
		default: s_set.speed = !s_set.speed; break;
		}
		settings_save();
	}
}

Did options(void)
{
	OlPage p;
	p.title = ol_word(7500, "OPTIONS");
	add(p, 7507, "VOLUME");
	add(p, 6070, "CONTROLS");
	add(p, 7506, "OTHER OPTIONS");
	add(p, 7508, "DONE");
	for (;;)
	{
		Did did = ask(p);
		if (did == BACK || did == CLOSE || (did == CHOOSE && p.row == 3)) { return did; }
		if (did != CHOOSE) { continue; }
		did = p.row == 0 ? volumes() : p.row == 1 ? keys() : others();
		if (did == CLOSE) { return did; }
	}
}

// ---- Savegames ----------------------------------------------------------------------

const Saves* s_saves;
OlSavePicture* s_picture;

void saved_picture(OlPage& p)
{
	p.window = nullptr;
	p.window_text.clear();
	if (p.row >= SAVES || s_saves->kind[p.row] != OL_SAVE_GOOD) { return; }
	if (s_picture && ol_save_picture(save_path(p.row).c_str(), s_picture)) { p.window = s_picture->px; p.window_rgb = s_picture->rgb; }
	else { p.window_text = s_saves->brief[p.row]; }
}

bool sure(const std::string& what)
{
	OlPage p;
	p.title = ol_word(6054, "SAVE GAME");
	p.note = "Write over " + what + "?";
	add(p, 6032, "NO");
	add(p, 6031, "YES");
	for (;;)
	{
		const Did did = ask(p);
		if (did == CHOOSE) { return p.row == 1; }
		if (did == BACK || did == CLOSE) { return false; }
	}
}

// CHOOSE: done.
Did choose_save(bool to_save)
{
	const std::unique_ptr<OlSavePicture> picture(new OlSavePicture);
	s_picture = picture.get();
	OlPage p;
	p.look = to_save ? OL_LOOK_SAVE : OL_LOOK_LOAD;
	p.title = to_save ? ol_word(6054, "SAVE GAME") : ol_word(6055, "LOAD GAME");
	p.row = -1;
	for (;;)
	{
		const Saves saves;
		s_saves = &saves;
		p.rows.clear();
		for (int i = 0; i < SAVES; i++)
		{
			const bool good = saves.kind[i] == OL_SAVE_GOOD;
			const std::string empty = i || !to_save ? ol_word(5075, "EMPTY") : "AUTOMATIC";
			p.rows.push_back({ good ? saves.brief[i] : saves.kind[i] == OL_SAVE_NONE ? empty : "ANOTHER VERSION", "", -1, to_save ? i == 0 : !good });
		}
		add(p, 6013, "CANCEL");
		if (p.row < 0) { p.row = to_save ? saves.place() : saves.newest < 0 ? SAVES : saves.newest; }
		const Did did = ask(p, saved_picture);
		if (did == CHANGED) { continue; }
		if (did != CHOOSE || p.row == SAVES) { return did == CLOSE ? CLOSE : BACK; }
		if (!to_save) { s_load = save_path(p.row); return CHOOSE; }
		if (saves.kind[p.row] != OL_SAVE_NONE && !sure(saves.kind[p.row] == OL_SAVE_GOOD ? saves.text[p.row] : "a game of another version")) { continue; }
		const bool ok = save_to(p.row, saves.number);
		if (!ok) { p.note = ol_word(6150, "SAVE ERROR! (DISK FULL?)"); continue; }
		// The new game with its picture, for a moment.
		const Saves now;
		s_saves = &now;
		p.rows[p.row].text = now.brief[p.row];
		p.note = "Saved";
		saved_picture(p);
		show(p);
		for (const uint32_t from = tpk_menu_port_ms(); tpk_menu_port_ms() - from < 900 && !ol_leaving();) { ol_progress(); tpk_menu_port_wait(); }
		ol_input_forget();  // a second click is not for the menu behind this page
		return CHOOSE;
	}
}

// ---- A new game -----------------------------------------------------------------------

Did difficulty(void)
{
	OlPage p;
	p.look = OL_LOOK_FIRE;
	p.title = ol_word(6014, "DIFFICULTY");
	add(p, 6010, "GOOD");
	add(p, 6011, "BAD");
	add(p, 6012, "UGLY");
	add(p, 6013, "CANCEL");
	p.row = s_set.hard;
	for (;;)
	{
		const Did did = ask(p);
		if (did == BACK || did == CLOSE) { return did; }
		if (did != CHOOSE) { continue; }
		if (p.row == 3) { return BACK; }
		s_set.hard = p.row;
		return CHOOSE;
	}
}

Did choose_level(void)
{
	OlPage p;
	p.look = OL_LOOK_LEVELS;
	p.title = "LEVELS";
	p.split = ol_campaign_count;
	for (int i = 0; i < ol_level_count; i++) { p.rows.push_back({ ol_levels[i].title, "", -1, !ol_file_exists((std::string(ol_levels[i].file) + ".LVT").c_str()) }); }
	add(p, 6013, "CANCEL");
	p.row = s_set.level;
	for (;;)
	{
		const Did did = ask(p);
		if (did == BACK || did == CLOSE) { return did; }
		if (did != CHOOSE) { continue; }
		if (p.row == ol_level_count) { return BACK; }
		const Did hard = difficulty();
		if (hard == CHOOSE) { s_set.level = p.row; }
		if (hard != BACK) { return hard; }
	}
}

// The page of a wait, or of a message with a button.
void paper(OlPage& p, const char* title, const char* note)
{
	p.look = OL_LOOK_PAPER;
	p.title = title;
	p.note = note;
}

}  // namespace

// ---- Called by the app ------------------------------------------------------------------

void message(const char* head, const char* text)
{
	ol_log("%s", head);
	if (!ol_pages_open()) { return; }
	if (!ol_menu_open()) { plain_message(head, text); return; }
	OlPage p;
	paper(p, head, text);
	add(p, 6041, "CONTINUE");
	while (ask(p) == CHANGED) {}
}

void wait_page(const char* what, bool loading)
{
	if (!ol_pages_open()) { return; }
	if (!ol_menu_open()) { plain_wait_page(what, loading ? "Loading" : "Saving"); return; }
	OlPage p;
	paper(p, loading ? ol_word(900, "LOADING LEVEL") : "SAVING", what);
	show(p);
}

Next pause_menu(void)
{
	if (!ol_pages_open()) { return GO_ON; }
	if (!ol_menu_open()) { return plain_pause_menu(); }
	enum { RESUME, SAVE, LOADS, OPTIONS, START_AGAIN, END, OUT };
	OlPage p;
	p.title = ol_word(6040, "GAME PAUSED");
	add(p, 6050, "RESUME");
	add(p, 6054, "SAVE GAME", !can_save());
	add(p, 6055, "LOAD GAME");
	add(p, 6053, "OPTIONS");
	add(p, 6051, "RESTART LEVEL");
	add(p, 6052, "END GAME");
	add(p, 6056, "EXIT");
	for (;;)
	{
		const Did did = ask(p);
		if (did == BACK || did == CLOSE) { return GO_ON; }
		if (did != CHOOSE) { continue; }
		Did inner = BACK;
		switch (p.row)
		{
		case RESUME: return GO_ON;
		case SAVE: inner = choose_save(true); if (inner == CHOOSE) { p.row = RESUME; } break;
		case LOADS: inner = choose_save(false); if (inner == CHOOSE) { return LOAD; } break;
		case OPTIONS: inner = options(); break;
		case START_AGAIN: return AGAIN;
		case END: return START_MENU;
		default: return LEAVE;
		}
		if (inner == CLOSE) { return GO_ON; }
	}
}

Next start_menu(void)
{
	if (!ol_pages_open()) { return LEAVE; }
	ol_music_track("trk03a");  // as in the original
	if (!ol_menu_open()) { return plain_start_menu(); }
	enum { GO, STORY, LOADS, LEVEL, OPTIONS, OUT };
	const Saves saves;
	OlPage p;
	p.look = OL_LOOK_TRAIN;
	p.title = ol_word(6006, "OUTLAWS");
	add(p, 6041, "CONTINUE", saves.newest < 0);
	add(p, 6000, "MAIN GAME");
	add(p, 6003, "LOAD", saves.newest < 0);
	p.rows.push_back({ "CHOOSE A LEVEL", "" });
	add(p, 6004, "OPTIONS");
	add(p, 6005, "EXIT");
	for (;;)
	{
		const Did did = ask(p);
		if (did == CLOSE) { return LEAVE; }
		if (did == BACK) { p.row = OUT; continue; }  // no way out by accident
		if (did != CHOOSE) { continue; }
		Did inner = BACK;
		switch (p.row)
		{
		case GO: s_load = save_path(saves.newest); return LOAD;
		case STORY: inner = difficulty(); if (inner == CHOOSE) { s_set.level = 0; return NEW_STORY; } break;
		case LOADS: inner = choose_save(false); if (inner == CHOOSE) { return LOAD; } break;
		case LEVEL: inner = choose_level(); if (inner == CHOOSE) { return NEW_GAME; } break;
		case OPTIONS: inner = options(); break;
		default: return LEAVE;
		}
		if (inner == CLOSE) { return LEAVE; }
	}
}
