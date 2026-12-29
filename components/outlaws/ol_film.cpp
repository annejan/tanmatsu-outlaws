// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The time of a film is the sound that was played: when the card is slow the
// film stands still for a moment and stays together. Without sound it is the
// clock.
#include "ol_film.h"
#include "ol_port.h"

#include <algorithm>
#include <atomic>
#include <deque>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace {

const int PIECE = 65536;            // read from the card at once
const size_t MOST = 400 * 1024;     // a picture
const int AHEAD = 12, RING = 65536; // pictures; frames of sound, a power of two

struct Picture { uint8_t* data; size_t size; int number; };
struct Words { float from, to; std::string text; };

struct Film {
	FILE* file = nullptr;
	uint8_t* piece = nullptr;
	int at = 0, have = 0;
	uint32_t left = 0;              // bytes of the file's list of pictures and sound
	int w = 0, h = 0, block = 0, channels = 0, sound_rate = 0;
	float fps = 0;
	bool read = false;              // to its end
	int number = 0;
	std::deque<Picture> pictures;
	uint8_t* given = nullptr;
	std::vector<uint8_t> sound;     // a block
	std::vector<Words> words;
	uint64_t start = 0;             // by the clock: without sound, or after its end
	bool going = false;
};
Film* s_film;

int s_rate;
int16_t* s_ring;                    // stereo, of the film's own rate
std::atomic<uint32_t> s_head{ 0 }, s_tail{ 0 }, s_step{ 0 };  // step 0: the mixer keeps away
std::atomic<bool> s_mixing{ false };
std::atomic<int> s_percent{ 80 };
uint32_t s_part;                    // 0 to 65535, between two frames

uint32_t le32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
uint16_t le16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }

bool get(void* to, size_t n)
{
	Film& f = *s_film;
	uint8_t* out = (uint8_t*)to;
	while (n)
	{
		if (f.at == f.have)
		{
			f.have = int(fread(f.piece, 1, PIECE, f.file));
			f.at = 0;
			if (f.have <= 0) { f.have = 0; return false; }
		}
		const size_t k = std::min(n, size_t(f.have - f.at));
		if (out) { memcpy(out, f.piece + f.at, k); out += k; }
		f.at += int(k);
		n -= k;
	}
	return true;
}

// The headers, up to the list "movi".
bool head(size_t file_size)
{
	Film& f = *s_film;
	uint8_t b[12];
	if (!get(b, 12) || memcmp(b, "RIFF", 4) || memcmp(b + 8, "AVI ", 4)) { return false; }
	if (size_t(le32(b + 4)) + 8 > file_size) { ol_log("film: %u bytes of %u: not whole", unsigned(file_size), unsigned(le32(b + 4) + 8)); return false; }
	char stream = 0;
	for (;;)
	{
		if (!get(b, 8)) { return false; }
		const uint32_t n = le32(b + 4);
		if (!memcmp(b, "LIST", 4))
		{
			uint8_t kind[4];
			if (n < 4 || !get(kind, 4)) { return false; }
			if (!memcmp(kind, "movi", 4)) { f.left = n - 4; break; }
			if (memcmp(kind, "hdrl", 4) && memcmp(kind, "strl", 4) && !get(nullptr, n - 4 + (n & 1))) { return false; }
			continue;
		}
		uint8_t d[64] = {};
		const uint32_t k = std::min<uint32_t>(n, sizeof d);
		if (n > 1 << 20 || !get(d, k) || !get(nullptr, n - k + (n & 1))) { return false; }
		if (!memcmp(b, "strh", 4))
		{
			stream = char(d[0]);
			if (stream == 'v' && !memcmp(d + 4, "MJPG", 4) && le32(d + 20)) { f.fps = float(le32(d + 24)) / float(le32(d + 20)); }
		}
		else if (!memcmp(b, "strf", 4) && stream == 'v') { f.w = int(le32(d + 4)); f.h = int(le32(d + 8)); }
		else if (!memcmp(b, "strf", 4) && stream == 'a' && le16(d) == 0x11 && le16(d + 14) == 4)
		{
			f.channels = le16(d + 2);
			f.sound_rate = int(le32(d + 4));
			f.block = le16(d + 12);
		}
	}
	if (f.channels < 1 || f.channels > 2 || f.sound_rate < 8000 || f.sound_rate > 48000 || f.block < 8 * f.channels) { f.channels = 0; }
	return f.w > 0 && f.h > 0 && f.w <= 640 && f.h <= 480 && f.fps >= 1 && f.fps <= 60;
}

// "00:01:02,500 --> 00:01:04,000", then the lines, then an empty one.
void read_words(std::string path)
{
	const size_t dot = path.rfind('.');
	if (dot == std::string::npos) { return; }
	FILE* file = fopen((path.substr(0, dot) + ".srt").c_str(), "r");
	if (!file) { return; }
	char line[256];
	bool open = false;
	while (fgets(line, sizeof line, file))
	{
		line[strcspn(line, "\r\n")] = 0;
		int h, m, s, ms, h2, m2, s2, ms2;
		std::vector<Words>& w = s_film->words;
		if (sscanf(line, "%d:%d:%d,%d --> %d:%d:%d,%d", &h, &m, &s, &ms, &h2, &m2, &s2, &ms2) == 8)
		{
			w.push_back({ float(h * 3600 + m * 60 + s) + float(ms) * 0.001f, float(h2 * 3600 + m2 * 60 + s2) + float(ms2) * 0.001f, "" });
			open = true;
		}
		else if (!*line) { open = false; }
		else if (open) { w.back().text += (w.back().text.empty() ? "" : "\n") + std::string(line); }
	}
	fclose(file);
}

int s_index_step[] = { -1, -1, -1, -1, 2, 4, 6, 8 };
const int16_t s_steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449,
	494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
	15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };

uint32_t room(void) { return RING - (s_head.load(std::memory_order_relaxed) - s_tail.load(std::memory_order_acquire)); }
int block_frames(void) { return (s_film->block / s_film->channels - 4) * 2 + 1; }

// One block of IMA ADPCM into the ring.
void decode(const uint8_t* d, int size)
{
	const int ch = s_film->channels;
	if (size < 4 * ch) { return; }
	const uint32_t head = s_head.load(std::memory_order_relaxed);
	int value[2], index[2];
	auto put = [&](uint32_t n, int c, int v) { int16_t* p = s_ring + ((head + n) & (RING - 1)) * 2; p[c] = int16_t(v); if (ch == 1) { p[1] = int16_t(v); } };
	for (int c = 0; c < ch; c++)
	{
		value[c] = int16_t(le16(d + c * 4));
		index[c] = std::min<int>(d[c * 4 + 2], 88);
		put(0, c, value[c]);
	}
	uint32_t n = 1;
	for (int at = 4 * ch; at + 4 * ch <= size; at += 4 * ch, n += 8)
	{
		for (int c = 0; c < ch; c++)
		{
			for (int i = 0; i < 8; i++)
			{
				const int code = d[at + c * 4 + i / 2] >> (i & 1) * 4 & 15, step = s_steps[index[c]];
				int diff = step >> 3;
				if (code & 1) { diff += step >> 2; }
				if (code & 2) { diff += step >> 1; }
				if (code & 4) { diff += step; }
				value[c] = std::clamp(value[c] + (code & 8 ? -diff : diff), -32768, 32767);
				index[c] = std::clamp(index[c] + s_index_step[code & 7], 0, 88);
				put(n + uint32_t(i), c, value[c]);
			}
		}
	}
	s_head.store(head + n, std::memory_order_release);
}

float now(void)
{
	const Film& f = *s_film;
	if (!f.going) { return 0; }
	if (f.channels) { return float(s_tail.load(std::memory_order_acquire)) / float(f.sound_rate); }
	return float(ol_time_us() - f.start) * 1e-6f;
}

}  // namespace

bool ol_film_open(const char* path, int rate)
{
	ol_film_close();
	FILE* file = fopen(path, "rb");
	if (!file) { ol_log("film %s: not there", path); return false; }
	setvbuf(file, nullptr, _IONBF, 0);
	s_film = new Film;
	Film& f = *s_film;
	f.file = file;
	f.piece = (uint8_t*)ol_alloc_for_card(PIECE);
	s_rate = rate;
	fseek(file, 0, SEEK_END);
	const long size = ftell(file);
	rewind(file);
	if (!f.piece || size <= 0 || !head(size_t(size))) { ol_log("film %s: not played", path); ol_film_close(); return false; }
	if (!rate) { f.channels = 0; }
	if (f.channels)
	{
		s_ring = (int16_t*)ol_alloc_for_card(RING * 4);
		f.sound.resize(size_t(f.block));
		s_head = s_tail = 0;
		s_part = 0;
		if (!s_ring) { f.channels = 0; }
	}
	read_words(path);
	ol_log("film %s: %d x %d, %.1f a second, sound %d x %d, %d lines", path, f.w, f.h, f.fps, f.channels, f.sound_rate, int(f.words.size()));
	return true;
}

void ol_film_close(void)
{
	s_step = 0;
	for (const uint64_t from = ol_time_us(); s_mixing && ol_time_us() - from < 100000;) { ol_sleep_ms(1); }
	free(s_ring);
	s_ring = nullptr;
	if (!s_film) { return; }
	for (const Picture& p : s_film->pictures) { free(p.data); }
	free(s_film->given);
	free(s_film->piece);
	fclose(s_film->file);
	delete s_film;
	s_film = nullptr;
}

bool ol_film_work(void)
{
	if (!s_film) { return false; }
	Film& f = *s_film;
	if (f.read && f.going && f.channels && s_head.load() - s_tail.load() < 2)
	{
		// The sound is shorter than the pictures: the clock goes on.
		f.start = ol_time_us() - uint64_t(now() * 1e6f);
		f.channels = 0;
	}
	if (f.read || int(f.pictures.size()) >= AHEAD * 2 || (int(f.pictures.size()) >= AHEAD && (!f.channels || room() < uint32_t(RING - f.sound_rate / 2))))
	{
		if (!f.going) { f.going = true; f.start = ol_time_us(); if (f.channels) { s_step = uint32_t((uint64_t(f.sound_rate) << 16) / uint32_t(s_rate)); } }
		return false;
	}
	uint8_t b[8];
	if (f.left < 8 || !get(b, 8)) { f.read = true; return true; }
	const uint32_t n = le32(b + 4), whole = n + (n & 1);
	f.left -= std::min(f.left, 8 + whole);
	if (!memcmp(b, "LIST", 4)) { if (n < 4 || !get(nullptr, 4)) { f.read = true; } f.left += whole - 4; return true; }
	if (!memcmp(b + 2, "dc", 2))
	{
		// An empty one says: the same picture again.
		uint8_t* d = n && n <= MOST ? (uint8_t*)ol_alloc_for_card(n) : nullptr;
		if (!get(d, n) || !get(nullptr, whole - n)) { free(d); f.read = true; return true; }
		if (d) { f.pictures.push_back({ d, n, f.number }); }
		f.number++;
		return true;
	}
	if (!memcmp(b + 2, "wb", 2) && f.channels)
	{
		uint32_t rest = n;
		while (rest >= uint32_t(f.block) && room() >= uint32_t(block_frames()))
		{
			if (!get(f.sound.data(), size_t(f.block))) { f.read = true; return true; }
			decode(f.sound.data(), f.block);
			rest -= uint32_t(f.block);
		}
		// The last block of a film may be short.
		if (rest && rest < uint32_t(f.block) && room() >= uint32_t(block_frames()))
		{
			if (!get(f.sound.data(), rest)) { f.read = true; return true; }
			decode(f.sound.data(), int(rest));
			rest = 0;
		}
		if (!get(nullptr, rest + (n & 1))) { f.read = true; }
		return true;
	}
	if (!get(nullptr, whole)) { f.read = true; }
	return true;
}

const uint8_t* ol_film_picture(size_t* size)
{
	if (!s_film) { return nullptr; }
	Film& f = *s_film;
	const int due = int(now() * f.fps + 0.01f);
	Picture p = { nullptr, 0, -1 };
	while (!f.pictures.empty() && f.pictures.front().number <= due)
	{
		free(p.data);
		p = f.pictures.front();
		f.pictures.pop_front();
	}
	if (!p.data) { return nullptr; }
	free(f.given);
	f.given = p.data;
	*size = p.size;
	return p.data;
}

bool ol_film_ended(void)
{
	if (!s_film) { return true; }
	const Film& f = *s_film;
	if (!f.read || !f.pictures.empty()) { return false; }
	return now() * f.fps >= float(f.number);
}

void ol_film_size(int* w, int* h) { *w = s_film ? s_film->w : 0; *h = s_film ? s_film->h : 0; }
float ol_film_seconds(void) { return s_film ? now() : 0; }

const char* ol_film_words(void)
{
	if (!s_film) { return ""; }
	const float t = now();
	for (const Words& w : s_film->words) { if (t >= w.from && t < w.to) { return w.text.c_str(); } }
	return "";
}

extern "C" void ol_film_volume(int percent) { s_percent = std::clamp(percent, 0, 100); }

extern "C" void ol_film_mix(int16_t* out, int frames)
{
	s_mixing = true;
	const uint32_t step = s_step;
	if (step && s_ring)
	{
		const int percent = s_percent;
		uint32_t tail = s_tail.load(std::memory_order_relaxed);
		const uint32_t head = s_head.load(std::memory_order_acquire);
		for (int i = 0; i < frames && head - tail >= 2; i++)
		{
			const int16_t *a = s_ring + (tail & (RING - 1)) * 2, *b = s_ring + ((tail + 1) & (RING - 1)) * 2;
			for (int c = 0; c < 2; c++)
			{
				const int v = a[c] + (((b[c] - a[c]) * int(s_part >> 4)) >> 12);
				out[i * 2 + c] = int16_t(std::clamp(out[i * 2 + c] + v * percent / 100, -32768, 32767));
			}
			s_part += step;
			tail += s_part >> 16;
			s_part &= 0xffff;
		}
		s_tail.store(tail, std::memory_order_release);
	}
	s_mixing = false;
}
