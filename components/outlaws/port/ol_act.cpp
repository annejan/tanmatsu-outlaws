// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// After next_act() of the port kit's tpk_menu.c, with the same questions to
// ol_input.c (tpk_menu_port.h).
#include "ol_act.h"

#include <string.h>

#include "ol_badge.h"
extern "C" {
#include "tpk_menu_port.h"
}

int act_x = TPK_MENU_W / 2, act_y = TPK_MENU_H / 2;
bool act_pointer;

namespace {

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, DIRS = 15, PAD_A = 16, PAD_B = 32, PAD_CLOSE = 64, PAD_START = 128 };
const uint32_t DELAY_MS = 400, STEP_MS = 120;

bool s_looked;
uint32_t s_looked_ms, s_held, s_pad, s_pad_new, s_repeat, s_repeat_at;
uint8_t s_mouse_new, s_mouse;
int s_wheel;

Act direction(uint32_t bits) { return bits & UP ? ACT_UP : bits & DOWN ? ACT_DOWN : bits & LEFT ? ACT_LEFT : ACT_RIGHT; }

Act from_event(const bsp_input_event_t& e)
{
	if (e.type == INPUT_EVENT_TYPE_ACTION) { return e.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && e.args_action.state ? ACT_POWER : ACT_NONE; }
	if (e.type == INPUT_EVENT_TYPE_KEYBOARD) { return ACT_OTHER; }
	if (e.type != INPUT_EVENT_TYPE_NAVIGATION) { return ACT_NONE; }
	uint32_t dir = 0;
	Act act = ACT_NONE;
	switch (e.args_navigation.key)
	{
	case BSP_INPUT_NAVIGATION_KEY_UP: dir = UP; break;
	case BSP_INPUT_NAVIGATION_KEY_DOWN: dir = DOWN; break;
	case BSP_INPUT_NAVIGATION_KEY_LEFT: dir = LEFT; break;
	case BSP_INPUT_NAVIGATION_KEY_RIGHT: dir = RIGHT; break;
	case BSP_INPUT_NAVIGATION_KEY_RETURN: case BSP_INPUT_NAVIGATION_KEY_SPACE_L: case BSP_INPUT_NAVIGATION_KEY_SPACE_M: case BSP_INPUT_NAVIGATION_KEY_SPACE_R: act = ACT_CHOOSE; break;
	case BSP_INPUT_NAVIGATION_KEY_ESC: act = e.args_navigation.modifiers & BSP_INPUT_MODIFIER_FUNCTION ? ACT_CLOSE : ACT_BACK; break;
	case BSP_INPUT_NAVIGATION_KEY_BACKSPACE: act = ACT_BACK; break;
	case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP: case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
		if (!e.args_navigation.state) { return ACT_NONE; }
		ol_volume_step(e.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP ? 1 : -1);
		return ACT_VOLUME;
	default: return e.args_navigation.state ? ACT_OTHER : ACT_NONE;
	}
	if (!e.args_navigation.state) { s_held &= ~dir; return ACT_NONE; }
	act_pointer = false;
	s_held |= dir;
	return dir ? direction(dir) : act;
}

uint32_t pad_bits(const tpk_menu_usb_t& usb)
{
	if (!usb.pad || !usb.report.valid) { return 0; }
	const gamepad_report_t& p = usb.report;
	uint32_t bits = 0;
	if (p.buttons.up || p.ly < 64) { bits |= UP; }
	if (p.buttons.down || p.ly > 192) { bits |= DOWN; }
	if (p.buttons.left || p.lx < 64) { bits |= LEFT; }
	if (p.buttons.right || p.lx > 192) { bits |= RIGHT; }
	if (p.buttons.a) { bits |= PAD_A; }
	if (p.buttons.b) { bits |= PAD_B; }
	if (p.buttons.start) { bits |= p.buttons.select ? PAD_CLOSE : PAD_START; }
	if (p.buttons.home) { bits |= PAD_CLOSE; }
	return bits;
}

int limit(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }

}  // namespace

Act act_next(void)
{
	ol_progress();
	// The first look for a while: what is down now is not a press, and how far
	// the mouse went meanwhile is not a move. What was pressed while a page was
	// drawn comes with the next look (badge_hid_look()).
	const uint32_t now = tpk_menu_port_ms();
	const bool fresh = !s_looked || now - s_looked_ms > 250;
	s_looked = true;
	s_looked_ms = now;
	tpk_menu_usb_t usb;
	if (fresh)
	{
		s_held = s_pad_new = s_repeat = 0;
		s_mouse_new = 0;
		s_wheel = 0;
		tpk_menu_port_usb(&usb);
		s_pad = pad_bits(usb);
		s_mouse = usb.buttons;
	}
	bsp_input_event_t event;
	while (tpk_menu_port_event(&event))
	{
		const Act act = from_event(event);
		if (act != ACT_NONE) { return act; }
	}
	if (!fresh)
	{
		tpk_menu_port_usb(&usb);
		const uint32_t pad = pad_bits(usb);
		s_pad_new |= pad & ~s_pad;
		s_pad = pad;
		s_mouse_new |= usb.pressed;
		s_mouse = usb.buttons;
		s_wheel += usb.wheel;
		if (usb.dx || usb.dy)
		{
			act_x = limit(act_x + usb.dx, TPK_MENU_W - 1);
			act_y = limit(act_y + usb.dy, TPK_MENU_H - 1);
			act_pointer = true;
			return s_mouse & 1 && !(s_mouse_new & 1) ? ACT_DRAG : ACT_POINT;
		}
	}
	if (s_mouse_new)
	{
		const bool left = s_mouse_new & 1;
		s_mouse_new &= left ? ~1 : ~2;
		// Nobody saw where a click without a pointer would land: it shows it.
		const bool blind = left && !act_pointer;
		act_pointer = true;
		return !left ? ACT_BACK : blind ? ACT_POINT : ACT_CLICK;
	}
	if (s_wheel)
	{
		const bool up = s_wheel > 0;
		s_wheel += up ? -1 : 1;
		return up ? ACT_UP : ACT_DOWN;
	}
	if (s_pad_new)
	{
		act_pointer = false;
		const uint32_t bits = s_pad_new;
		s_pad_new = 0;
		if (bits & PAD_CLOSE) { return ACT_CLOSE; }
		if (bits & PAD_B) { return ACT_BACK; }
		if (bits & PAD_A) { return ACT_CHOOSE; }
		if (bits & PAD_START) { return ACT_START; }
		return direction(bits);
	}
	// A direction that is held comes again.
	const uint32_t held = s_held | (s_pad & DIRS);
	if (!held || held != s_repeat) { s_repeat = held; s_repeat_at = now + DELAY_MS; }
	else if (int32_t(now - s_repeat_at) >= 0) { s_repeat_at = now + STEP_MS; return direction(held); }
	tpk_menu_port_wait();
	return ACT_NONE;
}
