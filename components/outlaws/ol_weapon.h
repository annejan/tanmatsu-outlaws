// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The weapon in the marshal's hand.
#pragma once
struct OlSprite;

struct OlTrigger {
	bool fire, other;   // held down
	bool reload;        // went down
	int choose;         // 1 to 9: that weapon; 0: none
	int turn;           // -1, 1: the one before, the next
};

struct OlHands { int slot, magazine[10]; };   // to put aside at the start of a level
OlHands ol_weapon_hands(void);
void ol_weapon_start(const OlHands& hands);  // at the start of a level
void ol_weapon_new_game(void);               // all magazines full
void ol_weapon_found(const char* item);      // it came into the pockets
void ol_weapon_tick(const OlTrigger& in, float seconds);
int  ol_weapon_slot(void);
int  ol_weapon_loaded(void);                 // -1: it needs no rounds
int  ol_weapon_reserve(void);
// What to draw: false for nothing. drop: how far it is lowered, 0 to 1.
float ol_weapon_zoom(void);                  // over 1: the eye is at the rifle's scope
bool ol_weapon_picture(const OlSprite** sprite, int* frame, float* drop);
