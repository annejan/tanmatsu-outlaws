// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The films, as tools/mkcard.py makes them: an AVI file with Motion JPEG and
// IMA ADPCM, beside it the words as .srt. One plays at a time. This file
// reads, keeps the time and gives the sound; the platform decodes and shows
// the pictures.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
// False: not there, not whole or not such a file, and why is in the log.
// rate: of the sound that ol_film_mix() must give; 0: without sound.
bool ol_film_open(const char* path, int rate);
void ol_film_close(void);
bool ol_film_work(void);   // reads ahead, a piece; false: enough for now
bool ol_film_ended(void);  // the last picture had its time, or the file cannot be read on
// The picture that belongs to this moment, or null when it was given before.
// It stays until the next call.
const uint8_t* ol_film_picture(size_t* size);
void ol_film_size(int* w, int* h);
float ol_film_seconds(void);
const char* ol_film_words(void);  // what is said now, lines with "\n" between them; "": nothing
extern "C" {
#endif
void ol_film_volume(int percent);
void ol_film_mix(int16_t* stereo, int frames);  // adds to what is there
#ifdef __cplusplus
}
#endif
