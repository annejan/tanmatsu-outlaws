// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Between the game (built for the badge and for the PC) and the machine:
// port/ on the badge, tools/host/host.cpp on a PC. Everything is extern "C":
// the game is compiled with another int32_t (shim/int32_is_int.h).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// ---- What the machine has --------------------------------------------------

uint64_t ol_time_us(void);
void ol_sleep_ms(unsigned ms);
// One line, without a line feed. From any task.
void ol_log(const char* format, ...) __attribute__((format(printf, 1, 2)));
// Memory that the card's controller can write into; free() it. Null: none.
void* ol_alloc_for_card(size_t bytes);
// The size of the next pictures. False: it does not fit.
bool ol_video_size(int width, int height);
// Show a picture of 8-bit pixels. rgb: 256 times red, green, blue.
void ol_video_show(const uint8_t* pixels, const uint8_t* rgb);
// The picture that was shown last, to a file in the game's folder.
bool ol_video_shot(const char* name);

typedef struct {
	unsigned internal, internal_least, psram, psram_least;  // bytes free; least: since the last restart
	unsigned stack;                                         // bytes that the game's stack never used
	unsigned refreshes, late, longest_us;                   // of the panel, since the last restart
	unsigned output_us;                                     // spent in ol_video_show(), since the last restart
} OlMachine;
void ol_machine(OlMachine* out, bool restart);

// A fast clock for the parts of a frame.
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#define OL_CLOCK_MHZ CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ
// For a small table that a drawing loop reads for each pixel: internal RAM.
#define OL_FAST __attribute__((section(".dram1.outlaws")))
static inline uint32_t ol_clock(void) { uint32_t t; __asm__ volatile("csrr %0, mcycle" : "=r"(t)); return t; }
#else
#define OL_CLOCK_MHZ 1000
#define OL_FAST
uint32_t ol_clock(void);
#endif

#ifdef __cplusplus
}
#endif
