// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The game's own menus: its pictures of 640 by 480, its fonts and its words
// (LOCAL.MSG), drawn in the middle of a page of 800 by 480. This file draws a
// page and says which row is at a place; the platform asks the player.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

enum { OL_PAGE_W = 800, OL_PAGE_H = 480, OL_WINDOW_W = 282, OL_WINDOW_H = 214 };  // the window: as OL_SAVE_W, OL_SAVE_H

enum OlLook {
	OL_LOOK_TRAIN,    // the main menu
	OL_LOOK_FIRE,     // the difficulty
	OL_LOOK_DESERT,   // the menu in the game, questions
	OL_LOOK_LOAD,     // nine places, a window with the picture of the saved game, a button
	OL_LOOK_SAVE,
	OL_LOOK_VOLUMES,  // sliders and a button
	OL_LOOK_OPTIONS,  // values in boxes and a button
	OL_LOOK_LEVELS,   // two lists: `split` rows in the first; a line for what is chosen; a button
	OL_LOOK_KEYS,     // a table of three columns and a button
	OL_LOOK_PAPER,    // for a wait, or a message with a row under it
};
struct OlRow {
	std::string text, value;
	int percent = -1;  // of a slider
	bool dim = false;  // cannot be chosen, or there is nothing
};
struct OlPage {
	OlLook look = OL_LOOK_DESERT;
	std::string title, note;                     // note: a line at the bottom
	std::vector<OlRow> rows;                     // the last one is the button, on a page with a button
	int row = 0;                                 // the chosen one
	int split = 0;
	std::vector<std::string> table;              // KEYS: three for each line
	const uint8_t* window = nullptr;             // LOAD, SAVE: OL_WINDOW_W by OL_WINDOW_H pixels...
	const uint8_t* window_rgb = nullptr;         // ...and their 256 colours
	std::string window_text;                     // in place of a picture
	int pointer_x = -1, pointer_y = -1;          // of the mouse, on the page; below 0: none
};

bool ol_menu_open(void);   // false: the pictures are not on the card
void ol_menu_close(void);  // gives the memory back
void ol_menu_draw(uint16_t* page, const OlPage& p);  // RGB565
int  ol_menu_at(const OlPage& p, int x, int y);      // the row at a place of the page, -1: none
int  ol_menu_percent_at(const OlPage& p, int row, int x);  // of a slider
// Letters over a film: in the middle of the page, light with a dark edge.
void ol_menu_words(uint16_t* page, const char* text, int bottom, bool small);
const char* ol_word(int number, const char* otherwise);    // a line of LOCAL.MSG
