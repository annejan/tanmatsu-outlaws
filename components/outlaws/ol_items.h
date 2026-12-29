// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The item in the hand of the player's mind: one of the pockets is chosen,
// its card stands on the bar, a key uses it. And the lantern.
#pragma once
struct OlSprite;

struct OlItemKeys {
	int turn;   // -1, 1: the item before, the next
	bool use;   // the chosen one
	bool lamp;  // the lantern, without choosing it
};
void ol_items_start(void);                          // a level begins: the lantern is out
void ol_items_tick(const OlItemKeys& in, float seconds);
const char* ol_items_chosen(void);                  // "": nothing to use
const OlSprite* ol_items_card(void);                // null: none
