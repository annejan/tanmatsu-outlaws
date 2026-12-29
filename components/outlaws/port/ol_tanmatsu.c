// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Runs the game on a task of its own and gives it a way out: leaving the
// game and the power button go back to the launcher. After df_tanmatsu.c of
// tanmatsu-darkforces.

#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "bsp/device.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "ol_badge.h"
#include "ol_port.h"
#include "tpk_crashlog.h"
#include "tpk_panel_refresh.h"
#include "tpk_profiler.h"
#include "tpk_sdlog.h"

static const char TAG[] = "outlaws";

#define GAME_STACK       (256 * 1024)  // in PSRAM
#define LEAVE_TIMEOUT_MS 4000          // for the game to stop

extern uint32_t      ol_video_us;
static TaskHandle_t  game_task_handle;
static volatile bool leaving;

static void __attribute__((noreturn)) quit_to_launcher(void) {
    static atomic_flag quitting = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&quitting)) {
        for (;;) {
            vTaskDelay(portMAX_DELAY);
        }
    }
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Quitting to the launcher");
#ifndef OL_RELEASE
    tpk_profiler_stop(OL_GAME_DIR "/outlaws-profile.bin");
#endif
    // Nothing may run on that could hold the badge on a blank screen.
    ol_sound_out_stop();
    ol_video_stop();
    ol_input_stop();
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

static void leave_task(void* arg) {
    (void)arg;
    // A second press wakes this task early.
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LEAVE_TIMEOUT_MS));
    ESP_LOGW(TAG, "Leaving without waiting for the game");
    quit_to_launcher();
}

void ol_tanmatsu_leave(void) {
    static TaskHandle_t waiting;
    if (waiting != NULL) {
        xTaskNotifyGive(waiting);
        return;
    }
    ESP_LOGI(TAG, "Power button: the game stops");
    leaving = true;
    // 8 KB: the quit flushes files and stops USB on this stack.
    xTaskCreatePinnedToCore(leave_task, "ol-leave", 8192, NULL, 7, &waiting, 1);
}

bool ol_leaving(void) { return leaving; }
const char* ol_version(void) { return esp_app_get_description()->version; }
void ol_progress(void) { tpk_crashlog_progress(); }

// ---- ol_port.h ---------------------------------------------------------------

uint64_t ol_time_us(void) { return (uint64_t)esp_timer_get_time(); }
void     ol_sleep_ms(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

// 128: a line of the L2 cache. A buffer that is not aligned to one goes
// through the driver's own few sectors. free() takes it.
void* ol_alloc_for_card(size_t bytes) { return heap_caps_aligned_alloc(128, bytes, MALLOC_CAP_SPIRAM); }

void ol_log(const char* format, ...) {
    char    line[256];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    ESP_LOGI("game", "%s", line);
}

void ol_machine(OlMachine* out, bool restart) {
    tpk_panel_refresh_stats_t panel;
    tpk_panel_refresh_stats(&panel, restart);
    out->internal       = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    out->internal_least = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    out->psram          = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    out->psram_least    = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
    out->stack          = uxTaskGetStackHighWaterMark(NULL);
    out->refreshes      = panel.refreshes;
    out->late           = panel.late;
    out->longest_us     = panel.longest_us;
    out->output_us      = ol_video_us;
    if (restart) {
        static bool counting;
        if (counting) {
            heap_caps_monitor_local_minimum_free_size_stop();
        }
        counting    = heap_caps_monitor_local_minimum_free_size_start() == ESP_OK;
        ol_video_us = 0;
    }
}

// ------------------------------------------------------------------------------

static void game_task(void* arg) {
    ol_app_run(arg != NULL);
    quit_to_launcher();
}

// A failed allocation is logged at once, at most 5 lines a second.
static void alloc_failed(size_t size, uint32_t caps, const char* function) {
    static int64_t window;
    static int     lines;
    const int64_t  now = esp_timer_get_time();
    if (now - window > 1000000) {
        window = now;
        lines  = 0;
    }
    if (++lines <= 5) {
        ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free, PSRAM %u free", (unsigned)size,
                 (unsigned)caps, function ? function : "?", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    }
}

void ol_tanmatsu_start(bool card) {
    heap_caps_register_failed_alloc_callback(alloc_failed);
    ol_input_start();
    if (xTaskCreatePinnedToCoreWithCaps(game_task, "ol-game", GAME_STACK, (void*)(intptr_t)card, 5, &game_task_handle, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        ESP_LOGE(TAG, "Not enough memory to start the game");
        quit_to_launcher();
    }
#ifndef OL_RELEASE
    tpk_profiler_start(game_task_handle, 0);
#endif
    tpk_crashlog_watch();
}
