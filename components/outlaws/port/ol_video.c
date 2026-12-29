// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The 8-bit picture on the panel. The CPU turns it into RGB565 through a
// table, then tpk_display scales and turns it on the second core while the
// game goes on. Three pictures: one is read by the scaler, one may wait, one
// is drawn. After df_video.c of tanmatsu-darkforces. The menu has two
// pictures of the panel's size while it is open.

#include <stdio.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ol_badge.h"
#include "ol_port.h"
#include "tpk_display.h"
#include "tpk_menu.h"

static const char TAG[] = "ol-video";

// In internal RAM, as all of this file (linker.lf).
__attribute__((aligned(64))) uint8_t ol_frame[OL_MAX_WIDTH * OL_MAX_HEIGHT];

static uint16_t*          pictures[3];
static unsigned           next_picture;
static uint16_t*          pages[2];
static uint16_t          lut[256];
static int                width = 400, height = 240;
uint32_t                  ol_video_us;  // spent on pictures, without the wait for a free one

// `n` is a multiple of 4.
static void IRAM_ATTR __attribute__((noinline)) convert(uint16_t* restrict dst, const uint8_t* restrict src, uint32_t n) {
    const uint32_t* s = (const uint32_t*)src;
    uint32_t*       d = (uint32_t*)dst;
    for (uint32_t i = 0; i < n / 4; i++) {
        const uint32_t p = s[i];
        d[2 * i]         = lut[p & 0xff] | ((uint32_t)lut[(p >> 8) & 0xff] << 16);
        d[2 * i + 1]     = lut[(p >> 16) & 0xff] | ((uint32_t)lut[p >> 24] << 16);
    }
}

static uint16_t* free_picture(uint16_t** list, int count) {
    for (;;) {
        for (int i = 0; i < count; i++) {
            const int k = (int)((next_picture + (unsigned)i) % (unsigned)count);
            if (!tpk_display_picture_busy(list[k])) {
                next_picture = (unsigned)(k + 1) % (unsigned)count;
                return list[k];
            }
        }
        vTaskDelay(1);
    }
}

bool ol_video_size(int w, int h) {
    if (w < 64 || h < 64 || w > OL_MAX_WIDTH || h > OL_MAX_HEIGHT || (w & 3) != 0) {
        ESP_LOGE(TAG, "A picture of %dx%d does not fit", w, h);
        return false;
    }
    width  = w;
    height = h;
    // 200 lines were made for pixels that are 1.2 times as tall as wide.
    tpk_display_present_wait_ms(500);
    tpk_display_set_pixel_aspect(h == 200 ? 1.2f : 1.0f);
    return tpk_display_set_picture_size((size_t)w, (size_t)h) == ESP_OK;
}

void ol_video_show(const uint8_t* pixels, const uint8_t* rgb) {
    uint16_t*     picture = free_picture(pictures, 3);
    const int64_t start   = esp_timer_get_time();
    for (int i = 0; i < 256; i++, rgb += 3) {
        lut[i] = (uint16_t)(((rgb[0] & 0xf8) << 8) | ((rgb[1] & 0xfc) << 3) | (rgb[2] >> 3));
    }
    convert(picture, pixels, (uint32_t)(width * height));
    tpk_display_present_async(picture);
    ol_video_us += (uint32_t)(esp_timer_get_time() - start);
}

bool ol_video_shot(const char* name) {
    char path[80];
    snprintf(path, sizeof(path), OL_GAME_DIR "/%s", name);
    return tpk_display_dump(path, false) == ESP_OK;
}

bool ol_video_start(void) {
    for (int i = 0; i < 3; i++) {
        pictures[i] = tpk_display_alloc_buffer(OL_MAX_WIDTH, OL_MAX_HEIGHT);
        if (pictures[i] == NULL) {
            return false;
        }
    }
    if (tpk_display_init(OL_MAX_WIDTH, OL_MAX_HEIGHT) != ESP_OK) {
        return false;
    }
    // One picture now: the task that shows them is made with the first, while
    // internal memory is free.
    memset(pictures[0], 0, OL_MAX_WIDTH * OL_MAX_HEIGHT * 2);
    tpk_display_present_async(pictures[0]);
    return true;
}

void ol_video_stop(void) { tpk_display_present_wait_ms(500); }

// ---- The menu ----------------------------------------------------------------

uint16_t* ol_page(void) { return free_picture(pages, 2); }

void ol_page_show(const uint16_t* picture) { tpk_display_present_async(picture); }

static const tpk_key_row_t key_rows[] = {
    {"Walk", "Arrows, W and S", "Left stick"},
    {"Turn", "Arrows, mouse", "Right stick"},
    {"Step aside", "A and D", "Left stick"},
    {"Run", "Shift", "L1 or left stick down"},
    {"Jump", "Middle space bar", "A"},
    {"Crouch, swim down", "C", "B"},
    {"Open, push", "E, Enter", "X"},
    {"Fire", "Left space bar", "Right trigger"},
    {"The other way to fire", "Right space bar", "Left trigger"},
    {"Load", "R", "Y"},
    {"Weapon", "1 to 9, Q: next", "R1: next, Select: before"},
    {"Choose an item", "I", "D-pad left and right"},
    {"Use the item", "U", "D-pad up"},
    {"Lantern", "L", "D-pad down"},
    {"Look up and down", "T and G, F: ahead", "Right stick, its button"},
    {"Menu", "Esc", "Start"},
    {"Leave the game", "Power button", "In the menu"},
};

const tpk_key_row_t* ol_key_rows(int* count) {
    *count = sizeof(key_rows) / sizeof(key_rows[0]);
    return key_rows;
}

static tpk_menu_config_t config = {
    .machine   = OL_TITLE,
    .picture   = ol_page,
    .show      = ol_page_show,
    .volume    = ol_volume_step,
    .idle      = ol_progress,
    .keys      = key_rows,
    .key_count = sizeof(key_rows) / sizeof(key_rows[0]),
    .accent    = 0xD08030,
};

// The menu takes a break of 250 ms for a new menu. Before that it believes
// that its pictures still hold the last page, and that a button of the pad
// that is down was let go.
#define MENU_BREAK_MS 260
static int64_t closed_at = -MENU_BREAK_MS * 1000;

bool ol_pages_open(void) {
    if (pages[0] != NULL) {
        return true;
    }
    const int64_t closed_ms = (esp_timer_get_time() - closed_at) / 1000;
    if (closed_ms < MENU_BREAK_MS) {
        vTaskDelay(pdMS_TO_TICKS(MENU_BREAK_MS - closed_ms));
    }
    pages[0] = tpk_display_alloc_buffer(TPK_MENU_W, TPK_MENU_H);
    pages[1] = tpk_display_alloc_buffer(TPK_MENU_W, TPK_MENU_H);
    if (pages[0] == NULL || pages[1] == NULL) {
        heap_caps_free(pages[0]);
        heap_caps_free(pages[1]);
        pages[0] = pages[1] = NULL;
        return false;
    }
    tpk_display_present_wait_ms(500);
    tpk_display_set_pixel_aspect(1.0f);
    tpk_display_set_picture_size(TPK_MENU_W, TPK_MENU_H);
    tpk_menu_init(&config);
    ol_input_menu(true);
    return true;
}

void ol_pages_close(void) {
    if (pages[0] == NULL) {
        return;
    }
    ol_input_menu(false);
    ol_video_size(width, height);  // waits until the panel has the last page
    for (int i = 0; i < 2; i++) {
        while (tpk_display_picture_busy(pages[i])) {
            vTaskDelay(1);
        }
        heap_caps_free(pages[i]);
        pages[i] = NULL;
    }
    closed_at = esp_timer_get_time();
}
