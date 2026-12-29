// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game's files are 8 or 16 bits, one channel, mostly 11 kHz. A voice is
// started by the game and ended by the mixer, or told to end by the game.
#include "ol_sound.h"
#include "ol_files.h"
#include "ol_port.h"

#include <algorithm>
#include <atomic>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace {

struct Wave { std::string name; uint8_t* file; const uint8_t* data; uint32_t count, rate, bytes; bool wide, keep; };
std::vector<Wave*> s_waves;
unsigned s_bytes;
int s_rate;
OlPoint s_ear;
float s_ear_yaw;
std::atomic<int> s_percent{ 100 };
int s_effects = 100, s_taunts = 100;

enum : int { FREE, PLAYS, ENDS };
struct Voice {
	std::atomic<int> state{ FREE };
	const Wave* wave;
	uint32_t at, step;             // 20.12
	bool loop, placed, taunt;
	int owner;
	OlPoint where;
	float volume;
	std::atomic<int> left, right;  // 0 to 256
};
const int VOICES = 16;
Voice s_voices[VOICES];
std::atomic<bool> s_mixing{ false };

uint32_t le32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

std::string key_of(const char* name)
{
	std::string key = ol_upper(name);
	if (key.empty() || key == "NULL" || key == "NULL.WAV") { return ""; }
	if (key.size() < 4 || key.compare(key.size() - 4, 4, ".WAV")) { key += ".WAV"; }
	return key;
}

Wave* wave(const char* name)
{
	if (!s_rate || !name || !*name) { return nullptr; }
	const std::string key = key_of(name);
	if (key.empty()) { return nullptr; }
	for (Wave* w : s_waves) { if (w->name == key) { return w->data ? w : nullptr; } }
	Wave* w = new Wave{ key, nullptr, nullptr, 0, 11025, 0, false, false };
	s_waves.push_back(w);  // also one that is not there: it is not looked for again
	size_t size = 0;
	uint8_t* d = ol_file_load(key.c_str(), &size);
	if (!d) { return nullptr; }
	int bits = 8;
	for (size_t at = 12; at + 8 <= size;)
	{
		const uint32_t n = le32(d + at + 4);
		const uint8_t* body = d + at + 8;
		if (!memcmp(d + at, "fmt ", 4) && at + 24 <= size) { w->rate = le32(body + 4); bits = body[14]; }
		else if (!memcmp(d + at, "data", 4))
		{
			const uint32_t have = uint32_t(std::min<size_t>(n, size - at - 8));
			w->wide = bits == 16;
			w->count = w->wide ? have / 2 : have;
			w->data = body;
			break;
		}
		if (n > size) { break; }
		at += 8 + n + (n & 1);
	}
	if (!w->data || w->count < 2 || w->rate < 4000 || w->rate > 48000) { w->data = nullptr; free(d); return nullptr; }
	w->file = d;
	w->bytes = uint32_t(size);
	s_bytes += w->bytes;
	return w;
}

// The full sound up to 8 units, then ever less, nothing from 200 on. That is
// by ear, not from the game: its own curve is not known.
void place(Voice& v)
{
	float left = 1, right = 1, loud = v.volume * float(v.taunt ? s_taunts : s_effects) * 0.01f;
	if (v.placed)
	{
		const float dx = v.where.x - s_ear.x, dy = v.where.y - s_ear.y, dz = v.where.z - s_ear.z;
		const float d = sqrtf(dx * dx + dy * dy + dz * dz);
		const float near = std::clamp(1 - (d - 8) / 192, 0.f, 1.f);
		loud *= near * near;
		if (d > 0.5f)
		{
			const float side = sinf(atan2f(dx, dz) - s_ear_yaw * (3.14159265f / 180)) * std::min(1.f, d / 6);
			left = 1 - std::max(0.f, side) * 0.75f;
			right = 1 + std::min(0.f, side) * 0.75f;
		}
	}
	v.left = int(std::clamp(loud * left, 0.f, 1.5f) * 256);
	v.right = int(std::clamp(loud * right, 0.f, 1.5f) * 256);
}

void start(const char* name, bool placed, OlPoint where, float volume, bool loop, int owner, bool taunt = false)
{
	const Wave* w = wave(name);
	if (!w) { return; }
	Voice* best = nullptr;
	for (Voice& v : s_voices) { if (v.state == FREE) { best = &v; break; } }
	if (!best) { return; }
	Voice& v = *best;
	v.wave = w;
	v.at = 0;
	v.step = uint32_t((uint64_t(w->rate) << 12) / s_rate);
	v.loop = loop;
	v.placed = placed;
	v.taunt = taunt;
	v.where = where;
	v.volume = volume;
	v.owner = owner;
	place(v);
	if (!loop && v.left == 0 && v.right == 0) { return; }
	v.state.store(PLAYS, std::memory_order_release);
}

}  // namespace

void ol_sound_open(int rate) { s_rate = rate; }
void ol_sound_load(const char* name, bool keep) { Wave* w = wave(name); if (w && keep) { w->keep = true; } }
unsigned ol_sound_bytes(void) { return s_bytes; }
void ol_sound(const char* name, float volume) { start(name, false, s_ear, volume, false, -1); }
void ol_sound_at(const char* name, OlPoint where, float volume) { start(name, true, where, volume, false, -1); }
void ol_sound_taunt(const char* name, OlPoint where) { start(name, true, where, 1, false, -1, true); }
void ol_sound_volumes(int effects, int taunts) { s_effects = std::clamp(effects, 0, 100); s_taunts = std::clamp(taunts, 0, 100); }
void ol_sound_volume(int percent) { s_percent = std::clamp(percent, 0, 200); }

bool ol_sound_playing(const char* name)
{
	const std::string key = key_of(name);
	for (const Voice& v : s_voices) { if (v.state == PLAYS && v.wave->name == key) { return true; } }
	return false;
}

void ol_sound_loop(const char* name, int owner, OlPoint where, bool on)
{
	const std::string key = key_of(name);
	for (Voice& v : s_voices)
	{
		if (v.state != PLAYS || !v.loop || v.owner != owner || v.wave->name != key) { continue; }
		if (!on) { v.state = ENDS; }
		return;
	}
	if (on) { start(name, true, where, 1, true, owner); }
}

void ol_sound_ear(OlPoint where, float yaw)
{
	s_ear = where;
	s_ear_yaw = yaw;
	for (Voice& v : s_voices) { if (v.state == PLAYS && v.placed) { place(v); } }
}

void ol_sound_free(bool all)
{
	for (Voice& v : s_voices) { int plays = PLAYS; v.state.compare_exchange_strong(plays, ENDS); }
	// The mixer may be in the middle of one: it sees the end at its next call.
	for (const uint64_t from = ol_time_us(); s_mixing && ol_time_us() - from < 100000;) { ol_sleep_ms(1); }
	for (Voice& v : s_voices) { v.state = FREE; }
	size_t n = 0;
	for (Wave* w : s_waves)
	{
		if (w->keep && !all) { s_waves[n++] = w; continue; }
		s_bytes -= w->bytes;
		free(w->file);
		delete w;
	}
	s_waves.resize(n);
}

extern "C" void ol_sound_mix(int16_t* out, int frames)
{
	static int32_t sum[512];
	s_mixing = true;
	while (frames > 0)
	{
		const int n = std::min(frames, 256);
		memset(sum, 0, size_t(n) * 8);
		for (Voice& v : s_voices)
		{
			const int state = v.state.load(std::memory_order_acquire);
			if (state == FREE) { continue; }
			if (state == ENDS) { v.state = FREE; continue; }
			const Wave& w = *v.wave;
			const int left = v.left, right = v.right;
			uint32_t at = v.at;
			for (int i = 0; i < n; i++, at += v.step)
			{
				uint32_t k = at >> 12;
				if (k + 1 >= w.count)
				{
					if (!v.loop) { v.state = FREE; break; }
					at = k = 0;
				}
				int a, b;
				if (w.wide) { int16_t s[2]; memcpy(s, w.data + k * 2, 4); a = s[0]; b = s[1]; }
				else { a = (w.data[k] - 128) << 8; b = (w.data[k + 1] - 128) << 8; }
				const int s = a + (((b - a) * int(at & 4095)) >> 12);
				sum[i * 2] += s * left >> 8;
				sum[i * 2 + 1] += s * right >> 8;
			}
			v.at = at;
		}
		const int percent = s_percent;
		for (int i = 0; i < n * 2; i++) { out[i] = int16_t(std::clamp(sum[i] / 2 * percent / 100, -32768, 32767)); }
		out += n * 2;
		frames -= n;
	}
	s_mixing = false;
}
