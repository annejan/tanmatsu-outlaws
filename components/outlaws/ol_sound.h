// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Sound effects: WAV files of the game, mixed to 16-bit stereo. The game calls
// everything here but ol_sound_mix(), which the platform calls from a task or
// an interrupt of its own, or never (a machine without sound).
#pragma once
#include <stdint.h>

#ifdef __cplusplus
#include "ol_trace.h"

void ol_sound_open(int rate);               // 0: no sound at all, and no file is read
void ol_sound_load(const char* wav, bool keep = false);  // read it now, not when it is first heard
void ol_sound_free(bool all);               // stop all; forget those that are not kept
unsigned ol_sound_bytes(void);
void ol_sound(const char* wav, float volume = 1);                 // in the head
void ol_sound_at(const char* wav, OlPoint where, float volume = 1);
void ol_sound_taunt(const char* wav, OlPoint where);  // what an outlaw calls
void ol_sound_loop(const char* wav, int owner, OlPoint where, bool on);
void ol_sound_ear(OlPoint where, float yaw);  // every tick
bool ol_sound_playing(const char* wav);
extern "C" {
#endif
void ol_sound_volume(int percent);
void ol_sound_volumes(int effects, int taunts);  // percent of that
void ol_sound_mix(int16_t* stereo, int frames);
#ifdef __cplusplus
}
#endif
