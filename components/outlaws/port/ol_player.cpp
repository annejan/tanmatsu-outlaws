// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The player's settings and savegames.
#include "ol_app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ol_badge.h"
#include "ol_film.h"
#include "ol_game.h"
#include "ol_level.h"
#include "ol_music.h"
#include "ol_port.h"
#include "ol_sound.h"
#include "ol_things.h"

const Size s_sizes[] = { { 400, 240, 1, "400 x 240" }, { 320, 192, 1, "320 x 192" }, { 400, 200, 1.2f, "400 x 200" } };
const int s_size_count = int(sizeof(s_sizes) / sizeof(*s_sizes));
static int s_drawn;  // the size that the game draws now

void set_size(void)
{
	s_drawn = s_set.size;
	const Size& s = s_sizes[s_drawn];
	ol_video_size(s.w, s.h);
	ol_render_size(s.w, s.h, s.aspect);
}

// ---- What the player sets, kept in outlaws.cfg ---------------------------------

const char* const s_hard_names[3] = { "good", "bad", "ugly" };  // the game's own words
const uint32_t s_hard_bits[3] = { OL_GOOD, OL_BAD, OL_UGLY };
Settings s_set;

void settings_use(void)
{
	ol_music_volume(s_set.music);
	ol_sound_volumes(s_set.effects, s_set.taunts);
	ol_film_volume(s_set.movie);
}

// Percents and switches; the others are looked at one by one.
static struct { const char* name; int* percent; bool* on; } const s_names[] = {
	{ "music", &s_set.music, nullptr }, { "effects", &s_set.effects, nullptr }, { "taunts", &s_set.taunts, nullptr }, { "movie", &s_set.movie, nullptr },
	{ "speed", nullptr, &s_set.speed }, { "films", nullptr, &s_set.films }, { "subtitles", nullptr, &s_set.subtitles },
};

void settings_load(void)
{
	FILE* file = fopen(OL_GAME_DIR "/outlaws.cfg", "r");
	char line[80], name[32];
	int value, volume = -1;
	bool chosen = false;
	while (file && fgets(line, sizeof line, file))
	{
		if (sscanf(line, "%31s %d", name, &value) != 2) { continue; }
		for (const auto& n : s_names)
		{
			if (strcmp(name, n.name)) { continue; }
			if (n.on) { *n.on = value != 0; } else { *n.percent = value < 0 ? 0 : value > 100 ? 100 : value; }
		}
		if (!strcmp(name, "volume")) { volume = value; }
		else if (!strcmp(name, "volume_chosen")) { chosen = value != 0; }
		else if (!strcmp(name, "picture") && value >= 0 && value < s_size_count) { s_set.size = value; }
		else if (!strcmp(name, "difficulty") && value >= 0 && value < 3) { s_set.hard = value; }
		else if (!strcmp(name, "level") && value >= 0 && value < ol_level_count) { s_set.level = value; }
	}
	if (file) { fclose(file); }
	// Up to 0.2.0 the file always had a volume, 80 when nobody had chosen one.
	if (volume >= 0 && (chosen || volume != 80)) { ol_volume_set(volume); }
	settings_use();
}
void settings_save(void)
{
	FILE* file = fopen(OL_GAME_DIR "/outlaws.cfg", "w");
	if (!file) { return; }
	if (ol_volume_chosen()) { fprintf(file, "volume %d\nvolume_chosen 1\n", ol_volume()); }  // else the launcher's counts, also next time
	fprintf(file, "picture %d\ndifficulty %d\nlevel %d\n", s_set.size, s_set.hard, s_set.level);
	for (const auto& n : s_names) { fprintf(file, "%s %d\n", n.name, n.on ? int(*n.on) : *n.percent); }
	fclose(file);
}

// ---- Savegames ------------------------------------------------------------------

std::string save_path(int n) { return std::string(OL_GAME_DIR "/save") + char('0' + n) + ".ols"; }
std::string s_load;

static const char* title_of(const char* level)
{
	for (int i = 0; i < ol_level_count; i++) { if (!strcasecmp(ol_levels[i].file, level)) { return ol_levels[i].title; } }
	return level;
}

Saves::Saves()
{
	for (int i = 0; i < SAVES; i++)
	{
		kind[i] = ol_save_info(save_path(i).c_str(), &info[i]);
		if (kind[i] != OL_SAVE_GOOD) { text[i] = kind[i] == OL_SAVE_NONE ? "(empty)" : "(of another version)"; continue; }
		int hard = 0;
		while (hard < 2 && s_hard_bits[hard] != info[i].difficulty) { hard++; }
		const std::string minutes = std::to_string(info[i].seconds / 60) + " min";
		brief[i] = std::string(title_of(info[i].level)) + "  " + minutes;
		text[i] = std::string(title_of(info[i].level)) + ", " + s_hard_names[hard] + ", " + minutes;
		if (newest < 0 || info[i].number > info[newest].number) { newest = i; }
		if (info[i].number >= number) { number = info[i].number + 1; }
	}
}

int Saves::place(void) const
{
	int at = 1;
	for (int i = 1; i < SAVES; i++)
	{
		if (kind[i] == OL_SAVE_NONE) { return i; }
		if (kind[i] == OL_SAVE_GOOD && info[i].number < info[at].number) { at = i; }
	}
	return at;
}

bool can_save(void) { return ol_level.player && !ol_me.dead && ol_game_state() == OL_PLAYS; }

bool save_to(int place, uint32_t number)
{
	// The middle of the picture, in the shape of the menu's window.
	OlSavePicture* p = (OlSavePicture*)malloc(sizeof(OlSavePicture));
	if (p)
	{
		const Size& s = s_sizes[s_drawn];
		ol_game_draw(ol_frame);
		memcpy(p->rgb, ol_game_palette(), sizeof p->rgb);
		const float across = float(s.h) * s.aspect * OL_SAVE_W / OL_SAVE_H / OL_SAVE_W;
		const int from = int((float(s.w) - across * OL_SAVE_W) / 2);
		for (int y = 0; y < OL_SAVE_H; y++)
		{
			for (int x = 0; x < OL_SAVE_W; x++) { p->px[y * OL_SAVE_W + x] = ol_frame[y * s.h / OL_SAVE_H * s.w + from + int(float(x) * across)]; }
		}
	}
	const bool ok = ol_save_write(save_path(place).c_str(), number, p);
	free(p);
	return ok;
}

void save_by_itself(void)
{
	if (!can_save()) { return; }
	const Saves saves;
	// Nobody chose to write over a game of another version: it goes aside.
	if (saves.kind[0] == OL_SAVE_OTHER) { rename(save_path(0).c_str(), OL_GAME_DIR "/save0-other.ols"); }
	save_to(0, saves.number);
}
