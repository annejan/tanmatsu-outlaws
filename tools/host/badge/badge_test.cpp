// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's app on the PC: the real files of port/ but the start of the
// badge and the JPEG decoder, the port kit's real menu and the real game, on
// a badge that is played from a script. Every scenario runs by the keys alone
// and by a gamepad alone.
//
//   badge_test <card> [folder for pictures]
//
// <card> has ./outlaws/tanmatsu.lab. Run it with one that the tools of 0.1.0
// made, without the pictures of the game's own menus, and with one that they
// make now; that one also needs ./outlaws/some.avi, a film of 7 seconds.
//
// Three threads take turns, one runs at a time: the app, the task that reads
// the keys, and the script. The clock stands still while code runs and moves
// when the app waits or shows a picture, so that every run is the same.
#include <condition_variable>
#include <math.h>
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern "C" {
#include "badge_hid_host.h"  // has no extern "C" of its own
}
#include "bsp/input.h"
#include "bsp/power.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "ol_app.h"
#include "ol_badge.h"
#include "ol_enemy.h"
#include "ol_files.h"
#include "ol_film.h"
#include "ol_game.h"
#include "ol_inf.h"
#include "ol_level.h"
#include "ol_music.h"
#include "ol_port.h"
#include "ol_sound.h"
#include "ol_things.h"
#include "tpk_audio.h"
#include "tpk_display.h"

// ---- Turns and the clock -------------------------------------------------------

enum Who { APP, KEYS, SCRIPT };
static std::mutex s_lock;
static std::condition_variable s_changed;
static Who s_turn = SCRIPT;
static thread_local Who t_me = SCRIPT;
static uint64_t s_clock = 1000000, s_wake;
static bool s_app_runs, s_app_done;

static void pass(Who to)
{
	std::unique_lock<std::mutex> l(s_lock);
	s_turn = to;
	s_changed.notify_all();
	s_changed.wait(l, [] { return s_turn == t_me; });
}
static void begin_thread(Who me)
{
	t_me = me;
	std::unique_lock<std::mutex> l(s_lock);
	s_changed.wait(l, [] { return s_turn == t_me; });
}

static tpk_audio_fill_cb_t s_fill;
static int s_loudest, s_audio_starts, s_speaker = -1;
static double s_frames;

static void time_goes(uint64_t us)
{
	s_clock += us;
	if (s_fill)
	{
		s_frames += us * TPK_AUDIO_SAMPLE_RATE * 1e-6;
		static int16_t block[512 * 2];
		for (; s_frames >= 512; s_frames -= 512)
		{
			while (ol_music_work()) {}
			s_fill(block, 512);
			for (int16_t v : block) { s_loudest = std::max(s_loudest, abs(v)); }
		}
	}
	if (t_me == APP && s_app_runs && s_clock >= s_wake) { pass(SCRIPT); }
}

extern "C" {
int64_t esp_timer_get_time(void) { return int64_t(s_clock); }
uint64_t ol_time_us(void) { return s_clock; }
uint32_t ol_clock(void) { return uint32_t(s_clock * 1000); }
void ol_sleep_ms(unsigned ms) { time_goes(ms * 1000); }
void vTaskDelay(TickType_t ms) { time_goes(ms * 1000); }
const char* esp_err_to_name(esp_err_t) { return "error"; }
static std::string s_log;
void ol_log(const char* format, ...)
{
	char line[400];
	va_list args;
	va_start(args, format);
	vsnprintf(line, sizeof line, format, args);
	va_end(args);
	s_log += line;
	s_log += "\n";
}
void* ol_alloc_for_card(size_t bytes) { return malloc(bytes); }
void ol_machine(OlMachine* out, bool) { memset(out, 0, sizeof *out); }

// ---- FreeRTOS, as much as there is of it here ------------------------------------

struct queue { size_t size, count; std::vector<std::vector<uint8_t>> items; };
static queue s_bsp = { sizeof(bsp_input_event_t), 32, {} };
static Who s_keys_caller = SCRIPT;
QueueHandle_t xQueueCreate(int count, size_t size) { return new queue{ size, size_t(count), {} }; }
void xQueueReset(QueueHandle_t q) { q->items.clear(); }
BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t)
{
	if (q->items.size() >= q->count) { return 0; }
	q->items.emplace_back((const uint8_t*)item, (const uint8_t*)item + q->size);
	return pdTRUE;
}
BaseType_t xQueueReceive(QueueHandle_t q, void* out, TickType_t wait)
{
	while (q->items.empty())
	{
		if (!wait) { return 0; }
		pass(s_keys_caller);
	}
	memcpy(out, q->items[0].data(), q->size);
	q->items.erase(q->items.begin());
	return pdTRUE;
}
BaseType_t xTaskCreatePinnedToCore(void (*run)(void*), const char* name, int, void* arg, int, TaskHandle_t*, int)
{
	if (!strcmp(name, "ol-music")) { return pdPASS; }  // its work is done in time_goes()
	if (strcmp(name, "ol-keys")) { run(arg); return pdPASS; }
	std::thread([=] { begin_thread(KEYS); run(arg); }).detach();
	return pdPASS;
}
void vTaskDelete(TaskHandle_t) {}
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return nullptr; }

// ---- The board --------------------------------------------------------------------

esp_err_t bsp_input_get_queue(QueueHandle_t* out) { *out = &s_bsp; return ESP_OK; }
esp_err_t bsp_power_set_usb_host_boost_enabled(bool) { return ESP_OK; }
esp_err_t badge_hid_init(QueueHandle_t) { return ESP_OK; }
esp_err_t badge_hid_deinit(void) { return ESP_OK; }
// usb.c
void usb_reset(void);
void usb_pad(const gamepad_report_t* report);
void usb_pad_gone(void);
void usb_mouse(int dx, int dy, int buttons);
static int s_launcher = 45, s_volume_at_start = -1;
int tpk_audio_launcher_volume(void) { return s_launcher; }
void ol_volume_forget(void);  // sound.c
esp_err_t tpk_audio_start(tpk_audio_fill_cb_t fill) { s_fill = fill; s_audio_starts++; s_volume_at_start = s_speaker; return ESP_OK; }
void tpk_audio_stop(void) { s_fill = nullptr; }
void tpk_audio_set_volume(int percent) { s_speaker = percent; }

static bool s_left;
bool ol_leaving(void) { return s_left; }
void ol_tanmatsu_leave(void) { s_left = true; }
void ol_progress(void) {}
const char* ol_version(void) { return "of the test"; }

static size_t s_picture_w, s_picture_h, s_last_w, s_last_h;
static const uint16_t* s_panel;
static std::vector<uint16_t> s_last;  // a copy: the picture may be freed
static int s_shown;
static uint64_t s_page_us = 3000;  // for a page of a menu
esp_err_t tpk_display_init(size_t w, size_t h) { return tpk_display_set_picture_size(w, h); }
void tpk_display_set_pixel_aspect(float) {}
esp_err_t tpk_display_set_picture_size(size_t w, size_t h) { s_picture_w = w; s_picture_h = h; return ESP_OK; }
// As the heap of the badge, the same place again and again; cleared.
static uint16_t s_pages[2][800 * 480];
static bool s_page_used[2];
uint16_t* tpk_display_alloc_buffer(size_t w, size_t h)
{
	if (w != 800) { return (uint16_t*)calloc(w * h, 2); }
	for (int i = 0; i < 2; i++)
	{
		if (!s_page_used[i]) { s_page_used[i] = true; memset(s_pages[i], 0, sizeof s_pages[i]); return s_pages[i]; }
	}
	return nullptr;
}
void heap_caps_free(void* p)
{
	for (int i = 0; i < 2; i++) { if (p == s_pages[i]) { s_page_used[i] = false; memset(s_pages[i], 0xee, sizeof s_pages[i]); return; } }
	free(p);
}
void tpk_display_present_async(const uint16_t* picture)
{
	s_panel = picture;
	s_last.assign(picture, picture + s_picture_w * s_picture_h);
	s_last_w = s_picture_w;
	s_last_h = s_picture_h;
	s_shown++;
	// In small steps, so that the player does things while a page is drawn.
	for (uint64_t us = s_picture_w == 800 ? s_page_us : 3000; us; us -= std::min<uint64_t>(us, 5000)) { time_goes(std::min<uint64_t>(us, 5000)); }
}
bool tpk_display_picture_busy(const uint16_t* picture) { return picture == s_panel && s_picture_w == 800 && s_last_w == 800; }
bool tpk_display_present_wait_ms(uint32_t) { return true; }
// A decoder that knows a JPEG from something else and gives one colour.
static int s_decoded;
void ol_jpeg_open(void) {}
void ol_jpeg_close(void) {}
uint16_t* ol_jpeg_place(int w, int h, size_t* room) { *room = size_t(w) * size_t(h) * 2; return (uint16_t*)malloc(*room); }
bool ol_jpeg(const uint8_t* jpg, size_t size, int w, int h, uint16_t* out, size_t room)
{
	if (size < 100 || jpg[0] != 0xff || jpg[1] != 0xd8 || jpg[size - 2] != 0xff || room < size_t(w) * size_t(h) * 2) { return false; }
	for (int i = 0; i < w * h; i++) { out[i] = 0x1234; }
	s_decoded++;
	time_goes(10000);
	return true;
}
esp_err_t tpk_display_dump(const char* path, bool) { FILE* f = fopen(path, "wb"); if (!f) { return ESP_FAIL; } fclose(f); return ESP_OK; }
}

// ---- What the app asks of the game: seen here on its way --------------------------

static OlControls s_in;       // of the last tick
static int s_fires, s_jumps, s_uses, s_reloads, s_chosen, s_turned, s_items, s_item_uses, s_lamps;  // ticks with it
extern void real_tick(const OlControls& in, float seconds) __asm__("__real__Z12ol_game_tickRK10OlControlsf");
extern void wrap_tick(const OlControls& in, float seconds) __asm__("__wrap__Z12ol_game_tickRK10OlControlsf");
void wrap_tick(const OlControls& in, float seconds)
{
	s_in = in;
	s_fires += in.hand.fire;
	s_jumps += in.move.jump;
	s_uses += in.use;
	s_reloads += in.hand.reload;
	s_turned += in.hand.turn;
	s_items += in.item.turn;
	s_item_uses += in.item.use;
	s_lamps += in.item.lamp;
	if (in.hand.choose) { s_chosen = in.hand.choose; }
	real_tick(in, seconds);
}

// ---- The player ---------------------------------------------------------------------

static int s_checks, s_failed;
static std::string s_test;
static bool s_by_pad, s_art;  // the card has the game's own menus
static const char* s_pictures;
#define CHECK(what) check(bool(what), #what, __LINE__)
static void check(bool ok, const char* what, int line)
{
	s_checks++;
	if (ok) { return; }
	s_failed++;
	printf("FAILED %s, line %d: %s\n", s_test.c_str(), line, what);
	printf("  menu %d; player %.2f %.2f, health %.2f, weapon %d\n", s_last_w == 800, ol_player.x, ol_player.z, ol_me.health, ol_weapon_slot());
}

static void step(int ms)
{
	if (s_app_done) { return; }
	s_wake = s_clock + ms * 1000;
	pass(APP);
}
static void event(const bsp_input_event_t& e)
{
	if (!xQueueSend(&s_bsp, &e, 0)) { printf("the queue is full\n"); }
	s_keys_caller = SCRIPT;
	pass(KEYS);
}
static void nav(bsp_input_navigation_key_t key, bool down, uint32_t modifiers = 0)
{
	bsp_input_event_t e = {};
	e.type = INPUT_EVENT_TYPE_NAVIGATION;
	e.args_navigation.key = key;
	e.args_navigation.state = down;
	e.args_navigation.modifiers = modifiers;
	event(e);
}
static void scan(uint32_t code, bool down)
{
	bsp_input_event_t e = {};
	e.type = INPUT_EVENT_TYPE_SCANCODE;
	e.args_scancode.scancode = bsp_input_scancode_t(code | (down ? 0 : BSP_INPUT_SCANCODE_RELEASE_MODIFIER));
	event(e);
}
static void power(void)
{
	for (int down = 1; down >= 0; down--)
	{
		bsp_input_event_t e = {};
		e.type = INPUT_EVENT_TYPE_ACTION;
		e.args_action.type = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
		e.args_action.state = down;
		event(e);
	}
}

// A key as the BSP sends it: the navigation event, where there is one, and
// the scancode. The three space bars share a scancode.
struct Key { const char* name; bsp_input_navigation_key_t nav; uint32_t scan; };
static const Key s_keys[] = {
	{ "up", BSP_INPUT_NAVIGATION_KEY_UP, BSP_INPUT_SCANCODE_ESCAPED_GREY_UP }, { "down", BSP_INPUT_NAVIGATION_KEY_DOWN, BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN },
	{ "left", BSP_INPUT_NAVIGATION_KEY_LEFT, BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT }, { "right", BSP_INPUT_NAVIGATION_KEY_RIGHT, BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT },
	{ "enter", BSP_INPUT_NAVIGATION_KEY_RETURN, BSP_INPUT_SCANCODE_ENTER }, { "esc", BSP_INPUT_NAVIGATION_KEY_ESC, BSP_INPUT_SCANCODE_ESC },
	{ "space left", BSP_INPUT_NAVIGATION_KEY_SPACE_L, BSP_INPUT_SCANCODE_SPACE }, { "space", BSP_INPUT_NAVIGATION_KEY_SPACE_M, BSP_INPUT_SCANCODE_SPACE },
	{ "space right", BSP_INPUT_NAVIGATION_KEY_SPACE_R, BSP_INPUT_SCANCODE_SPACE }, { "tab", BSP_INPUT_NAVIGATION_KEY_TAB, BSP_INPUT_SCANCODE_TAB },
	{ "louder", BSP_INPUT_NAVIGATION_KEY_VOLUME_UP, 0 }, { "softer", BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN, 0 },
	{ "shift", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_LEFTSHIFT }, { "ctrl", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_LEFTCTRL },
	{ "alt", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_LEFTALT },
	{ "w", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_W }, { "a", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_A },
	{ "s", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_S }, { "d", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_D },
	{ "c", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_C }, { "e", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_E },
	{ "r", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_R }, { "q", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_Q },
	{ "t", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_T }, { "g", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_G },
	{ "f", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_F }, { "i", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_I },
	{ "u", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_U }, { "l", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_L },
	{ "1", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_1 }, { "2", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_2 },
	{ "3", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_3 }, { "4", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_4 },
	{ "9", BSP_INPUT_NAVIGATION_KEY_NONE, BSP_INPUT_SCANCODE_9 },
};
static void key(const char* name, bool down)
{
	for (const Key& k : s_keys)
	{
		if (strcmp(k.name, name)) { continue; }
		if (k.nav != BSP_INPUT_NAVIGATION_KEY_NONE) { nav(k.nav, down); }
		if (k.scan) { scan(k.scan, down); }
		return;
	}
	printf("no key %s\n", name);
	exit(1);
}

// The gamepad with these down: "a b x y start select l1 r1 lt rt l3 r3 home
// up down left right", and sticks "lx=1 ly=-1 rx=... ry=...". Up is above 0.
static void pad(const char* buttons)
{
	gamepad_report_t g = {};
	g.valid = true;
	g.lx = g.ly = g.rx = g.ry = 128;
	char text[200], *next = nullptr;
	snprintf(text, sizeof text, "%s", buttons);
	auto stick = [](float v) { return uint8_t(lroundf(127.5f + 127.5f * v)); };
	for (char* t = strtok_r(text, " ", &next); t; t = strtok_r(nullptr, " ", &next))
	{
		const char* is = strchr(t, '=');
		const float v = is ? strtof(is + 1, nullptr) : 0;
		const std::string n(t, is ? size_t(is - t) : strlen(t));
		if (n == "a") { g.buttons.a = 1; } else if (n == "b") { g.buttons.b = 1; }
		else if (n == "x") { g.buttons.x = 1; } else if (n == "y") { g.buttons.y = 1; }
		else if (n == "start") { g.buttons.start = 1; } else if (n == "select") { g.buttons.select = 1; }
		else if (n == "l1") { g.buttons.l1 = 1; } else if (n == "r1") { g.buttons.r1 = 1; }
		else if (n == "lt") { g.buttons.l2 = 1; g.lt = 255; } else if (n == "rt") { g.buttons.r2 = 1; g.rt = 255; }
		else if (n == "l3") { g.buttons.l3 = 1; } else if (n == "r3") { g.buttons.r3 = 1; }
		else if (n == "home") { g.buttons.home = 1; }
		else if (n == "up") { g.buttons.up = 1; g.dpad_up = true; } else if (n == "down") { g.buttons.down = 1; g.dpad_down = true; }
		else if (n == "left") { g.buttons.left = 1; g.dpad_left = true; } else if (n == "right") { g.buttons.right = 1; g.dpad_right = true; }
		else if (n == "lx") { g.lx = stick(v); } else if (n == "ly") { g.ly = stick(-v); }
		else if (n == "rx") { g.rx = stick(v); } else if (n == "ry") { g.ry = stick(-v); }
		else { printf("no button %s\n", t); exit(1); }
	}
	usb_pad(&g);
}

static void hold(const char* key_name, const char* button, bool down)
{
	if (s_by_pad) { pad(down ? button : ""); } else { key(key_name, down); }
}
static void press(const char* key_name, const char* button, int ms = 80)
{
	hold(key_name, button, true);
	step(ms);
	hold(key_name, button, false);
	step(80);
}
static void down(int n) { for (; n > 0; n--) { press("down", "down"); } for (; n < 0; n++) { press("up", "up"); } }
static void choose(void) { press("enter", "a"); }
static void back(void) { press("esc", "b"); }
static void open_menu(void) { press("esc", "start"); }
static bool in_menu(void) { return s_last_w == 800; }

static void shot(const char* name)
{
	if (!s_pictures || s_last.empty()) { return; }
	FILE* f = fopen((std::string(s_pictures) + "/" + (s_art ? "new-" : "") + (s_by_pad ? "pad-" : "keys-") + name + ".ppm").c_str(), "wb");
	fprintf(f, "P6 %d %d 255\n", int(s_last_w), int(s_last_h));
	for (uint16_t p : s_last) { fputc((p >> 11) << 3, f); fputc((p >> 5 & 63) << 2, f); fputc((p & 31) << 3, f); }
	fclose(f);
}
static std::string setting(const char* name)
{
	FILE* f = fopen(OL_GAME_DIR "/outlaws.cfg", "r");
	char line[100], n[40], v[40];
	std::string found = "(none)";
	while (f && fgets(line, sizeof line, f)) { if (sscanf(line, "%39s %39s", n, v) == 2 && !strcmp(n, name)) { found = v; } }
	if (f) { fclose(f); }
	return found;
}
static void write_file(const char* name, const char* text)
{
	FILE* f = fopen((std::string(OL_GAME_DIR) + "/" + name).c_str(), "w");
	fputs(text, f);
	fclose(f);
}
static bool exists(const char* name) { return access((std::string(OL_GAME_DIR) + "/" + name).c_str(), F_OK) == 0; }
static bool level_is(const char* name) { return !in_menu() && s_log.rfind("level ") != std::string::npos && !s_log.compare(s_log.rfind("\nlevel ") + 7, strlen(name) + 1, std::string(name) + ":"); }

// ---- The app, from its start to its end ----------------------------------------------

static std::thread s_app;
static void start(const char* test, bool card = true)
{
	s_test = std::string(test) + (s_art ? ", new card" : "") + (s_by_pad ? ", by pad" : ", by keys");
	s_log.clear();
	usb_reset();
	if (s_by_pad) { pad(""); }
	s_left = s_app_done = false;
	s_loudest = s_audio_starts = 0;
	s_fires = s_jumps = s_uses = s_reloads = s_chosen = s_turned = s_items = s_item_uses = s_lamps = 0;
	s_last.clear();
	s_last_w = 0;
	s_app_runs = true;
	printf("%s\n", s_test.c_str());
	s_app = std::thread([card] {
		begin_thread(APP);
		ol_app_run(card);
		std::unique_lock<std::mutex> l(s_lock);
		s_app_done = true;
		s_turn = SCRIPT;
		s_changed.notify_all();
	});
	step(500);
}
// The app must be at its end by now.
static void ended(void)
{
	for (int i = 0; i < 50 && !s_app_done; i++) { step(100); }
	CHECK(s_app_done);
	if (!s_app_done) { shot("stuck"); printf("%s\nstuck: no more tests\n", s_log.c_str()); fflush(stdout); _exit(1); }
	s_app.join();
	ol_sound_out_stop();
	ol_pages_close();
	ol_game_free();
	s_app_runs = false;
}

enum { START_GO, START_NEW, START_LOAD, START_LEVEL, START_SOUND, START_MUSIC, START_PICTURE, START_SPEED, START_HARD, START_KEYS, START_LEAVE };
enum { MENU_GO, MENU_SAVE, MENU_LOAD, MENU_SOUND, MENU_MUSIC, MENU_PICTURE, MENU_SPEED, MENU_AGAIN, MENU_START, MENU_KEYS, MENU_LEAVE };

// ---- Scenarios -------------------------------------------------------------------------

static void clean(void)  // no savegames, the usual settings
{
	for (int i = 0; i < 10; i++) { remove((std::string(OL_GAME_DIR "/save") + char('0' + i) + ".ols").c_str()); }
	write_file("outlaws.cfg", "volume 60\nmusic 50\npicture 0\nspeed 1\ndifficulty 1\nlevel 0\neffects 100\ntaunts 100\nmovie 80\nfilms 1\nsubtitles 1\n");
}

// From the start menu without a savegame, where "New game" is chosen.
static void to_levels(void)
{
	down(s_art ? 1 : START_LEVEL - START_NEW);  // LOAD is passed over
	choose();
}
static void begin_level(const char* test, int row)
{
	clean();
	start(test);
	to_levels();
	down(row);
	if (s_art) { choose(); }  // then the difficulty
	hold("enter", "a", true);
	step(1500);  // the button is still down when the level begins
	CHECK(s_jumps == 0 && s_uses == 0 && s_fires == 0);
	hold("enter", "a", false);
	step(200);
	CHECK(s_jumps == 0 && s_uses == 0 && s_fires == 0);
}
static void leave_from_game(void)
{
	open_menu();
	CHECK(in_menu());
	down(-1);  // the last row, the other way round
	choose();
	ended();
}

static void list_and_menu(void)
{
	clean();
	start("the start menu and the menu");
	CHECK(in_menu());
	shot("start");
	step(1000);
	CHECK(s_log.find("music trk03a") != std::string::npos);
	CHECK(s_loudest > 300);
	down(START_SOUND - START_NEW);
	press("right", "right");
	CHECK(ol_volume() == 65);
	press("left", "left");
	press("left", "left");
	CHECK(ol_volume() == 55);
	shot("start-sound");
	down(1);
	press("right", "right");
	CHECK(setting("music") == "60");
	press("left", "left");
	press("left", "left");
	CHECK(setting("music") == "40");
	down(1);
	press("right", "right");
	CHECK(setting("picture") == "1");
	press("left", "left");
	press("left", "left");
	CHECK(setting("picture") == "2");
	press("right", "right");
	CHECK(setting("picture") == "0");
	down(1);
	choose();
	CHECK(setting("speed") == "0");
	down(1);
	press("right", "right");
	CHECK(setting("difficulty") == "2");
	press("right", "right");
	CHECK(setting("difficulty") == "0");
	shot("start-options");
	down(1);
	choose();
	shot("keys");
	back();
	CHECK(in_menu() && !s_app_done);
	back();  // to the last row, not out of the app
	CHECK(in_menu() && !s_app_done);
	down(START_GO - START_LEAVE);
	choose();  // there is none: to "New game"
	CHECK(in_menu() && !s_app_done);
	down(START_LEVEL - START_NEW);
	choose();
	shot("levels");
	back();
	CHECK(in_menu() && !s_app_done);
	choose();
	down(1);
	hold("enter", "a", true);
	step(1500);
	hold("enter", "a", false);
	step(300);
	CHECK(level_is("TOWN"));
	CHECK(ol_level.difficulty == OL_GOOD);
	CHECK(setting("level") == "1");
	CHECK(s_speaker == 55 && s_audio_starts == 1);
	shot("town");

	// Every row of the menu
	open_menu();
	CHECK(in_menu());
	shot("menu");
	const int shown = s_shown;
	step(300);
	CHECK(s_shown == shown);  // the game stands still
	choose();
	CHECK(!in_menu());
	open_menu();
	back();
	CHECK(!in_menu());
	open_menu();
	press("esc", "start");  // the key that opened it closes it; Start alone does nothing
	if (in_menu()) { back(); }
	CHECK(!in_menu());
	open_menu();
	down(MENU_SOUND);
	press("right", "right");
	CHECK(s_speaker == 60);
	down(1);
	press("left", "left");
	CHECK(setting("music") == "30");
	down(1);
	press("right", "right");
	down(1);
	press("left", "left");
	CHECK(setting("speed") == "1");
	down(MENU_GO - MENU_SPEED);
	step(100);
	choose();
	CHECK(!in_menu() && s_last_w == 320);
	CHECK(setting("picture") == "1" && setting("volume") == "60");
	open_menu();
	down(MENU_KEYS);
	choose();
	CHECK(in_menu());
	back();
	CHECK(in_menu());
	down(MENU_AGAIN - MENU_KEYS);
	ol_player.x += 1;
	s_log.clear();
	choose();
	step(800);
	CHECK(level_is("TOWN"));
	open_menu();
	down(MENU_START);
	choose();
	step(400);
	CHECK(in_menu());
	shot("start-again");
	CHECK(exists("save0.ols"));
	down(START_LEVEL - START_GO);  // there is a game now
	choose();
	down(2);  // from the town, which is chosen
	choose();
	step(1000);
	CHECK(level_is("CANYON"));
	CHECK(setting("level") == "3");
	leave_from_game();
	CHECK(!s_left);
}

static void quick_menu(void)
{
	begin_level("the menu twice in a moment", 0);
	for (int i = 0; i < 6; i++)
	{
		hold("esc", "start", true); step(20); hold("esc", "start", false); step(20);
		CHECK(in_menu());
		CHECK(s_last[800 * 20 + 40] != 0 || s_last[0] != 0 || (s_art && s_last[800 * 300 + 500] != 0));
		shot("menu-quick");
		int dark = 0;
		for (uint16_t p : s_last) { dark += p == 0; }
		CHECK(dark < 800 * 480 / 2);
		step(40);
		hold("esc", "b", true); step(20); hold("esc", "b", false); step(20);
		if (in_menu()) { step(300); }
		CHECK(!in_menu());
	}
	leave_from_game();
}

static void every_key(void)
{
	begin_level("keys", 0);
	const float yaw = ol_player.yaw;
	ol_me.immortal = true;
	auto in = [&](const char* k, const char* p, auto what) { hold(k, p, true); step(300); check(what(), k, __LINE__); hold(k, p, false); step(200); };
	in("up", "ly=1", [] { return s_in.move.forward == 1; });
	in("w", "ly=1", [] { return s_in.move.forward > 0.95f; });
	in("down", "ly=-1", [] { return s_in.move.forward == -1; });
	in("s", "ly=-1", [] { return s_in.move.forward < -0.95f; });
	in("a", "lx=-1", [] { return s_in.move.side < -0.95f; });
	in("d", "lx=1", [] { return s_in.move.side > 0.95f; });
	in("right", "rx=1", [&] { return remainderf(ol_player.yaw - yaw, 360) > 15; });
	in("left", "rx=-1", [&] { return remainderf(ol_player.yaw - yaw, 360) < 12; });
	in("shift", "l1", [] { return s_in.move.run; });
	if (s_by_pad)
	{
		in("", "l3", [] { return s_in.move.run; });
		in("", "rx=1", [] { return s_in.turn > 0; });
		in("", "rx=-1", [] { return s_in.turn < 0; });
	}
	CHECK(s_jumps == 0 && s_fires == 0 && s_uses == 0);
	in("space", "a", [] { return s_in.move.jump; });
	CHECK(s_fires == 0);
	in("c", "b", [] { return s_in.move.crouch && ol_player.crouched; });
	in("e", "x", [] { return s_uses == 1; });
	if (!s_by_pad) { in("enter", "", [] { return s_uses == 2; }); }
	in("t", "ry=1", [] { return ol_player.pitch > 3; });
	in("f", "r3", [] { return ol_player.pitch == 0; });
	in("g", "ry=-1", [] { return ol_player.pitch < -3; });
	in("f", "r3", [] { return ol_player.pitch == 0; });
	s_jumps = 0;
	const int loaded = ol_weapon_loaded();
	in("space left", "rt", [] { return s_in.hand.fire && !s_in.hand.other; });
	CHECK(ol_weapon_loaded() < loaded);
	CHECK(s_loudest > 500);
	step(600);
	in("space right", "lt", [] { return s_in.hand.other && !s_in.hand.fire; });
	CHECK(s_jumps == 0);  // the space bars share a scancode
	if (!s_by_pad) { in("ctrl", "", [] { return s_in.hand.fire; }); in("alt", "", [] { return s_in.hand.other; }); }
	step(600);
	in("r", "y", [] { return s_reloads == 1; });
	step(4000);
	CHECK(ol_weapon_loaded() == 6);
	const int slot = ol_weapon_slot();
	press("q", "r1");
	step(1500);
	CHECK(s_turned == 1 && ol_weapon_slot() != slot);
	if (s_by_pad) { press("", "select"); CHECK(s_turned == 0); step(1500); CHECK(ol_weapon_slot() == slot); }
	else
	{
		press("tab", ""); CHECK(s_turned == 2);
		press("2", ""); CHECK(s_chosen == 2);
		press("9", ""); CHECK(s_chosen == 9);
		press("louder", ""); CHECK(ol_volume() == 65 && s_speaker == 65);
		press("softer", ""); press("softer", ""); CHECK(ol_volume() == 55);
		// In the menu, with the number on the page
		open_menu();
		const std::vector<uint16_t> page = s_last;
		press("softer", "");
		CHECK(ol_volume() == 50);
		if (!s_art) { CHECK(s_last != page); }
		shot("menu-softer");
		back();
		CHECK(setting("volume") == "50");
	}
	// The items and the lantern
	CHECK(s_items == 0 && s_item_uses == 0 && s_lamps == 0);
	ol_give("IDOCBAG", 9);
	ol_me.health = 4.5f;
	press("i", "right");
	const int turns = s_items;
	CHECK(turns == 1);
	if (s_by_pad) { press("", "left"); CHECK(s_items == 0); }
	while (strcmp(ol_items_chosen(), "IDOCBAG") && s_items < 9) { press("i", "right"); }
	const int bags = ol_have("IDOCBAG");
	press("u", "up");
	CHECK(s_item_uses == 1 && ol_me.health == 10 && ol_have("IDOCBAG") == bags - 6);
	shot("item");
	press("l", "down");
	CHECK(s_lamps == 1 && ol_me.lamp);
	press("l", "down");
	CHECK(s_lamps == 2 && !ol_me.lamp);
	// The scope
	ol_give("IRIFLE", 1);
	ol_give("ISCOPE", 1);
	for (int i = 0; i < 9 && ol_weapon_slot() != 3; i++) { press("q", "r1"); step(1000); }
	press("space right", "lt");
	step(200);
	CHECK(ol_weapon_zoom() > 1);
	shot("scope");
	press("space right", "lt");
	CHECK(ol_weapon_zoom() == 1);
	// A key that goes down in the game and up in the menu does not stay down
	hold("up", "ly=1", true);
	step(100);
	if (s_by_pad) { pad("ly=1 start"); } else { key("esc", true); key("esc", false); }
	step(100);
	hold("up", "ly=1", false);
	step(100);
	back();
	step(200);
	CHECK(!in_menu() && s_in.move.forward == 0);
	// The menu closed by a button that means something in the game
	s_jumps = s_uses = s_fires = 0;
	open_menu();
	hold("enter", "a", true);
	step(300);
	CHECK(!in_menu() && s_jumps == 0 && s_uses == 0 && !s_in.move.jump);
	hold("enter", "a", false);
	step(100);
	hold("space", "a", true);
	step(100);
	CHECK(s_jumps > 0);
	hold("space", "a", false);
	open_menu();
	hold("space left", "b", true);  // chooses "Go on", goes back
	step(300);
	CHECK(!in_menu() && s_fires == 0 && !s_in.move.crouch);
	hold("space left", "b", false);
	step(100);
	if (s_by_pad)
	{
		// The pad is taken out: nothing stays down
		pad("ly=1");
		step(100);
		usb_pad_gone();
		step(100);
		CHECK(s_in.move.forward == 0);
		pad("");
	}
	leave_from_game();
}

static void death_and_next(void)
{
	begin_level("death and the next level", 0);
	step(500);
	const float x = ol_player.x;
	hold("up", "ly=1", true); step(700); hold("up", "ly=1", false);
	CHECK(fabsf(ol_player.x - x) + 1 > 0);
	hold("space left", "rt", true);  // held at the moment of death
	ol_me.health = 0.01f;
	ol_hurt(50, 1, true);
	step(300);
	CHECK(ol_me.dead);
	step(2500);
	CHECK(ol_me.dead);  // not at once: the trigger was down
	shot("dead");
	hold("space left", "rt", false);
	step(200);
	s_log.clear();
	hold("space left", "rt", true);
	step(1200);
	CHECK(level_is("HIDEOUT") && !ol_me.dead && ol_me.health > 4);
	hold("space left", "rt", false);
	step(200);
	// The last outlaw is down
	ol_give("ISHELLS", 7);
	const int shells = ol_have("ISHELLS");
	ol_inf_host.level_event("END_LEVEL");
	step(3500);
	shot("done");
	s_log.clear();
	press("space left", "rt");
	step(1500);
	CHECK(level_is("TOWN"));
	CHECK(ol_have("ISHELLS") == shells);
	CHECK(setting("level") == "1");
	leave_from_game();

	// After the last level of the campaign the list
	begin_level("the last level", 8);
	CHECK(level_is("RANCH"));
	ol_inf_host.level_event("END_LEVEL");
	step(3500);
	press("space left", "rt");
	step(500);
	CHECK(in_menu());
	press("esc", "home");
	if (!s_app_done) { choose(); }
	ended();
}

static void savegames(void)
{
	begin_level("savegames", 0);
	CHECK(exists("save0.ols"));  // at the start of the level
	ol_me.health = 6.25f;
	hold("up", "ly=1", true); step(600); hold("up", "ly=1", false); step(1500);
	const float x = ol_player.x, z = ol_player.z;
	const uint32_t objects = uint32_t(ol_level.objects.size());
	open_menu();
	shot("menu-save");
	down(MENU_SAVE);
	choose();
	shot("saves-empty");
	back();
	CHECK(in_menu());
	choose();
	down(1);
	choose();
	CHECK(in_menu() && exists("save2.ols"));
	shot("saved");
	choose();  // "Go on"
	CHECK(!in_menu());
	hold("down", "ly=-1", true); step(600); hold("down", "ly=-1", false);
	ol_me.health = 1;
	CHECK(hypotf(ol_player.x - x, ol_player.z - z) > 3);
	open_menu();
	down(MENU_LOAD);
	choose();
	shot("saves");
	down(2);  // from place 2, the newest one
	choose();
	CHECK(in_menu());
	shot("load-none");
	down(-2);
	hold("enter", "a", true);
	step(1000);
	hold("enter", "a", false);
	step(100);
	CHECK(!in_menu() && hypotf(ol_player.x - x, ol_player.z - z) < 0.1f && ol_me.health == 6.25f);
	CHECK(ol_level.objects.size() == objects);
	CHECK(s_fires == 0 && s_uses == 0 && s_jumps == 0);
	// Over an older one: only after a yes
	open_menu();
	down(MENU_SAVE);
	choose();
	down(1);  // from place 1, which is free
	choose();
	step(600);
	shot("save-over");
	choose();  // "No"
	CHECK(in_menu());
	choose();
	step(600);
	down(1);
	choose();
	CHECK(in_menu());
	choose();
	CHECK(!in_menu());
	// Leaving writes the game's own; "Go on" goes on there
	hold("up", "ly=1", true); step(500); hold("up", "ly=1", false); step(1500);
	const float x2 = ol_player.x, z2 = ol_player.z;
	leave_from_game();
	start("go on after leaving");
	shot("start-go-on");
	choose();
	step(1500);
	CHECK(level_is("HIDEOUT") && hypotf(ol_player.x - x2, ol_player.z - z2) < 0.1f && ol_me.health == 6.25f);
	hold("up", "ly=1", true); step(500); hold("up", "ly=1", false); step(1500);
	const float x3 = ol_player.x, z3 = ol_player.z;
	power();
	ended();
	start("go on after the power button");
	choose();
	step(1500);
	CHECK(hypotf(ol_player.x - x3, ol_player.z - z3) < 0.1f);
	// The dead do not save
	ol_me.health = 0.01f;
	ol_hurt(50, 1, true);
	step(300);
	open_menu();
	down(MENU_SAVE);
	choose();
	CHECK(in_menu());
	shot("menu-dead");
	down(MENU_START - MENU_SAVE);
	choose();
	step(400);
	// A damaged file
	write_file("save0.ols", "this is not a savegame");
	FILE* f = fopen(OL_GAME_DIR "/save3.ols", "r+b");
	if (f) { fseek(f, 5000, SEEK_SET); fputs("damage", f); fclose(f); }
	down(START_LOAD - START_GO);
	choose();
	CHECK(in_menu());
	shot("load-from-start");
	press("esc", "home");
	if (!s_app_done) { power(); }
	ended();
	for (const char* damaged : { "save1.ols", "save2.ols" })
	{
		FILE* d = fopen((std::string(OL_GAME_DIR "/") + damaged).c_str(), "r+b");
		if (d) { fseek(d, 5000, SEEK_SET); fputs("damage", d); fclose(d); }
	}
	start("a damaged savegame");
	choose();
	step(1000);
	CHECK(in_menu());
	shot("damaged");
	back();
	step(300);
	CHECK(in_menu() && !s_app_done);
	power();
	ended();
	clean();
}

// A game of a later version, and one of another edition of the level: they are
// refused, shown as such, and stay on the card.
static void other_versions(void)
{
	begin_level("a game of another version", 0);
	power();
	ended();
	CHECK(exists("save0.ols"));
	auto patch = [](size_t at, uint32_t value)
	{
		FILE* f = fopen(OL_GAME_DIR "/save0.ols", "r+b");
		uint32_t before = 0;
		if (!f) { return before; }
		fseek(f, long(at), SEEK_SET);
		if (fread(&before, 4, 1, f) != 1) { before = 0; }
		fseek(f, long(at), SEEK_SET);
		fwrite(&value, 4, 1, f);
		fclose(f);
		return before;
	};
	const uint32_t version = patch(4, 99);
	CHECK(version == 2);  // the format of 0.1.0: raise it only with the rules in ol_save.h
	OlSaveInfo info;
	CHECK(ol_save_info(OL_GAME_DIR "/save0.ols", &info) == OL_SAVE_OTHER);
	CHECK(ol_save_info(OL_GAME_DIR "/save1.ols", &info) == OL_SAVE_NONE);
	start("the list with a game of another version");
	down(START_LOAD - START_NEW);  // "Go on" has nothing to go on with
	choose();
	CHECK(in_menu());
	choose();
	step(300);
	CHECK(in_menu());
	shot("other-version");
	power();
	ended();
	start("the automatic save puts it aside");
	choose();  // "New game"
	step(1500);
	CHECK(!in_menu());
	power();
	ended();
	CHECK(exists("save0-other.ols"));
	remove(OL_GAME_DIR "/save0-other.ols");
	CHECK(ol_save_info(OL_GAME_DIR "/save0.ols", &info) == OL_SAVE_GOOD);
	patch(16, patch(16, 0) + 1);  // the edition: the sum is wrong as well then
	CHECK(!ol_save_load(OL_GAME_DIR "/save0.ols"));
	clean();
}

static void start_check(void)
{
	clean();
	remove(OL_GAME_DIR "/startcheck-done.txt");
	write_file("startcheck.txt", "3\n");
	start("the start check");
	for (int i = 0; i < 100 && !s_app_done; i++) { step(100); }
	ended();
	CHECK(!exists("startcheck.txt") && exists("startcheck-done.txt") && !exists("save0.ols"));
	remove(OL_GAME_DIR "/startcheck-done.txt");
}

static void power_button(void)
{
	start("the power button in the list of levels");
	to_levels();
	power();
	ended();
	begin_level("the power button in the game", 0);
	power();
	ended();
	CHECK(s_left);
	begin_level("the power button in the menu", 0);
	open_menu();
	power();
	step(200);
	CHECK(!in_menu() && !s_left);
	power();
	ended();
	start("the power button in the start menu");
	power();
	ended();
}

static void without_files(void)
{
	start("no card", false);
	CHECK(in_menu());
	shot("no-card");
	step(700);
	choose();
	ended();
	rename("outlaws", "away");
	mkdir("outlaws", 0777);
	start("no files");
	shot("no-files");
	step(700);
	back();
	ended();
	rmdir("outlaws");
	rename("away", "outlaws");
	write_file("outlaws.cfg", "volume 900\npicture -3\nspeed\ndifficulty 77\nlevel 400\nnonsense nonsense\n\nlevel 2\n%s%n%d 5\n");
	if (s_art) { remove(OL_GAME_DIR "/save0.ols"); }
	start("a damaged settings file");
	CHECK(in_menu());
	CHECK(ol_volume() == 100);
	if (s_art) { to_levels(); choose(); } else { down(START_LEVEL - START_GO); choose(); }
	choose();
	step(1000);
	CHECK(level_is("TRAIN"));
	leave_from_game();
}

static void measuring(void)
{
	remove(OL_GAME_DIR "/autorun-done.txt");
	write_file("autorun.txt", "size 400 240 1\nlevel HIDEOUT\nview a 1 322.4 2.2 271.9 177\nshot x.raw\nstand 322.4 271.9 177\npath w\ngo 2 1 0 45 1\nend\nplay HIDEOUT bad\npath h\nhunt 3\nend\n");
	start("a measuring run");
	for (int i = 0; i < 300 && !s_app_done; i++) { step(100); }
	ended();
	CHECK(s_audio_starts == 0);
	CHECK(s_log.find("The script came to its end") != std::string::npos);
	CHECK(s_log.find("what is") == std::string::npos);
	CHECK(!exists("autorun.txt") && exists("autorun-done.txt") && exists("x.raw"));
	start("the start after it");
	CHECK(in_menu());
	down(-1);
	step(100);
	power();
	ended();
}

// ---- With the game's own menus ----------------------------------------------------------

enum { OWN_GO, OWN_STORY, OWN_LOAD, OWN_LEVEL, OWN_OPTIONS, OWN_OUT };
enum { PAUSE_GO, PAUSE_SAVE, PAUSE_LOAD, PAUSE_OPTIONS, PAUSE_AGAIN, PAUSE_END, PAUSE_OUT };

static void own_menus(void)
{
	clean();
	s_decoded = 0;
	start("the game's own menus");
	CHECK(in_menu());
	shot("own-start");
	step(1000);
	CHECK(s_log.find("music trk03a") != std::string::npos);
	back();  // to EXIT, not out of the app
	CHECK(in_menu() && !s_app_done);
	down(-1);
	choose();
	shot("own-options");
	choose();
	press("right", "right");
	CHECK(ol_volume() == 65 && s_speaker == 65);
	press("left", "left");
	press("left", "left");
	CHECK(ol_volume() == 55);
	const char* const names[] = { "movie", "effects", "taunts", "music" };
	const char* const less[] = { "70", "90", "90", "40" };
	for (int i = 0; i < 4; i++) { down(1); press("left", "left"); }
	if (!s_by_pad) { press("softer", ""); CHECK(ol_volume() == 50); press("louder", ""); }
	shot("own-volumes");
	down(1);
	choose();
	for (int i = 0; i < 4; i++) { check(setting(names[i]) == less[i], names[i], __LINE__); }
	CHECK(setting("volume") == "55");
	down(1);
	choose();
	shot("own-keys");
	back();
	down(1);
	choose();
	shot("own-others");
	choose();
	CHECK(setting("films") == "0");
	choose();
	CHECK(setting("films") == "1");
	down(1);
	press("left", "left");
	CHECK(setting("subtitles") == "0");
	press("right", "right");
	down(1);
	press("right", "right");
	CHECK(setting("picture") == "1");
	press("left", "left");
	press("left", "left");
	CHECK(setting("picture") == "2");
	press("right", "right");
	down(1);
	choose();
	CHECK(setting("speed") == "0");
	choose();
	down(1);
	choose();
	down(1);
	choose();  // DONE of the options
	down(OWN_LEVEL - OWN_OPTIONS);
	choose();
	shot("own-levels");
	press("right", "right");  // to the extra ones and back
	press("left", "left");
	down(1);
	choose();
	shot("own-difficulty");
	back();
	choose();
	down(-1);
	hold("enter", "a", true);
	step(1500);
	hold("enter", "a", false);
	step(300);
	CHECK(level_is("TOWN") && ol_level.difficulty == OL_GOOD);
	CHECK(setting("level") == "1" && setting("difficulty") == "0");
	CHECK(s_decoded == 0);

	open_menu();
	CHECK(in_menu());
	shot("own-pause");
	const int shown = s_shown;
	step(300);
	CHECK(s_shown == shown);
	choose();
	CHECK(!in_menu());
	open_menu();
	back();
	CHECK(!in_menu());
	open_menu();
	down(PAUSE_OPTIONS);
	choose();
	down(2);
	choose();
	down(2);
	press("right", "right");
	press("esc", "home");  // by keys a step back, by pad out of all
	if (!s_by_pad) { back(); back(); }
	CHECK(!in_menu() && s_last_w == 320);
	open_menu();
	down(PAUSE_AGAIN);
	s_log.clear();
	choose();
	step(800);
	CHECK(level_is("TOWN"));
	open_menu();
	down(PAUSE_END);
	choose();
	step(400);
	CHECK(in_menu() && exists("save0.ols"));
	shot("own-start-again");
	down(-1);
	choose();  // EXIT
	ended();
	CHECK(!s_left);
	clean();
}

static void own_saves(void)
{
	begin_level("savegames", 0);
	CHECK(exists("save0.ols"));
	OlSavePicture* picture = new OlSavePicture;
	CHECK(ol_save_picture(OL_GAME_DIR "/save0.ols", picture));
	ol_me.health = 6.25f;
	hold("up", "ly=1", true); step(600); hold("up", "ly=1", false); step(1500);
	const float x = ol_player.x, z = ol_player.z;
	open_menu();
	down(PAUSE_SAVE);
	choose();
	shot("own-save-empty");
	back();
	CHECK(in_menu());
	choose();
	down(1);
	choose();
	step(1200);
	CHECK(in_menu() && exists("save2.ols"));
	CHECK(ol_save_picture(OL_GAME_DIR "/save2.ols", picture));
	int colours = 0;
	bool seen[256] = {};
	for (uint8_t p : picture->px) { colours += !seen[p]; seen[p] = true; }
	CHECK(colours > 20);
	choose();  // RESUME
	CHECK(!in_menu());
	hold("down", "ly=-1", true); step(600); hold("down", "ly=-1", false);
	ol_me.health = 1;
	open_menu();
	down(PAUSE_LOAD);
	choose();
	shot("own-load");
	down(-1);
	step(100);
	shot("own-load-other");
	down(1);
	hold("enter", "a", true);
	step(1000);
	hold("enter", "a", false);
	step(100);
	CHECK(!in_menu() && hypotf(ol_player.x - x, ol_player.z - z) < 0.1f && ol_me.health == 6.25f);
	CHECK(s_fires == 0 && s_uses == 0 && s_jumps == 0);
	// Over an older one: only after a yes
	const auto changed = [] { struct stat st; stat(OL_GAME_DIR "/save2.ols", &st); return st.st_mtim.tv_nsec + st.st_mtim.tv_sec * 1000000000ll; };
	const long long before = changed();
	open_menu();
	down(PAUSE_SAVE);
	choose();
	down(1);
	choose();
	shot("own-sure");
	choose();  // NO
	CHECK(in_menu() && changed() == before);
	choose();
	down(1);
	choose();
	step(1200);
	CHECK(changed() != before);
	choose();
	CHECK(!in_menu());
	hold("up", "ly=1", true); step(500); hold("up", "ly=1", false); step(1500);
	const float x2 = ol_player.x, z2 = ol_player.z;
	power();
	ended();
	start("continue after the power button");
	choose();
	step(1500);
	CHECK(level_is("HIDEOUT") && hypotf(ol_player.x - x2, ol_player.z - z2) < 0.1f);
	// The dead do not save: the row is passed over
	ol_me.health = 0.01f;
	ol_hurt(50, 1, true);
	step(300);
	open_menu();
	shot("own-dead");
	down(PAUSE_END - 1);
	choose();
	step(400);
	CHECK(in_menu());
	power();
	ended();
	// A damaged picture does no harm, a damaged game says so
	FILE* f = fopen(OL_GAME_DIR "/save2.ols", "r+b");
	fseek(f, -5000, SEEK_END); fputs("damage", f); fclose(f);
	CHECK(!ol_save_picture(OL_GAME_DIR "/save2.ols", picture));
	CHECK(ol_save_load(OL_GAME_DIR "/save2.ols"));
	ol_game_free();
	f = fopen(OL_GAME_DIR "/save0.ols", "r+b");
	fseek(f, 5000, SEEK_SET); fputs("damage", f); fclose(f);
	remove(OL_GAME_DIR "/save2.ols");
	start("a damaged savegame");
	choose();
	step(1000);
	CHECK(in_menu());
	shot("own-damaged");
	choose();
	step(300);
	CHECK(in_menu() && !s_app_done);
	power();
	ended();
	delete picture;
	clean();
	// Those that 0.1.0 wrote, when they are there: with their words for a picture
	if (!s_by_pad && !access("0.1.0/HIDEOUT.ols", F_OK))
	{
		for (int i = 0; i < ol_level_count; i++)
		{
			check(ol_save_load((std::string("0.1.0/") + ol_levels[i].file + ".ols").c_str()), ol_levels[i].file, __LINE__);
			ol_game_free();
		}
	}
}

static bool copy(const char* from, const char* to, long most)
{
	FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
	if (!in || !out) { printf("no %s\n", in ? to : from); exit(2); }
	for (int c; most-- && (c = fgetc(in)) != EOF;) { fputc(c, out); }
	fclose(in);
	return !fclose(out);
}

static void films(void)
{
	clean();
	mkdir(OL_GAME_DIR "/films", 0777);
	for (const char* n : { "op_cr", "in_shb", "she_tob", "toe_trb", "rae" }) { remove((std::string(OL_GAME_DIR "/films/") + n + ".avi").c_str()); }
	// The first film is cut off, the second whole, the third is not there.
	copy("outlaws/some.avi", OL_GAME_DIR "/films/op_cr.avi", 1500000);
	copy("outlaws/some.avi", OL_GAME_DIR "/films/in_shb.avi", -1);
	FILE* f = fopen(OL_GAME_DIR "/films/in_shb.srt", "w");
	fputs("1\n00:00:01,000 --> 00:00:03,000\nWho goes there? This is a long line of words, longer than the picture is wide, so that it must be broken in two.\nSpeak up.\n\n", f);
	fclose(f);
	s_decoded = 0;
	start("the story with films");
	choose();
	choose();
	step(2500);
	CHECK(in_menu() && s_decoded > 5 && s_log.find("not whole") != std::string::npos);
	CHECK(exists("save0.ols"));
	CHECK(s_loudest > 300);
	shot("film");
	const std::vector<uint16_t> with_words = s_last;
	step(3300);
	CHECK(in_menu() && s_last != with_words);  // the words went, and the line how to go on
	shot("film-later");
	step(2700);
	CHECK(!in_menu() && level_is("HIDEOUT"));
	CHECK(s_decoded >= 80 && s_decoded <= 83);
	CHECK(s_log.find("film: ") != std::string::npos);
	ol_inf_host.level_event("END_LEVEL");
	step(3500);
	s_decoded = 0;
	press("space left", "rt");
	step(1200);
	CHECK(level_is("TOWN") && s_decoded == 0);  // no film: at once
	// Skipped, and what skipped it does nothing in the game
	copy("outlaws/some.avi", OL_GAME_DIR "/films/toe_trb.avi", -1);
	ol_inf_host.level_event("END_LEVEL");
	step(3500);
	press("space left", "rt");
	step(2000);
	CHECK(in_menu() && s_decoded > 5);
	press("up", "up");
	CHECK(in_menu());
	s_fires = s_jumps = s_uses = 0;
	hold("enter", "a", true);
	step(600);
	CHECK(level_is("TRAIN") && s_jumps == 0 && s_uses == 0 && s_fires == 0);
	hold("enter", "a", false);
	// Off in the options
	open_menu();
	down(PAUSE_OPTIONS);
	choose();
	down(2);
	choose();
	choose();
	CHECK(setting("films") == "0");
	back();
	back();
	back();
	CHECK(!in_menu());
	copy("outlaws/some.avi", OL_GAME_DIR "/films/rae.avi", -1);
	leave_from_game();
	// Damage in the middle: the film ends there, the game goes on. The power button leaves.
	clean();
	f = fopen(OL_GAME_DIR "/films/in_shb.avi", "r+b");
	fseek(f, 1000000, SEEK_SET);
	for (int i = 0; i < 200000; i++) { fputc(i * 7 & 255, f); }
	fclose(f);
	start("a damaged film");
	choose();
	choose();
	step(9000);
	CHECK(level_is("HIDEOUT"));
	leave_from_game();
	copy("outlaws/some.avi", OL_GAME_DIR "/films/in_shb.avi", -1);
	clean();
	start("the power button in a film");
	choose();
	choose();
	step(2000);
	CHECK(in_menu());
	power();
	ended();
	CHECK(s_left);
	clean();
	begin_level("the end of the story", 8);
	ol_inf_host.level_event("END_LEVEL");
	step(3500);
	s_decoded = 0;
	press("space left", "rt");
	step(2000);
	CHECK(in_menu() && s_decoded > 5);
	step(7000);
	CHECK(in_menu() && s_decoded >= 80);
	shot("own-after-the-end");
	power();
	ended();
	for (const char* n : { "op_cr", "in_shb", "she_tob", "toe_trb", "rae" }) { remove((std::string(OL_GAME_DIR "/films/") + n + ".avi").c_str()); }
	remove(OL_GAME_DIR "/films/in_shb.srt");
	rmdir(OL_GAME_DIR "/films");
	clean();
}

static int s_mouse_down;
static void mouse(int x, int y)  // moves by so much
{
	usb_mouse(x, y, s_mouse_down);
	step(60);
}
static void mouse_to(int x, int y)
{
	mouse(-2000, -2000);
	mouse(x, y);
}
static void button(int bits, int ms = 60)
{
	usb_mouse(0, 0, bits);
	step(ms);
	usb_mouse(0, 0, 0);
	step(ms);
}
static void by_mouse(void)
{
	s_by_pad = false;
	clean();
	start("by the mouse alone");
	usb_mouse(0, 0, 0);
	step(100);
	mouse_to(276, 390);  // OPTIONS
	shot("mouse-start");
	button(1);
	mouse_to(513, 212);  // VOLUME
	button(1);
	mouse_to(80 + 246 + 173, 294);
	button(1);
	CHECK(ol_volume() == 60 && setting("effects") == "100");
	shot("mouse-volumes");
	usb_mouse(0, 0, s_mouse_down = 1);  // drag
	mouse(173, 0);
	usb_mouse(0, 0, s_mouse_down = 0);
	step(50);
	mouse_to(620, 436);
	button(1);
	CHECK(setting("effects") == "100" && setting("movie") == "80" && setting("music") == "50");
	button(2);  // back
	mouse_to(276, 335);  // CHOOSE A LEVEL
	button(1);
	mouse_to(500, 224);  // the first extra one
	button(1);
	shot("mouse-difficulty");
	mouse_to(506, 310);  // UGLY
	shot("mouse-ugly");
	button(1);
	step(1500);
	CHECK(level_is("TOWNEX"));
	CHECK(ol_level.difficulty == OL_UGLY);
	CHECK(s_fires == 0);
	open_menu();  // a key or the pad: no button of the mouse opens it in the game
	CHECK(in_menu());
	mouse_to(510, 216);  // SAVE GAME
	button(1);
	mouse_to(580, 94);  // place 1
	shot("mouse-save");
	button(1);
	step(1200);  // "Saved" stands for 900 ms
	CHECK(exists("save1.ols"));
	if (!in_menu()) { open_menu(); }
	mouse_to(510, 262);  // LOAD GAME
	button(1);
	mouse_to(580, 94);
	shot("mouse-load");
	button(1);
	step(1500);
	CHECK(!in_menu() && level_is("TOWNEX"));
	CHECK(s_fires == 0);
	power();
	ended();
	clean();
}

// A menu that needs long for each page, on a slow card for example: every
// short press counts, by a pad and by a mouse.
static void short_presses(void)
{
	const bool pad_was = s_by_pad;
	s_by_pad = true;
	begin_level("short presses while a page is drawn", 0);
	open_menu();
	step(500);
	s_page_us = 230000;
	auto tap = [](const char* b) { pad(b); step(35); pad(""); step(45); };
	const int rows = s_art ? int(PAUSE_OPTIONS) : int(MENU_SOUND);
	for (int i = 0; i < rows; i++) { tap("down"); }
	step(3000);
	if (s_art) { tap("a"); step(1500); tap("a"); step(1500); }  // OPTIONS, VOLUME
	for (int i = 0; i < 3; i++) { tap("right"); }
	step(3000);
	CHECK(ol_volume() == 75);
	s_page_us = 3000;
	for (int i = 0; i < 4 && in_menu(); i++) { pad("b"); step(80); pad(""); step(300); }
	CHECK(!in_menu());
	leave_from_game();
	s_by_pad = false;
	if (s_art)
	{
		clean();
		start("clicks while a page is drawn");
		usb_mouse(0, 0, 0);
		step(300);
		mouse_to(276, 390);  // OPTIONS
		s_page_us = 300000;  // the menus take what is down after 250 ms for old
		button(1, 40);
		step(1500);
		CHECK(setting("effects") == "100");
		usb_mouse(513 - 276, 212 - 390, 0);  // while nothing is drawn: VOLUME
		step(20);
		usb_mouse(0, 0, 1); step(30); usb_mouse(0, 0, 0);  // while its page is drawn
		step(1500);
		shot("clicks");
		usb_mouse(499 - 513, 294 - 212, 0); step(20); usb_mouse(0, 0, 1); step(30); usb_mouse(0, 0, 0);
		step(1500);
		s_page_us = 3000;
		mouse_to(620, 436);  // ACCEPT
		button(1);
		CHECK(setting("effects") != "100");
		down(-1);
		power();
		ended();
	}
	// A second press while the level loads does not skip its film.
	for (int mouse = 0; s_art && mouse < 2; mouse++)
	{
		clean();
		mkdir(OL_GAME_DIR "/films", 0777);
		copy("outlaws/some.avi", OL_GAME_DIR "/films/op_cr.avi", -1);
		s_by_pad = !mouse;
		s_page_us = 3000;
		s_decoded = 0;
		start(mouse ? "a second click before a film" : "a second press before a film");
		if (mouse) { usb_mouse(0, 0, 0); step(300); mouse_to(276, 230); button(1); mouse_to(506, 213); step(300); }  // MAIN GAME, GOOD
		else { press("", "a"); step(300); }
		CHECK(in_menu() && s_decoded == 0);
		s_page_us = 230000;
		for (int i = 0; i < 2; i++)
		{
			if (mouse) { usb_mouse(0, 0, 1); step(40); usb_mouse(0, 0, 0); step(60); }
			else { pad("a"); step(40); pad(""); step(60); }
		}
		step(300);
		s_page_us = 3000;
		step(3000);
		CHECK(in_menu() && s_decoded > 20);
		power();
		ended();
		remove(OL_GAME_DIR "/films/op_cr.avi");
		rmdir(OL_GAME_DIR "/films");
	}
	s_page_us = 3000;
	s_by_pad = pad_was;
}

// The volume is the launcher's until the player sets one in the game.
static void first_volume(void)
{
	auto run = [](const char* test, int launcher) { ol_volume_forget(); s_launcher = launcher; s_speaker = -1; ol_volume_launcher(); start(test); };
	auto jack = [] { bsp_input_event_t e = {}; e.type = INPUT_EVENT_TYPE_ACTION; e.args_action.type = BSP_INPUT_ACTION_TYPE_AUDIO_JACK; e.args_action.state = true; event(e); };
	auto end = [] { step(100); power(); ended(); };
	s_by_pad = false;
	clean();
	remove(OL_GAME_DIR "/outlaws.cfg");
	run("the launcher's volume", 45);
	CHECK(ol_volume() == 45 && s_speaker == 45 && s_volume_at_start == 45);
	to_levels(); choose(); if (s_art) { choose(); }  // writes the settings
	step(1500);
	CHECK(level_is("HIDEOUT") && setting("level") == "0" && setting("volume") == "(none)" && setting("volume_chosen") == "(none)");
	s_launcher = 20;
	jack();
	CHECK(ol_volume() == 20 && s_speaker == 20);
	end();
	CHECK(setting("volume") == "(none)");
	run("the launcher's volume, changed", 70);
	CHECK(ol_volume() == 70 && s_speaker == 70);
	press("louder", "");
	CHECK(ol_volume() == 75);
	jack();  // the player's own wins
	CHECK(ol_volume() == 75 && s_speaker == 75);
	end();
	CHECK(setting("volume") == "75" && setting("volume_chosen") == "1");
	run("a volume of the player's own", 10);
	CHECK(ol_volume() == 75 && s_speaker == 75 && s_volume_at_start == 75);
	press("louder", "");  // 80, chosen in this version: it stays
	end();
	CHECK(setting("volume") == "80");
	run("the old fixed volume, chosen now", 10);
	CHECK(ol_volume() == 80);
	end();
	for (const char* old : { "volume 80\npicture 0\ndifficulty 1\nlevel 0\n", "volume 30\npicture 0\ndifficulty 1\nlevel 0\n", "volume 0\npicture 0\n" })
	{
		write_file("outlaws.cfg", old);
		run("the settings of 0.2.0", 60);
		const int is = atoi(old + 7);
		CHECK(ol_volume() == (is == 80 ? 60 : is) && s_volume_at_start == ol_volume());
		end();
	}
	run("a launcher at 0", 0);
	remove(OL_GAME_DIR "/outlaws.cfg");
	end();
	run("a launcher at 0, no settings", 0);
	CHECK(ol_volume() == 0 && s_volume_at_start == 0);
	end();
	s_launcher = 45;
	clean();
}

int main(int argc, char** argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc < 2 || chdir(argv[1])) { printf("badge_test <folder with ./outlaws> [folder for pictures]\n"); return 2; }
	s_pictures = argc > 2 ? argv[2] : nullptr;
	if (!ol_video_start()) { return 1; }
	ol_input_start();
	s_art = ol_files_open(OL_GAME_DIR) && ol_file_exists("NMM.PCX");
	for (int by = 0; by < 2; by++)
	{
		s_by_pad = by;
		if (s_art) { own_menus(); own_saves(); films(); }
		else { list_and_menu(); savegames(); other_versions(); }
		quick_menu();
		every_key();
		death_and_next();
		start_check();
		power_button();
		without_files();
		measuring();
	}
	if (s_art) { by_mouse(); }
	short_presses();
	first_volume();
	printf("%d checks, %d failed\n", s_checks, s_failed);
	fflush(stdout);
	_exit(s_failed != 0);
}
