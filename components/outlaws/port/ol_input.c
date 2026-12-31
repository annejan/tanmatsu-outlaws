// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's keys, a USB keyboard, a USB mouse and a USB gamepad. The BSP's
// queue has 32 places and loses what does not fit: a task empties it at
// once, also while a level loads. While the menu is open the events go on to
// it. The pad and the mouse come from tpk_badge_hid, asked once in a picture.
// After df_keys.c and df_usb.c of tanmatsu-darkforces.

#include <stdatomic.h>
#include <string.h>

#include "badge_hid_host.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "ol_badge.h"
#include "tpk_menu_port.h"

static const char TAG[] = "ol-input";

static const struct {
    uint16_t code;
    uint8_t  key;
} keys[] = {
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_UP, OL_KEY_FORWARD},
    {BSP_INPUT_SCANCODE_W, OL_KEY_FORWARD},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN, OL_KEY_BACK},
    {BSP_INPUT_SCANCODE_S, OL_KEY_BACK},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT, OL_KEY_LEFT},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, OL_KEY_RIGHT},
    {BSP_INPUT_SCANCODE_A, OL_KEY_STEP_LEFT},
    {BSP_INPUT_SCANCODE_D, OL_KEY_STEP_RIGHT},
    {BSP_INPUT_SCANCODE_LEFTSHIFT, OL_KEY_RUN},
    {BSP_INPUT_SCANCODE_RIGHTSHIFT, OL_KEY_RUN},
    {BSP_INPUT_SCANCODE_C, OL_KEY_CROUCH},
    {BSP_INPUT_SCANCODE_E, OL_KEY_USE},
    {BSP_INPUT_SCANCODE_ENTER, OL_KEY_USE},
    {BSP_INPUT_SCANCODE_LEFTCTRL, OL_KEY_FIRE},
    {BSP_INPUT_SCANCODE_LEFTALT, OL_KEY_FIRE2},
    {BSP_INPUT_SCANCODE_R, OL_KEY_RELOAD},
    {BSP_INPUT_SCANCODE_Q, OL_KEY_NEXT},
    {BSP_INPUT_SCANCODE_TAB, OL_KEY_NEXT},
    {BSP_INPUT_SCANCODE_I, OL_KEY_ITEM_NEXT},
    {BSP_INPUT_SCANCODE_U, OL_KEY_ITEM_USE},
    {BSP_INPUT_SCANCODE_L, OL_KEY_LAMP},
    {BSP_INPUT_SCANCODE_1, OL_KEY_WEAPON_1},
    {BSP_INPUT_SCANCODE_2, OL_KEY_WEAPON_1 + 1},
    {BSP_INPUT_SCANCODE_3, OL_KEY_WEAPON_1 + 2},
    {BSP_INPUT_SCANCODE_4, OL_KEY_WEAPON_1 + 3},
    {BSP_INPUT_SCANCODE_5, OL_KEY_WEAPON_1 + 4},
    {BSP_INPUT_SCANCODE_6, OL_KEY_WEAPON_1 + 5},
    {BSP_INPUT_SCANCODE_7, OL_KEY_WEAPON_1 + 6},
    {BSP_INPUT_SCANCODE_8, OL_KEY_WEAPON_1 + 7},
    {BSP_INPUT_SCANCODE_9, OL_KEY_WEAPON_1 + 8},
    {BSP_INPUT_SCANCODE_T, OL_KEY_LOOK_UP},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGUP, OL_KEY_LOOK_UP},
    {BSP_INPUT_SCANCODE_G, OL_KEY_LOOK_DOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGDN, OL_KEY_LOOK_DOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME, OL_KEY_CENTRE},
    {BSP_INPUT_SCANCODE_F, OL_KEY_CENTRE},
    {BSP_INPUT_SCANCODE_ESC, OL_KEY_MENU},
};
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static QueueHandle_t bsp_queue, menu_queue;
static TaskHandle_t  task;
static atomic_bool   in_menu;
static atomic_uint   down[OL_KEY_COUNT];  // how many keys for this are down
static atomic_uint   hits[OL_KEY_COUNT];
static bool          held[COUNT(keys) + 3];  // by the drain task only
static volatile bool usb_started;

static void set(size_t slot, int key, bool is) {
    if (held[slot] == is) {
        return;  // the keyboard's own repeat
    }
    held[slot] = is;
    if (is) {
        atomic_fetch_add(&down[key], 1);
        atomic_fetch_add(&hits[key], 1);
    } else {
        atomic_fetch_sub(&down[key], 1);
    }
}

static void on_event(const bsp_input_event_t* event) {
    if (event->type == INPUT_EVENT_TYPE_SCANCODE) {
        uint32_t   code = event->args_scancode.scancode;
        const bool is   = (code & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0;
        code &= ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER;
        for (size_t i = 0; i < COUNT(keys); i++) {
            if (keys[i].code == code) {
                set(i, keys[i].key, is);
            }
        }
    } else if (event->type == INPUT_EVENT_TYPE_NAVIGATION) {
        // The three space bars have one scancode together: only here they differ.
        // A USB keyboard sends the middle one.
        switch (event->args_navigation.key) {
            case BSP_INPUT_NAVIGATION_KEY_SPACE_L: set(COUNT(keys), OL_KEY_FIRE, event->args_navigation.state); break;
            case BSP_INPUT_NAVIGATION_KEY_SPACE_M: set(COUNT(keys) + 1, OL_KEY_JUMP, event->args_navigation.state); break;
            case BSP_INPUT_NAVIGATION_KEY_SPACE_R: set(COUNT(keys) + 2, OL_KEY_FIRE2, event->args_navigation.state); break;
            case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
            case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
                if (event->args_navigation.state) {
                    ol_volume_step(event->args_navigation.key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP ? 1 : -1);
                }
                break;
            default: break;
        }
    } else if (event->type == INPUT_EVENT_TYPE_ACTION && event->args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
               event->args_action.state) {
        ol_tanmatsu_leave();
    }
}

static void drain_task(void* arg) {
    (void)arg;
    bsp_input_event_t event;
    for (;;) {
        if (xQueueReceive(bsp_queue, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (event.type == INPUT_EVENT_TYPE_ACTION && event.args_action.type == BSP_INPUT_ACTION_TYPE_AUDIO_JACK) {
            ol_volume_launcher();  // it has one for headphones and one for the speaker
            continue;
        }
        const bool press = event.type == INPUT_EVENT_TYPE_SCANCODE
                               ? (event.args_scancode.scancode & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0
                               : event.type != INPUT_EVENT_TYPE_NAVIGATION || event.args_navigation.state;
        if (atomic_load(&in_menu)) {
            xQueueSend(menu_queue, &event, 0);
            if (press) {
                continue;  // a release also counts here: the key may have gone down in the game
            }
        }
        on_event(&event);
    }
}

static void usb_task(void* arg) {
    (void)arg;
    // Let the app get through its start first.
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_err_t err = bsp_power_set_usb_host_boost_enabled(true);
    if (err == ESP_OK) {
        err = badge_hid_init(bsp_queue);
        if (err != ESP_OK) {
            bsp_power_set_usb_host_boost_enabled(false);
        }
    }
    if (err == ESP_OK) {
        usb_started = true;
        ESP_LOGI(TAG, "USB host started");
    } else {
        ESP_LOGW(TAG, "USB host failed: %s", esp_err_to_name(err));
    }
    vTaskDelete(NULL);
}

void ol_input_start(void) {
    menu_queue = xQueueCreate(32, sizeof(bsp_input_event_t));
    if (menu_queue == NULL || bsp_input_get_queue(&bsp_queue) != ESP_OK || bsp_queue == NULL) {
        ESP_LOGE(TAG, "No keys");
        return;
    }
    xTaskCreatePinnedToCore(drain_task, "ol-keys", 4096, NULL, 6, &task, 1);
    xTaskCreatePinnedToCore(usb_task, "ol-usb", 4096, NULL, 4, NULL, 1);
}

void ol_input_stop(void) {
    if (task != NULL && task != xTaskGetCurrentTaskHandle()) {
        vTaskDelete(task);
        task = NULL;
    }
    if (usb_started) {
        usb_started = false;
        // With a device still in, the deinit refuses and the power stays on:
        // the restart that follows resets the host.
        if (badge_hid_deinit() == ESP_OK) {
            bsp_power_set_usb_host_boost_enabled(false);
        }
    }
}

void ol_input_menu(bool open) {
    if (open) {
        xQueueReset(menu_queue);
    }
    atomic_store(&in_menu, open);
    for (int i = 0; i < OL_KEY_COUNT; i++) {
        atomic_store(&hits[i], 0);
    }
}

bool ol_key_down(int key) { return atomic_load(&down[key]) != 0; }
bool ol_key_hit(int key) { return atomic_exchange(&hits[key], 0) != 0; }

// ---- USB, asked by the game's task or by the menu on it ----------------------

static badge_hid_state_t state;
static int               mouse_x, mouse_y, mouse_scroll;

// `menu`: a menu looks seldom, because it draws pages and reads files. It gets
// the presses in between one by one.
static void ask(bool menu, int* dx, int* dy, int* wheel) {
    *dx = *dy = *wheel = 0;
    if (!usb_started) {
        return;
    }
    const bool seen = state.mouse_seen;
    if (menu) {
        badge_hid_look(&state);
    } else {
        badge_hid_take_state(&state, true, true);
    }
    if (state.mouse_seen) {
        if (seen) {
            *dx    = state.mouse_x - mouse_x;
            *dy    = state.mouse_y - mouse_y;
            *wheel = state.mouse_scroll - mouse_scroll;
        }
        mouse_x      = state.mouse_x;
        mouse_y      = state.mouse_y;
        mouse_scroll = state.mouse_scroll;
    }
}

static float axis(uint8_t value) {
    const float f    = ((float)value - 128.0f) / 127.0f;
    const float size = f < 0 ? -f : f;
    if (size < 0.15f) {
        return 0;
    }
    const float out = (size > 1 ? 1 : size - 0.15f) / 0.85f;
    return f < 0 ? -out : out;
}

// Asks the USB side; the pad's state is of this moment.
void ol_mouse(int* dx, int* dy, uint8_t* buttons) {
    int wheel;
    ask(false, dx, dy, &wheel);
    *buttons = state.mouse_seen ? state.mouse.buttons.val & 7 : 0;
}

void ol_pad(ol_pad_t* out) {
    memset(out, 0, sizeof(*out));
    // Not device_connected: that is false after any device was unplugged.
    if (!state.gamepad_seen || !state.gamepad.valid) {
        return;
    }
    const gamepad_report_t* g = &state.gamepad;
    out->there                = true;
    out->lx                   = axis(g->lx);
    out->ly                   = -axis(g->ly);
    out->rx                   = axis(g->rx);
    out->ry                   = -axis(g->ry);
    out->lt                   = g->buttons.l2 && g->lt == 0 ? 1.0f : (float)g->lt / 255.0f;
    out->rt                   = g->buttons.r2 && g->rt == 0 ? 1.0f : (float)g->rt / 255.0f;
    out->keys[OL_KEY_ITEM_USE]    = g->dpad_up;
    out->keys[OL_KEY_LAMP]        = g->dpad_down;
    out->keys[OL_KEY_ITEM_BEFORE] = g->dpad_left;
    out->keys[OL_KEY_ITEM_NEXT]   = g->dpad_right;
    out->keys[OL_KEY_RUN]             = g->buttons.l1 || g->buttons.l3;
    out->keys[OL_KEY_JUMP]            = g->buttons.a;
    out->keys[OL_KEY_CROUCH]          = g->buttons.b;
    out->keys[OL_KEY_USE]             = g->buttons.x;
    out->keys[OL_KEY_CENTRE]          = g->buttons.r3;
    out->keys[OL_KEY_FIRE]            = out->rt > 0.4f;
    out->keys[OL_KEY_FIRE2]           = out->lt > 0.4f;
    out->keys[OL_KEY_MENU]            = g->buttons.start;
    out->keys[OL_KEY_RELOAD]          = g->buttons.y;
    out->keys[OL_KEY_NEXT]            = g->buttons.r1;
    out->keys[OL_KEY_BEFORE]          = g->buttons.select;
}

void ol_input_forget(void) {
    int dx, dy, wheel;
    ask(false, &dx, &dy, &wheel);
}

// ---- What the menu asks (tpk_menu_port.h) ------------------------------------

bool tpk_menu_port_event(bsp_input_event_t* event) {
    return menu_queue != NULL && xQueueReceive(menu_queue, event, 0) == pdTRUE;
}

void tpk_menu_port_usb(tpk_menu_usb_t* usb) {
    memset(usb, 0, sizeof(*usb));
    ask(true, &usb->dx, &usb->dy, &usb->wheel);
    usb->pad    = state.gamepad_seen;
    usb->report = state.gamepad;
    if (state.mouse_seen) {
        usb->buttons = state.mouse.buttons.val & 3;
        usb->pressed = state.mouse_pressed & 3;
    }
}

uint32_t tpk_menu_port_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
void     tpk_menu_port_wait(void) { vTaskDelay(pdMS_TO_TICKS(10)); }
