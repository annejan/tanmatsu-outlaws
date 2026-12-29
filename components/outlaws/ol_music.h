// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The CD's music, as Ogg Vorbis files in the folder music of the game's
// folder: trk02a.ogg is track 2 of the first disc, trk02b.ogg of the second.
// Three sides: the game says what to play, a slow task of the platform reads
// and decodes ahead, the mixer takes what is ready.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
void ol_music_open(const char* folder, int rate);  // the game's folder; before the task starts
void ol_music_script(const char* msc);             // a level's list; the same list goes on where it is
void ol_music_track(const char* track);            // "trk03a" again and again; "": silence
extern "C" {
#endif
// Reads and decodes a little. False: all is ready, come back in some 20 ms.
bool ol_music_work(void);
void ol_music_mix(int16_t* stereo, int frames);    // adds to what is there
void ol_music_volume(int percent);
void ol_music_hold(bool on);                       // for a film: silence, then on where it was
bool ol_music_there(void);                         // a track was found
void ol_music_stats(unsigned* gaps, unsigned* worked_us);  // since the last call
#ifdef __cplusplus
}
#endif
