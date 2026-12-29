// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The numbers are in the game's ITM files, the moment of a shot and of each
// round that goes in are events of the animations. That a gun comes full and
// how a shot scatters is from OutlawsVR (OutlawsPlayerWeapons.cpp).
#include "ol_weapon.h"
#include "ol_enemy.h"
#include "ol_level.h"
#include "ol_move.h"
#include "ol_sound.h"
#include "ol_state.h"
#include "ol_things.h"

#include <algorithm>
#include <math.h>
#include <strings.h>

namespace {

struct Kind { const char* carried; const char* hand; };  // in the pockets, and as it is drawn
const Kind KINDS[10] = {
	{ "", "" }, { "IFIST", "IJFIST" }, { "IPISTOL", "IJPISTOL" }, { "IRIFLE", "IJRIFLE" }, { "ISGUN", "IJSGUN" },
	{ "IDBSGUN", "IJDBSGUN" }, { "ISAWGUN", "IJSAWGUN" }, { "IDYNAM", "IJDYNAM" }, { "IKNIFE", "IJKNIFE" }, { "IGATGUN", "IGATGUN" },
};
const int FISTS = 1, STICKS = 7, KNIFE = 8;
const float CHANGE = 0.25f;  // seconds to lower one and to raise the next, each; not certain

enum Doing { REST, FIRES, EMPTY, LOADS };
OlItem* s_item;
int s_slot, s_next, s_magazine[10];
Doing s_doing;
int s_chor, s_cursor;
bool s_other;
float s_time, s_change;
bool s_was_down;
bool s_scoped;                // the eye is at the scope
const int RIFLE = 3;
const float ZOOM = 3;         // not certain: the original shows a small round picture in the ring

bool has(int slot) { return slot == FISTS || (slot >= 2 && slot <= 9 && ol_have(KINDS[slot].carried) > 0); }
bool thrown(int slot) { return slot == STICKS || slot == KNIFE; }
int capacity(void) { return std::max(1, s_item->num("SHOT_CAPACITY", 1)); }
const char* key(const char* name, bool other)
{
	static char text[32];
	snprintf(text, sizeof text, "%s_%d", name, other ? 2 : 1);
	return text;
}

void take(int slot)
{
	s_scoped = false;
	s_slot = slot;
	s_item = ol_item_keep(KINDS[slot].hand);
	s_doing = REST;
	s_chor = s_item->num("REST_CHOR", 0);
	s_time = 0;
	s_cursor = 0;
	for (const char* s : { "FIRE_SOUND_1", "FIRE_SOUND_2", "NO_AMMO_SOUND_1", "RELOAD_SOUND", "ACTION_SOUND_1", "ACTION_SOUND_2" }) { ol_sound_load(s_item->str(s), true); }
}

int rest(void) { return s_item->num(s_scoped ? "SCOPE_REST_CHOR" : "REST_CHOR", 0); }

void play(Doing doing, int chor)
{
	const OlSprite* s = s_item->sprite;
	if (!s || chor < 0 || chor >= int(s->chors.size())) { chor = 0; }
	s_doing = doing;
	s_chor = chor;
	s_time = 0;
	s_cursor = 0;
}

void choose(int slot)
{
	if (!has(slot) || slot == s_slot) { s_next = 0; return; }
	s_next = slot;
}

void throw_it(OlPoint eye, bool other)
{
	if (s_slot == KNIFE)
	{
		if (other) { ol_shoot(eye, ol_player.sector, ol_direction(ol_player.yaw, ol_player.pitch), 7, s_item->real("DAMAGE_2", 4), true); return; }
		if (!ol_take("IKNIFE", 1)) { return; }
		// Its flight is not drawn: it hits at once, and lies where it fell.
		const OlPoint d = ol_direction(ol_player.yaw, ol_player.pitch);
		int sector = ol_player.sector;
		float x, y, z;
		ol_move_eye(&x, &y, &z, &sector);
		const float range = s_item->real("RANGE_1", 30);
		ol_shoot(eye, sector, d, range, s_item->real("DAMAGE_1", 4), true);
		const OlTrace t = ol_trace(eye, sector, d, range, true);
		const float back = std::max(0.f, t.t - 1);
		const float px = eye.x + d.x * back, pz = eye.z + d.z * back;
		if (t.sector >= 0) { ol_drop("GKNIFE", { px, ol_level.s[t.sector].floor.at(px, pz), pz }, t.sector); }
		return;
	}
	if (ol_take("IDYNAM", 1)) { ol_throw_stick(eye, ol_player.yaw, ol_player.pitch, !other); }
}

// EVENT 1 of the animation.
void goes_off(void)
{
	if (s_doing == LOADS)
	{
		if (s_magazine[s_slot] < capacity() && ol_take(s_item->str("AMMO"), 1)) { s_magazine[s_slot]++; ol_sound(s_item->str("RELOAD_SOUND")); }
		return;
	}
	const char* sound = s_doing == EMPTY ? s_item->str(key("NO_AMMO_SOUND", s_other)) : s_item->str(key("FIRE_SOUND", s_other));
	if (s_doing == EMPTY) { ol_sound(sound); return; }
	OlPoint eye;
	int sector;
	ol_move_eye(&eye.x, &eye.y, &eye.z, &sector);
	if (thrown(s_slot)) { ol_sound(sound); throw_it(eye, s_other); return; }
	const float range = s_item->real(key("RANGE", s_other), 100), damage = s_item->real(key("DAMAGE", s_other), 1);
	if (s_slot == FISTS)
	{
		if (ol_shoot(eye, sector, ol_direction(ol_player.yaw, ol_player.pitch), range, damage, true)) { ol_sound(sound); }
		return;
	}
	if (s_magazine[s_slot] <= 0) { return; }
	s_magazine[s_slot]--;
	ol_sound(sound);
	ol_enemy_noise(eye);
	const float variance = s_item->real(key("VARIANCE", s_other), 0), spread = s_item->real(key("SPREAD", s_other), 0);
	const float yaw = ol_player.yaw + ol_random(-variance, variance), pitch = ol_player.pitch + ol_random(-variance, variance);
	const int pellets = std::max(1, s_item->num("SHOT_MULTIPLES", 1));
	for (int i = 0; i < pellets; i++)
	{
		const bool stray = i || spread == 0;
		ol_shoot(eye, sector, ol_direction(yaw + (stray ? ol_random(-spread, spread) : 0), pitch + (stray ? ol_random(-spread, spread) : 0)), range, damage, false);
	}
}

void pull(bool other)
{
	s_other = other;
	if (s_slot == FISTS || (thrown(s_slot) && ol_have(KINDS[s_slot].carried) > 0) || s_magazine[s_slot] > 0)
	{
		// A stick is thrown by the animation that has the throw in it.
		const int chor = s_slot == STICKS ? 6 : s_scoped ? s_item->num("SCOPE_FIRE_CHOR_1", 21) : s_item->num(key("FIRE_CHOR", other), 5);
		play(FIRES, chor);
		if (s_slot == FISTS || s_slot == KNIFE) { ol_sound(s_item->str(key("ACTION_SOUND", other))); }
	}
	else if (!thrown(s_slot)) { play(EMPTY, s_scoped ? s_item->num("SCOPE_NO_AMMO_CHOR_1", 22) : s_item->num(key("NO_AMMO_CHOR", other), 9)); }
}

bool can_load(void) { return s_slot != FISTS && !thrown(s_slot) && s_magazine[s_slot] < capacity() && ol_have(s_item->str("AMMO")) > 0; }

}  // namespace

void ol_weapon_new_game(void)
{
	s_slot = 2;
	for (int i = 2; i < 10; i++) { s_magazine[i] = std::max(1, ol_item_keep(KINDS[i].hand)->num("SHOT_CAPACITY", 1)); }
}

OlHands ol_weapon_hands(void)
{
	OlHands h = { s_slot, {} };
	std::copy(s_magazine, s_magazine + 10, h.magazine);
	return h;
}

void ol_weapon_start(const OlHands& hands)
{
	const int slot = hands.slot;
	std::copy(hands.magazine, hands.magazine + 10, s_magazine);
	s_was_down = true;  // the press that started the level is no shot
	s_next = 0;
	s_change = 0;
	take(has(slot) ? slot : has(2) ? 2 : FISTS);
}

void ol_weapon_found(const char* item)
{
	// A new gun that is better than the fists comes into the hand.
	for (int i = 2; i < 10; i++) { if (!strcasecmp(item, KINDS[i].carried) && ol_have(item) == 1 && s_slot == FISTS && s_item) { choose(i); } }
}

int ol_weapon_slot(void) { return s_slot; }
int ol_weapon_loaded(void) { return s_slot == FISTS || thrown(s_slot) ? -1 : s_magazine[s_slot]; }
int ol_weapon_reserve(void) { return s_slot == FISTS || !s_item ? -1 : ol_have(thrown(s_slot) ? KINDS[s_slot].carried : s_item->str("AMMO")); }

void ol_weapon_tick(const OlTrigger& in, float seconds)
{
	if (!s_item) { return; }
	if (in.choose) { choose(in.choose); }
	if (in.turn)
	{
		int slot = s_next ? s_next : s_slot;
		for (int i = 0; i < 9; i++) { slot = (slot - 1 + in.turn + 9) % 9 + 1; if (has(slot)) { break; } }
		choose(slot);
	}
	s_time += seconds;
	const OlSprite* sprite = s_item->sprite;
	if (!sprite || s_chor >= int(sprite->chors.size())) { return; }
	const OlChor& c = sprite->chors[s_chor];
	const Doing doing = s_doing;
	OlChorStep step;
	for (int guard = 0; guard < 8 && ol_chor_step(c, s_time, s_cursor, step); guard++)
	{
		if (step.op == CHOR_EVENT && step.value == 1) { goes_off(); }
	}
	bool down = in.fire || in.other;
	const bool fresh = down && !s_was_down;
	s_was_down = down;
	// With a scope the rifle's other way to fire is to look through it.
	const char* scope = s_slot == RIFLE ? s_item->str("SCOPE_ITEM") : "";
	if (in.other && *scope && ol_have(scope) > 0)
	{
		if (fresh && s_doing == REST && !s_next) { s_scoped = !s_scoped; play(REST, rest()); return; }
		if (!in.fire) { down = false; }
	}
	if (s_doing != doing) { return; }
	const bool over = c.loops ? s_time * std::max(1.f, c.fps) >= c.length : s_time >= c.seconds();
	if (s_doing == FIRES && c.loops && over && !(s_other ? in.other : in.fire)) { play(REST, rest()); }
	else if (s_doing == FIRES && c.loops && s_magazine[s_slot] <= 0) { play(REST, rest()); }
	else if (s_doing == LOADS && fresh && s_magazine[s_slot] > 0) { pull(in.other); return; }  // a shot ends the loading
	else if (s_doing == LOADS && !can_load() && over) { play(REST, rest()); }
	else if (s_doing != REST && over && !c.loops)
	{
		play(REST, rest());
		if (thrown(s_slot) && ol_have(KINDS[s_slot].carried) <= 0) { s_next = has(2) ? 2 : FISTS; }
	}
	if (s_next && s_doing != FIRES)
	{
		s_change += seconds;
		if (s_change >= CHANGE) { const int next = s_next; s_next = 0; take(next); }
		return;
	}
	s_change = std::max(0.f, s_change - seconds);
	if (s_change > 0 || s_doing != REST) { return; }
	if (in.reload && can_load()) { s_scoped = false; play(LOADS, s_item->num("RELOAD_CHOR", 8)); }
	// The original only clicks; here the trigger of an empty gun loads it.
	else if (down && ol_weapon_loaded() == 0 && can_load()) { s_scoped = false; play(LOADS, s_item->num("RELOAD_CHOR", 8)); }
	else if (down && (fresh || ol_weapon_loaded() != 0)) { pull(in.other); }
}

float ol_weapon_zoom(void) { return s_item && s_scoped && !ol_me.dead ? ZOOM : 1; }

bool ol_weapon_picture(const OlSprite** sprite, int* frame, float* drop)
{
	if (!s_item || !s_item->sprite || ol_me.dead) { return false; }
	*sprite = s_item->sprite;
	*frame = s_item->sprite->frame(s_chor, 0, s_time, true);
	*drop = std::clamp(s_change / CHANGE, 0.f, 1.f);
	return *frame >= 0;
}

void ol_weapon_state(OlState& s)
{
	int slot = s_slot;
	s.io(slot);
	if (slot < 1 || slot > 9) { s.ok = false; return; }
	if (s.loading) { take(slot); }
	for (int& m : s_magazine) { s.io(m); }
	s.io(s_next, s_doing, s_chor, s_cursor, s_other, s_time, s_change, s_scoped);
	if (s.loading) { s_was_down = true; }  // the press that loaded the game is no shot
	if (s_next < 0 || s_next > 9 || s_chor < 0) { s.ok = false; s_next = s_chor = 0; }
}
