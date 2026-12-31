// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The port kit's real code behind a USB gamepad and a mouse, with the
// player's reports put in where the USB host gives them. Built with the kit's
// own stubs, after its test_look.c; the linker drops what starts the host.
#include <assert.h>

// The clock is the test's: the stub's stands still.
#define esp_timer_get_time stub_timer
#include "esp_timer.h"
#undef esp_timer_get_time
extern int64_t esp_timer_get_time(void);

#define badge_hid_init   unused_init
#define badge_hid_deinit unused_deinit
#include "../../../port-kit/components/tpk_badge_hid/src/badge_hid_host.c"

static gamepad_report_t pad_now;
static mouse_report_t   mouse_now;
static const uint8_t    data[8];

gamepad_report_t handle_gamepad_event(const uint8_t* const d, const int length) {
    (void)d, (void)length;
    return pad_now;
}
mouse_report_t handle_mouse_event(const uint8_t* const d, const int length) {
    (void)d, (void)length;
    return mouse_now;
}

void usb_reset(void) {
    memset((void*)&hid_state, 0, sizeof(hid_state));
    memset(&look, 0, sizeof(look));
}
void usb_pad(const gamepad_report_t* report) {
    pad_now = *report;
    hid_host_generic_report_callback(data, sizeof(data));
}
void usb_pad_gone(void) {
    memset((void*)&hid_state.gamepad, 0, sizeof(hid_state.gamepad));
    hid_state.device_connected = false;
}
void usb_mouse(int dx, int dy, int buttons) {
    mouse_now = (mouse_report_t){.x_displacement = (int16_t)dx, .y_displacement = (int16_t)dy, .valid = true};
    mouse_now.buttons.val = (uint8_t)buttons;
    hid_host_mouse_report_callback(data, sizeof(data));
}
