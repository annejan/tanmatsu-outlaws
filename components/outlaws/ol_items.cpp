// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What is listed, what the bag and the elixir do and how fast the lantern
// burns is from OutlawsVR (OutlawsLevelActorInf.cpp, OutlawsLevelActor.cpp).
#include "ol_items.h"
#include "ol_image.h"
#include "ol_level.h"
#include "ol_move.h"
#include "ol_render.h"
#include "ol_sound.h"
#include "ol_state.h"
#include "ol_things.h"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <string>
#include <strings.h>
#include <vector>

namespace {

const char BAG[] = "IDOCBAG", ELIXIR[] = "IELIXER", LANTERN[] = "ILANTERN", OIL[] = "IOIL";
const float OIL_SECONDS = 3;  // for one of oil; not certain
const float FULL = 10;

std::string s_chosen;
std::string s_card_of;
const OlSprite* s_card;
float s_burnt, s_flicker;
unsigned s_flickers;

void tell(const std::string& text) { ol_me.message = text; ol_me.message_left = 2; }

// Not the rounds, the guns, the plates, the gold and the oil.
bool listed(const char* item)
{
	const OlItem* i = ol_item_keep(item);
	const char* kind = i->str("ITEM_CLASS");
	for (const char* no : { "ammo", "armr", "gbar", "gsak", "fuel", "weap" }) { if (!strcasecmp(kind, no)) { return false; } }
	if (i->func.compare(0, 7, "WEAPON_") == 0 || i->num("NO_SHOW") || !*kind) { return false; }
	return true;
}

std::vector<std::string> list(void)
{
	std::vector<std::string> l;
	for (const char* first : { BAG, ELIXIR }) { if (ol_have(first) > 0) { l.push_back(first); } }
	l.push_back(LANTERN);  // the marshal always has it
	for (const OlCarried& c : ol_pockets)
	{
		if (c.count > 0 && std::find(l.begin(), l.end(), c.item) == l.end() && listed(c.item.c_str())) { l.push_back(c.item); }
	}
	return l;
}

std::string name_of(const std::string& item)
{
	if (item == BAG) { return ol_message(304) + " " + std::to_string(ol_have(BAG)); }
	if (item == ELIXIR) { return "Elixir"; }
	if (item == LANTERN) { return ol_message(322) + (ol_me.lamp ? ", lit" : "") + ", oil " + std::to_string(ol_have(OIL)); }
	const std::string text = ol_message(ol_item_keep(ol_item_keep(item.c_str())->str("GROUND_ITEM"))->num("PICKUP_MSG", -1));
	return text.empty() ? item : text;
}

void lamp(void)
{
	OlMe& me = ol_me;
	if (me.lamp) { me.lamp = false; tell(name_of(LANTERN)); return; }
	if (ol_have(OIL) <= 0) { tell("The lantern has no oil"); return; }
	me.lamp = true;
	ol_sound("light");
	tell(name_of(LANTERN));
}

void use(const std::string& item)
{
	OlMe& me = ol_me;
	if (item == LANTERN) { lamp(); return; }
	if (item == BAG || item == ELIXIR)
	{
		if (me.health >= FULL) { tell("You are in good health"); return; }
		const int need = item == BAG ? std::min(ol_have(BAG), int(ceilf(FULL - me.health))) : 1;
		if (!ol_take(item.c_str(), need)) { return; }
		me.health = item == BAG ? std::min(FULL, me.health + need) : FULL;
		const char* sound = ol_item_keep(item.c_str())->str(item == BAG ? "SND_USE_S" : "SOUND_0");
		ol_sound(*sound ? sound : "cool");
		if (item == ELIXIR) { ol_say(311); } else { tell(name_of(BAG)); }
		return;
	}
	// A key or a tool: the hand on what is in front does the same here.
	if (!ol_move_use()) { tell(name_of(item)); }
}

}  // namespace

void ol_items_start(void)
{
	ol_me.lamp = false;
	s_burnt = 0;
	ol_render_lamp(-1);
	for (const char* s : { "light", "cool", "swallow" }) { ol_sound_load(s, true); }
}

const char* ol_items_chosen(void)
{
	const std::vector<std::string> l = list();
	if (std::find(l.begin(), l.end(), s_chosen) == l.end()) { s_chosen = l[0]; }
	return s_chosen.c_str();
}

const OlSprite* ol_items_card(void)
{
	const std::string item = ol_items_chosen();
	if (item != s_card_of)
	{
		s_card_of = item;
		// The elixir's own picture is that of a key; its card is another file.
		const char* picture = item == ELIXIR ? "ELIXCRD.NWX" : item == LANTERN ? "ILANTERN.NWX" : nullptr;
		OlSprite* s = picture ? ol_sprite_load(picture) : ol_item_keep(item.c_str())->sprite;
		if (s) { s->kept = true; }
		s_card = s;
	}
	return s_card;
}

void ol_items_tick(const OlItemKeys& in, float seconds)
{
	OlMe& me = ol_me;
	if (me.dead) { me.lamp = false; }
	else
	{
		if (in.turn)
		{
			ol_items_chosen();
			const std::vector<std::string> l = list();
			const int n = int(l.size()), at = int(std::find(l.begin(), l.end(), s_chosen) - l.begin());
			s_chosen = l[(at + in.turn + n) % n];
			tell(name_of(s_chosen));
		}
		if (in.use) { use(ol_items_chosen()); }
		if (in.lamp) { lamp(); }
	}
	if (!me.lamp) { ol_render_lamp(-1); return; }
	s_burnt += seconds;
	if (s_burnt >= OIL_SECONDS)
	{
		s_burnt -= OIL_SECONDS;
		if (!ol_take(OIL, 1) || ol_have(OIL) <= 0) { me.lamp = false; tell("The lantern is out of oil"); ol_render_lamp(-1); return; }
	}
	s_flicker += seconds;
	if (s_flicker > 0.08f) { s_flicker = 0; s_flickers = s_flickers * 5 + 3; }
	ol_render_lamp(1 + (s_flickers >> 3 & 3));
}

void ol_items_state(OlState& s) { s.io(s_chosen); s.io(s_burnt); }
