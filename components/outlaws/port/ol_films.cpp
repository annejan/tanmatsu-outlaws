// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A film on the panel. The pictures are 640 x 480 in the middle of a page.
#include "ol_app.h"

#include <stdlib.h>
#include <string.h>

#include "ol_act.h"
#include "ol_badge.h"
#include "ol_film.h"
#include "ol_menu.h"
#include "ol_music.h"
#include "ol_port.h"

static bool ends(Act act) { return act == ACT_CHOOSE || act == ACT_BACK || act == ACT_CLICK || act == ACT_START || act == ACT_CLOSE; }

static void play(int w, int h, uint16_t* picture, size_t room)
{
	// The line that says how to go on: at the start, and after another key.
	const uint32_t HINT_MS = 5000;
	const uint64_t start = ol_time_us();
	uint64_t hint = start, spent = 0, longest = 0;
	bool have = false, hinted = false;
	int shown = 0;
	std::string words;
	ol_input_forget();  // a second click while the level was loaded does not skip it
	while (!ol_film_ended() && !ol_leaving())
	{
		while (ol_film_work()) {}
		size_t size;
		const uint8_t* jpg = ol_film_picture(&size);
		if (jpg)
		{
			const uint64_t from = ol_time_us();
			if (!ol_jpeg(jpg, size, w, h, picture, room)) { ol_log("film: a picture of %u bytes was not decoded", unsigned(size)); break; }
			have = true;
			shown++;
			const uint64_t took = ol_time_us() - from;
			spent += took;
			if (took > longest) { longest = took; }
		}
		const bool hint_now = ol_time_us() - hint < HINT_MS * 1000ull;
		const char* said = s_set.subtitles ? ol_film_words() : "";
		if (have && (jpg || hint_now != hinted || words != said))
		{
			hinted = hint_now;
			words = said;
			uint16_t* page = ol_page();
			memset(page, 0, OL_PAGE_W * OL_PAGE_H * 2);
			uint16_t* to = page + (OL_PAGE_H - h) / 2 * OL_PAGE_W + (OL_PAGE_W - w) / 2;
			for (int y = 0; y < h; y++) { memcpy(to + y * OL_PAGE_W, picture + y * w, size_t(w) * 2); }
			if (!words.empty()) { ol_menu_words(page, words.c_str(), OL_PAGE_H - 26, false); }
			if (hint_now) { ol_menu_words(page, "Enter, A or a click: skip the film", OL_PAGE_H - 4, true); }
			ol_page_show(page);
		}
		const Act act = act_next();
		if (act == ACT_POWER) { ol_tanmatsu_leave(); }
		if (ends(act)) { break; }
		if (act != ACT_NONE && act != ACT_POINT && act != ACT_VOLUME) { hint = ol_time_us(); }
	}
	const float seconds = float(ol_time_us() - start) * 1e-6f;
	ol_log("film: %d pictures in %.1f s, at %.1f s of it, decoding %u us each, %u at most", shown, seconds, ol_film_seconds(), unsigned(shown ? spent / unsigned(shown) : 0), unsigned(longest));
}

void film_show(const std::string& name)
{
	const std::string path = std::string(OL_GAME_DIR "/films/") + name + ".avi";
	if (!ol_film_open(path.c_str(), ol_sound_out_start())) { return; }
	int w, h;
	size_t room = 0;
	ol_film_size(&w, &h);
	uint16_t* picture = ol_jpeg_place(w, h, &room);
	if (picture && ol_pages_open())
	{
		ol_menu_open();  // for its letters
		ol_music_hold(true);
		play(w, h, picture, room);
		ol_music_hold(false);
	}
	free(picture);
	ol_film_close();
}
