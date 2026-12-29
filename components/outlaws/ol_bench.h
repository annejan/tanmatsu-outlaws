// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// A script that measures: fixed views and a walk, the same pictures on the
// badge and on a PC. One command a line:
//
//   size <width> <height> <pixel aspect>
//   level <name>
//   view <name> <seconds> <x> <y> <z> <yaw> [pitch]   the eye; the same picture for so long
//   stand <x> <z> <yaw> [y]
//   path <name>                          begin to count
//   go <seconds> <forward> <side> <turn a second> [run] [use]
//   end                                  the results of the path
//   shot <file>
//   play <name> <good|bad|ugly>          with outlaws, weapons and the bar; silent
//   hunt <seconds>                       a test player runs about and shoots
#pragma once
#include <stdint.h>

#include "ol_render.h"

// Runs the lines of `text`, which it changes. `pixels` is the picture's
// memory. `turn` is called after each picture; false stops the script.
// For the walk: begin to count, count the picture drawn last (game: ol_clock()
// units spent on the turn before it), write the results to the log.
// Aims at the nearest outlaw in sight, else runs on, with the hand of a
// middling player.
struct OlControls;
void ol_test_player(OlControls& in, float seconds);
void ol_bench_begin(const char* name);
void ol_bench_add(uint32_t game, const OlCamera& camera);
void ol_bench_end(void);

bool ol_bench_run(char* text, uint8_t* pixels, bool (*turn)(void));
