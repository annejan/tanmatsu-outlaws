// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Outlaws for the Tanmatsu: brings up the badge, reports a crash of the
// previous run, mounts the SD card and hands over to the game
// (components/outlaws), which checks its files itself. After main.c of
// tanmatsu-darkforces, with the port kit's menu for the messages.
//
// The order is the port kit's (examples/minimal/main/main.c): the crash
// record first, then the SD log, the build stamp and the report. A run after
// a crash only reports it and goes back to the launcher.

#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>

#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ol_badge.h"
#include "tpk_crashlog.h"
#include "tpk_sdlog.h"

static const char TAG[] = "main";

// A card that was busy in the launcher a moment ago can need a second try.
// The game keeps its archives open: 12 at most.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount_advanced(BSP_STORAGE_TYPE_SDCARD, OL_SD_MOUNT, 20, false);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

// The time of a file on the card is that of the launcher's time zone.
static void set_time_zone(void) {
    char         zone[64];
    size_t       size = sizeof(zone);
    nvs_handle_t nvs;
    if (nvs_open("system", NVS_READONLY, &nvs) != ESP_OK) {
        return;
    }
    if (nvs_get_str(nvs, "tz", zone, &size) == ESP_OK && zone[0] != '\0') {
        setenv("TZ", zone, 1);
        tzset();
    }
    nvs_close(nvs);
}

void app_main(void) {
    const bool crashed = tpk_crashlog_pending();

    // Never erase NVS here: the launcher's settings (WiFi) live in it.
    nvs_flash_init();
    set_time_zone();

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    if (bsp_device_initialize(&bsp_configuration) != ESP_OK) {
        bsp_device_restart_to_launcher();
        return;
    }
    ol_volume_launcher();

    const bool card = mount_sd_card() == ESP_OK;
    if (card) {
        mkdir(OL_GAME_DIR, 0777);
#ifndef OL_RELEASE
        // No serial console on the Tanmatsu: the log goes to the card.
        tpk_sdlog_start(OL_GAME_DIR "/outlaws-log.txt", OL_GAME_DIR "/outlaws-log.old.txt");
#endif
    }
#ifdef OL_TEST
    esp_log_level_set("*", ESP_LOG_INFO);
#endif
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);

    // The build stamp changes at every link: it names the build of this log.
    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "Outlaws for Tanmatsu %s, ELF %s", app->version, elf);

    // A crash early in start-up must not take its own report with it.
    tpk_crashlog_report();
    tpk_crashlog_report_stall();
    tpk_sdlog_flush();
    if (crashed) {
        // This run only reports the crash of the previous one.
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
    if (!ol_video_start()) {
        ESP_LOGE(TAG, "The display did not start");
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
    ol_tanmatsu_start(card);
}
