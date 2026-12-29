// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What a .MSC file says (cues of tracks, the disc in the last character of
// its label) is from OutlawsVR (OutlawsLevelActorEnemies.cpp, StartMusic).
//
// The decoder gets its file in pieces and never waits for the card in the
// mixer. Between the worker and the mixer is a ring of 1.5 seconds: a level
// that loads keeps the card busy for that long at most.
#include "ol_music.h"
#include "ol_files.h"
#include "ol_port.h"

#include <algorithm>
#include <atomic>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#define STB_VORBIS_HEADER_ONLY
#include "stb/stb_vorbis.c"

namespace {

const int TRACKS = 16, RING = 65536;           // frames
const int BEFORE = 32768, PIECE = 32768;       // what was left of the last piece, the next piece
const int ARENA = 256 * 1024;                  // for the decoder; it says how much it took

struct List { int count, again; char track[TRACKS][8]; };  // after the last one: from `again`

std::string s_folder;
std::atomic<int> s_rate{ 0 };  // set last: the worker starts with it
std::string s_script;
List s_wanted;                                  // written by the game while s_asked is odd
std::atomic<uint32_t> s_asked{ 0 };

// The worker's
List s_list;
uint32_t s_answered;
int s_at, s_failed;
FILE* s_file;
uint8_t* s_buffer;
int s_from, s_have;                             // what is in the buffer and not decoded
bool s_end;
char* s_arena;
stb_vorbis* s_decoder;
std::atomic<bool> s_there{ false };
std::atomic<uint32_t> s_worked{ 0 };

// Between the worker and the mixer
int16_t* s_ring;
std::atomic<uint32_t> s_head{ 0 }, s_tail{ 0 };
std::atomic<bool> s_drop{ false };              // the mixer fades out and forgets the ring
std::atomic<bool> s_playing{ false };
std::atomic<int> s_percent{ 60 };
std::atomic<bool> s_hold{ false };
std::atomic<uint32_t> s_gaps{ 0 };

void ask(const List& l)
{
	s_asked++;
	std::atomic_thread_fence(std::memory_order_release);
	s_wanted = l;
	s_asked.fetch_add(1, std::memory_order_release);
}

void close_track(void)
{
	if (s_file) { fclose(s_file); s_file = nullptr; }
	s_decoder = nullptr;  // all of it is in the arena
}

// The next piece of the file behind what is left. It goes to a place that the
// card's controller can write to.
void more(void)
{
	if (s_end || s_have > BEFORE) { return; }
	const int to = BEFORE - s_have;
	memmove(s_buffer + to, s_buffer + s_from, s_have);
	s_from = to;
	const int got = int(fread(s_buffer + BEFORE, 1, PIECE, s_file));
	if (got < PIECE) { s_end = true; }
	s_have += std::max(0, got);
}

bool open_track(const char* track)
{
	s_file = fopen((s_folder + "/music/" + track + ".ogg").c_str(), "rb");
	if (!s_file) { return false; }
	setvbuf(s_file, nullptr, _IONBF, 0);
	s_from = BEFORE;
	s_have = 0;
	s_end = false;
	more();
	const stb_vorbis_alloc memory = { s_arena, ARENA };
	int used = 0, error = 0;
	s_decoder = stb_vorbis_open_pushdata(s_buffer + s_from, s_have, &used, &error, &memory);
	const stb_vorbis_info info = s_decoder ? stb_vorbis_get_info(s_decoder) : stb_vorbis_info{};
	if (!s_decoder || int(info.sample_rate) != s_rate)
	{
		ol_log("music %s: not played (error %d, %u a second, wanted %d)", track, error, info.sample_rate, s_rate.load());
		close_track();
		return false;
	}
	s_from += used;
	s_have -= used;
	s_there = true;
	ol_log("music %s: %u channels, the decoder has %u KB", track, info.channels, (info.setup_memory_required + info.temp_memory_required) >> 10);
	return true;
}

}  // namespace

void ol_music_open(const char* folder, int rate)
{
	if (s_rate) { return; }
	s_folder = folder;
	s_buffer = (uint8_t*)ol_alloc_for_card(BEFORE + PIECE);
	s_arena = (char*)ol_alloc_for_card(ARENA);
	s_ring = (int16_t*)ol_alloc_for_card(RING * 4);
	if (!s_buffer || !s_arena || !s_ring) { ol_log("music: no memory"); return; }
	s_rate = rate;
}

void ol_music_track(const char* track)
{
	List l = {};
	l.count = *track ? 1 : 0;
	snprintf(l.track[0], sizeof l.track[0], "%s", track);
	s_script = track;
	ask(l);
}

void ol_music_script(const char* msc)
{
	std::string name = ol_upper(msc);
	if (!name.empty() && name.find('.') == std::string::npos) { name += ".MSC"; }
	if (name == s_script) { return; }
	s_script = name;
	struct Step { int track; char disc; int to; };  // a track, or a jump to a cue
	std::vector<std::vector<Step>> cues;
	int start = 1, cue = 0;
	if (!name.empty() && name != "NULL.MSC")
	{
		OlText t(name.c_str());
		while (t.ok() && t.line())
		{
			if (t.is(0, "START_CUE:")) { start = t.num(1, 1); }
			else if (t.is(0, "CUE"))
			{
				cue = std::clamp(t.num(1), 0, 64);
				if (int(cues.size()) < cue) { cues.resize(cue); }
			}
			else if (cue > 0 && t.is(0, "CD_TRACK"))
			{
				const char* label = t.str(1);
				const size_t n = strlen(label);
				cues[cue - 1].push_back({ t.num(2), n && label[n - 1] == '2' ? 'b' : 'a', 0 });
			}
			else if (cue > 0 && t.is(0, "GOTO_CUE")) { cues[cue - 1].push_back({ 0, 0, t.num(1) }); }
		}
	}
	// One list: from the first cue on, until a jump goes back to what is in it.
	List l = {};
	std::vector<int> began(cues.size() + 1, -1);
	for (int c = start; c >= 1 && c <= int(cues.size()) && l.count < TRACKS;)
	{
		if (began[c] >= 0) { l.again = began[c]; break; }
		began[c] = l.count;
		int next = c + 1;
		for (const Step& s : cues[c - 1])
		{
			if (s.to) { next = s.to; break; }
			if (l.count < TRACKS) { snprintf(l.track[l.count++], sizeof l.track[0], "trk%02d%c", std::clamp(s.track, 0, 99), s.disc); }
		}
		c = next;
	}
	if (l.again >= l.count) { l.again = 0; }
	ask(l);
}

bool ol_music_work(void)
{
	if (!s_rate) { return false; }
	const uint32_t asked = s_asked.load(std::memory_order_acquire);
	if (asked != s_answered && !(asked & 1))
	{
		const List l = s_wanted;
		std::atomic_thread_fence(std::memory_order_acquire);
		if (s_asked.load(std::memory_order_relaxed) != asked) { return true; }
		s_list = l;
		s_answered = asked;
		s_at = s_failed = 0;
		close_track();
		s_playing = false;
		s_drop = true;
	}
	if (s_drop) { return false; }
	if (!s_decoder)
	{
		if (!s_list.count || s_failed >= s_list.count) { s_playing = false; return false; }
		const bool ok = open_track(s_list.track[s_at]);
		if (++s_at >= s_list.count) { s_at = s_list.again; }
		s_failed = ok ? 0 : s_failed + 1;
		return true;
	}
	const uint32_t head = s_head.load(std::memory_order_relaxed), room = RING - (head - s_tail.load(std::memory_order_acquire));
	if (room < 8192) { return false; }  // the longest block of a Vorbis file
	const uint64_t from = ol_time_us();
	if (s_have < 16384) { more(); }
	int channels = 0, samples = 0;
	float** out = nullptr;
	const int used = stb_vorbis_decode_frame_pushdata(s_decoder, s_buffer + s_from, s_have, &channels, &out, &samples);
	s_from += used;
	s_have -= used;
	if (!used && !samples)
	{
		if (s_end) { close_track(); }  // the last piece had no more
		else if (s_have > BEFORE) { ol_log("music: a block of more than %d bytes", BEFORE); close_track(); }
		else { more(); }
	}
	for (int i = 0; i < samples; i++)
	{
		int16_t* p = s_ring + ((head + i) & (RING - 1)) * 2;
		for (int c = 0; c < 2; c++) { p[c] = int16_t(std::clamp(out[c < channels ? c : 0][i] * 32767.f, -32768.f, 32767.f)); }
	}
	if (samples) { s_head.store(head + samples, std::memory_order_release); s_playing = true; }
	s_worked += uint32_t(ol_time_us() - from);
	return true;
}

extern "C" void ol_music_mix(int16_t* out, int frames)
{
	if (!s_ring) { return; }
	const uint32_t tail = s_tail.load(std::memory_order_relaxed), have = s_head.load(std::memory_order_acquire) - tail;
	const bool drop = s_drop.load(std::memory_order_acquire);
	if (s_hold && !drop) { return; }
	const int n = int(std::min<uint32_t>(have, uint32_t(frames))), loud = s_percent * 256 / 100;
	for (int i = 0; i < n; i++)
	{
		const int k = drop ? loud * (n - i) / n : loud;
		const int16_t* p = s_ring + ((tail + i) & (RING - 1)) * 2;
		for (int c = 0; c < 2; c++) { out[i * 2 + c] = int16_t(std::clamp(out[i * 2 + c] + (p[c] * k >> 8), -32768, 32767)); }
	}
	if (n < frames && s_playing && !drop) { s_gaps++; }
	s_tail.store(tail + (drop ? have : uint32_t(n)), std::memory_order_release);
	if (drop) { s_drop.store(false, std::memory_order_release); }
}

extern "C" void ol_music_volume(int percent) { s_percent = std::clamp(percent, 0, 100); }
extern "C" void ol_music_hold(bool on) { s_hold = on; }
extern "C" bool ol_music_there(void) { return s_there; }
extern "C" void ol_music_stats(unsigned* gaps, unsigned* worked_us)
{
	*gaps = s_gaps.exchange(0);
	*worked_us = s_worked.exchange(0);
}
