// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The chip's JPEG decoder, for the films. After grim_port.c of tanmatsu-grim.

#include "driver/jpeg_decode.h"
#include "esp_log.h"
#include "ol_badge.h"

static const char            TAG[] = "ol-jpeg";
static jpeg_decoder_handle_t decoder;

// It wants a little internal memory that DMA can reach: opened before the
// first level.
void ol_jpeg_open(void) {
    const jpeg_decode_engine_cfg_t cfg = {.timeout_ms = 200};
    if (decoder == NULL && jpeg_new_decoder_engine(&cfg, &decoder) != ESP_OK) {
        ESP_LOGW(TAG, "No JPEG decoder: no films");
        decoder = NULL;
    }
}

void ol_jpeg_close(void) {
    if (decoder != NULL) {
        jpeg_del_decoder_engine(decoder);
        decoder = NULL;
    }
}

uint16_t* ol_jpeg_place(int w, int h, size_t* room) {
    const jpeg_decode_memory_alloc_cfg_t use = {.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER};
    if (decoder == NULL || ((w | h) & 15) != 0) {
        return NULL;
    }
    return jpeg_alloc_decoder_mem((size_t)w * (size_t)h * 2, &use, room);
}

bool ol_jpeg(const uint8_t* jpg, size_t size, int w, int h, uint16_t* out, size_t room) {
    jpeg_decode_picture_info_t info;
    if (decoder == NULL || jpeg_decoder_get_info(jpg, size, &info) != ESP_OK || (int)info.width != w || (int)info.height != h ||
        info.sample_method != JPEG_DOWN_SAMPLING_YUV420) {
        return false;
    }
    // BGR is the order that gives RGB565 as the panel has it.
    const jpeg_decode_cfg_t how = {
        .output_format = JPEG_DECODE_OUT_FORMAT_RGB565,
        .rgb_order     = JPEG_DEC_RGB_ELEMENT_ORDER_BGR,
        .conv_std      = JPEG_YUV_RGB_CONV_STD_BT601,
    };
    uint32_t made = 0;
    return jpeg_decoder_process(decoder, &how, jpg, size, (uint8_t*)out, room, &made) == ESP_OK;
}
