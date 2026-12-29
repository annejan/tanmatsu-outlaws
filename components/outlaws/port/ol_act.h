// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the player does while the game stands still, one thing at a time, by
// the keys, a gamepad or a mouse: for the game's own menus and the films.
#pragma once

enum Act {
	ACT_NONE,
	ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT,
	ACT_CHOOSE,  // Enter, a space bar, the pad's bottom button
	ACT_BACK,    // Esc, Backspace, the pad's right button, the right mouse button
	ACT_CLOSE,   // Fn+Esc, the pad's Home or Select and Start
	ACT_START,   // the pad's Start
	ACT_POWER,
	ACT_POINT,   // the pointer moved
	ACT_CLICK,
	ACT_DRAG,    // it moved with the left button down
	ACT_VOLUME,  // a volume key has done its work
	ACT_OTHER,   // another key
};
extern int act_x, act_y;    // the pointer, on the page
extern bool act_pointer;    // the mouse was used last: the pointer shows
Act act_next(void);         // waits some 10 ms when there is nothing
