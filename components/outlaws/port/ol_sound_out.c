// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The audio task (tpk_audio, second core) calls the game's mixer. It starts
// with the first menu: a measuring run stays silent. The music is read and
// decoded ahead by a task of low priority: the audio task never waits for the
// card.

#include <stdio.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ol_badge.h"
#include "ol_film.h"
#include "ol_music.h"
#include "ol_sound.h"
#include "tpk_audio.h"

static volatile bool     running;
static int               volume = 80;
static char              volume_text[8] = "80";
static volatile bool     changed;
static volatile uint32_t total_us, longest_us;

static void fill(int16_t* samples, int frames) {
    const int64_t start = esp_timer_get_time();
    ol_sound_mix(samples, frames);
    ol_music_mix(samples, frames);
    ol_film_mix(samples, frames);
    const uint32_t spent = (uint32_t)(esp_timer_get_time() - start);
    total_us             = total_us + spent;
    if (spent > longest_us) {
        longest_us = spent;
    }
}

static void music_task(void* arg) {
    (void)arg;
    while (running) {
        if (!ol_music_work()) {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
    vTaskDelete(NULL);
}

int ol_sound_out_start(void) {
    if (!running) {
        running = tpk_audio_start(fill) == ESP_OK;
        tpk_audio_set_volume(volume);
        if (running) {
            xTaskCreatePinnedToCore(music_task, "ol-music", 8192, NULL, 2, NULL, 1);
        }
    }
    return running ? TPK_AUDIO_SAMPLE_RATE : 0;
}

void ol_sound_out_stop(void) {
    if (running) {
        running = false;
        tpk_audio_stop();
    }
}

void ol_volume_set(int percent) {
    volume = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    snprintf(volume_text, sizeof(volume_text), "%d", volume);
    if (running) {
        tpk_audio_set_volume(volume);
    }
}
void ol_volume_step(int step) {
    ol_volume_set(volume + step * 5);
    changed = true;
}
int  ol_volume(void) { return volume; }

const char* ol_volume_text(void) { return volume_text; }

bool ol_volume_changed(void) {
    const bool was = changed;
    changed        = false;
    return was;
}

void ol_sound_out_stats(uint32_t* total, uint32_t* longest) {
    *total     = total_us;
    *longest   = longest_us;
    total_us   = 0;
    longest_us = 0;
}
