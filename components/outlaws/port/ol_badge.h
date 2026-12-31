// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Outlaws on the Tanmatsu: what main/ and the files of port/ share.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "tpk_menu.h"
#ifdef __cplusplus
extern "C" {
#endif

#ifndef OL_SD_MOUNT  // a test on the PC has its own
#define OL_SD_MOUNT "/sd"
#endif
#ifdef OL_RELEASE
#define OL_TITLE "Outlaws"
#else
#define OL_TITLE "Outlaws TEST"
#endif
#define OL_FOLDER   "/outlaws"  // as the player sees it on the card
#define OL_GAME_DIR OL_SD_MOUNT OL_FOLDER

enum { OL_MAX_WIDTH = 400, OL_MAX_HEIGHT = 240 };

// ol_tanmatsu.c
void ol_tanmatsu_start(bool card);  // the game on a task of its own; returns at once
void ol_tanmatsu_leave(void);  // the power button; a second call does not wait for the game
bool ol_leaving(void);
const char* ol_version(void);
void ol_progress(void);        // for the stall detector: once in each picture

// ol_app.cpp, on the game's task; returns when the player leaves
void ol_app_run(bool card);

// ol_video.c
extern uint8_t ol_frame[OL_MAX_WIDTH * OL_MAX_HEIGHT];
bool ol_video_start(void);
void ol_video_stop(void);
bool ol_pages_open(void);      // the menu's pictures; false: no memory
void ol_pages_close(void);     // back to the game's pictures
uint16_t* ol_page(void);       // while they are open: one of 800 x 480 that the panel does not hold
void ol_page_show(const uint16_t* page);
const tpk_key_row_t* ol_key_rows(int* count);  // what every key does

// ol_jpeg.c
void ol_jpeg_open(void);       // early, while there is internal memory
void ol_jpeg_close(void);
uint16_t* ol_jpeg_place(int w, int h, size_t* room);  // for a picture of whole blocks of 16 pixels; free() it
bool ol_jpeg(const uint8_t* jpg, size_t size, int w, int h, uint16_t* out, size_t room);

// ol_input.c
enum {
	OL_KEY_FORWARD, OL_KEY_BACK, OL_KEY_LEFT, OL_KEY_RIGHT, OL_KEY_STEP_LEFT, OL_KEY_STEP_RIGHT, OL_KEY_RUN, OL_KEY_JUMP,
	OL_KEY_CROUCH, OL_KEY_USE, OL_KEY_FIRE, OL_KEY_FIRE2, OL_KEY_LOOK_UP, OL_KEY_LOOK_DOWN, OL_KEY_CENTRE, OL_KEY_MENU,
	OL_KEY_RELOAD, OL_KEY_NEXT, OL_KEY_BEFORE, OL_KEY_ITEM_NEXT, OL_KEY_ITEM_BEFORE, OL_KEY_ITEM_USE, OL_KEY_LAMP,
	OL_KEY_WEAPON_1, OL_KEY_WEAPON_9 = OL_KEY_WEAPON_1 + 8,
	OL_KEY_COUNT
};
void ol_input_start(void);
void ol_input_stop(void);
void ol_input_menu(bool open);  // the keys go to the menu
void ol_input_forget(void);     // what was pressed on a pad or a mouse until now is not for the next page
bool ol_key_down(int key);
bool ol_key_hit(int key);       // it went down since the last question
typedef struct {
	bool    there;
	float   lx, ly, rx, ry;     // -1 to 1; up is above 0
	float   lt, rt;             // 0 to 1
	uint8_t keys[OL_KEY_COUNT]; // 1: a button for this is down
} ol_pad_t;
void ol_pad(ol_pad_t* out);
void ol_mouse(int* dx, int* dy, uint8_t* down);  // since the last call; bit 0 left, bit 1 right

// ol_sound_out.c
int  ol_sound_out_start(void);  // the rate; 0: no sound
void ol_sound_out_stop(void);
void ol_sound_out_stats(uint32_t* total_us, uint32_t* longest_us);  // since the last call
// The volume starts as the launcher's. One that the player sets in the game
// wins, and only that one is saved.
void ol_volume_launcher(void);  // first in app_main(): it reads the flash chip; again when headphones go in or out
void ol_volume_set(int percent);
bool ol_volume_chosen(void);    // the player set one
void ol_volume_step(int step);  // a volume key: 1 or -1
int  ol_volume(void);
const char* ol_volume_text(void);  // always the same place: a page that shows it follows the volume keys
bool ol_volume_changed(void);   // by a key, since the last question

#ifdef __cplusplus
}
#endif
