// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The rules and the numbers are from OutlawsVR (OutlawsLevelActorInf.cpp,
// OutlawsLevelActorShoot.cpp, OutlawsLevelActorEnemies.cpp), which found many
// of them in the original program. "Not certain" marks our own guesses.
#include "ol_things.h"
#include "ol_enemy.h"
#include "ol_files.h"
#include "ol_inf.h"
#include "ol_level.h"
#include "ol_move.h"
#include "ol_port.h"
#include "ol_sound.h"
#include "ol_state.h"
#include "ol_weapon.h"

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>

OlMe ol_me;
std::vector<OlCarried> ol_pockets;

namespace {

const float FULL = 10, BADGE_SECONDS = 30, NEAR_THING = 1.5f + 1;

struct Pickup { OlObject* object; bool wait_clear; };
struct Prop { OlObject* object; float radius, height; bool hangs, by_shot; int next_step; bool active; };
struct Generator { OlPoint where; int sector; std::string wav; float every, wait, volume; bool point; float far; };
struct Effect { OlObject* object; };
struct Stick  // dynamite in the air, or that will go off
{
	OlObject* object;
	float left;            // seconds; below 0: it is not lit
	bool flies, by_enemy;
	float vx, vy, vz;
};

std::vector<Pickup> s_pickups;
std::vector<Prop> s_props;
std::vector<Generator> s_generators;
std::vector<Effect> s_effects;
std::vector<Stick> s_sticks;
std::vector<std::string> s_prop_sounds;
std::string s_messages;
float s_floor_hurt, s_shriek, s_grunt;
float s_top_y;        // of the jump or the fall
bool s_was_on_ground;
uint32_t s_seed = 1;

bool is(const OlItem* i, const char* func) { return i->func == func; }
bool ends_with(const std::string& s, const char* end) { const size_t n = strlen(end); return s.size() >= n && !s.compare(s.size() - n, n, end); }

bool same(const char* a, const char* b) { return !strcasecmp(a, b); }

int most_of(const std::string& key, const OlItem* i)
{
	const int most = i->num("MAX_COUNT", 1);
	return key == "IPISTOL" || key == "ISAWGUN" ? std::max(most, 1) : most;
}

OlCarried* carried(const char* item)
{
	const std::string key = ol_upper(item);
	for (OlCarried& c : ol_pockets) { if (c.item == key) { return &c; } }
	return nullptr;
}

// One of the things that a pickup gives. n: "", "1", "2"...
bool give_entry(const OlItem* i, const std::string& n)
{
	const char* item = i->str(("PICKUP" + n).c_str());
	const int count = i->num(("COUNT" + n).c_str(), 1);
	if (!*item) { return false; }
	if (same(item, "ibadge")) { ol_me.badge = BADGE_SECONDS; }
	else if (!ol_give(item, count)) { return false; }
	ol_say(i->num(("PICKUP_MSG" + n).c_str(), -1), count);
	return true;
}

bool pick_up(OlObject* o)
{
	const OlItem* i = o->item;
	if (is(i, "INV_INSTANTGROUNDOBJECT"))
	{
		// A canteen or an elixir: tenths of the full health, at once.
		if (ol_me.health >= FULL) { return false; }
		ol_me.health = std::min(FULL, ol_me.health + i->num("HEALTH_B") / 10.f);
		ol_say(i->num("PICKUP_MSG", -1));
	}
	else
	{
		bool any = false;
		for (int k = 0; k < std::max(1, i->num("PICKUP_COUNT", 1)); k++) { any |= give_entry(i, k ? std::to_string(k) : ""); }
		if (!any) { return false; }  // it stays until there is room for it
	}
	const char* sound = i->str("PICKUP_SOUND");
	ol_sound(*sound ? sound : "powerup");
	ol_me.gold_flash = 1;
	return true;
}

void add_pickup(OlObject* o) { s_pickups.push_back({ o, false }); }

bool is_pickup(const OlItem* i)
{
	return is(i, "INV_GROUNDOBJECT") || is(i, "INV_GSHERIFFSTAR") || is(i, "INV_INSTANTGROUNDOBJECT") || (is(i, "SHOT_PROJECTILEDISPATCH") && *i->str("PICKUP"));
}

OlPoint middle(const Prop& p)
{
	const float base = p.hangs ? p.object->y - p.height : p.object->y;
	return { p.object->x, base + p.height / 2, p.object->z };
}

void play(Prop& p, int chor)
{
	OlObject& o = *p.object;
	o.chor = chor;
	o.time = 0;
	o.once = chor != 0;
	p.active = chor != 0;
	p.next_step = 0;
}

// A shot or a hand sets the next of its animations off.
void react(Prop& p)
{
	const OlSprite* s = p.object->item->sprite;
	if (!p.active && s && p.object->chor + 1 < int(s->chors.size())) { play(p, p.object->chor + 1); }
}

// True: it is gone.
bool prop_tick(Prop& p)
{
	OlObject& o = *p.object;
	const OlChor& c = o.item->sprite->chors[o.chor];
	const int shown = int(o.time * std::max(1.f, c.fps));
	OlChorStep step;
	while (p.active && p.next_step < int(c.steps.size()) && ol_chor_step(c, o.time, p.next_step, step))
	{
		if (step.op == CHOR_SOUND)
		{
			if (step.value >= 0 && step.value < int(s_prop_sounds.size())) { ol_sound_at(s_prop_sounds[step.value].c_str(), middle(p)); }
		}
		else if (step.op == CHOR_GOTO) { play(p, std::clamp(step.value, 0, int(o.item->sprite->chors.size()) - 1)); return false; }
		else if (step.op == CHOR_EVENT)
		{
			if (step.value == 4) { p.radius = o.radius = 0; }
			if (step.value == 5) { ol_sound_at("explode", middle(p)); }
			if (step.value == 3 || step.value == 5) { ol_inf_sector_event(o.sector, EV_OBJECT); }
		}
		else if (step.op == CHOR_GONE) { return true; }
	}
	if (p.active && shown >= c.length && p.next_step >= int(c.steps.size())) { p.active = false; }
	return false;
}

void generators(float seconds)
{
	const OlPoint ear = ol_player_eye();
	for (Generator& g : s_generators)
	{
		g.wait -= seconds;
		if (g.wait > 0) { continue; }
		// Below 0: every so many seconds. Above: so many times a minute, more or less.
		g.wait = g.every < 0 ? std::max(0.3f, -g.every) : 60 / std::max(0.1f, g.every) * ol_random(0.4f, 1.6f);
		if (!g.point) { if (!ol_sound_playing(g.wav.c_str())) { ol_sound(g.wav.c_str(), g.volume); } continue; }
		const float dx = g.where.x - ear.x, dy = g.where.y - ear.y, dz = g.where.z - ear.z;
		if (dx * dx + dy * dy + dz * dz > g.far * g.far) { continue; }
		const OlPoint up = { g.where.x, g.where.y + 1, g.where.z };
		const bool clear = ol_sees(ear, ol_player.sector, up);
		if (!clear && g.sector != ol_player.sector) { continue; }
		ol_sound_at(g.wav.c_str(), g.where, clear ? g.volume : g.volume * 0.5f);
	}
}

// Floors and rooms that hurt, and falls.
void dangers(float seconds)
{
	const OlSector& s = ol_level.s[ol_player.sector];
	const bool stands = ol_player.on_ground;
	if ((s.flags & SF_KILLS) || (stands && (s.flags & SF_FLOOR_KILLS))) { ol_hurt(1e6f, 1, true); return; }
	const float rate = ((s.flags & SF_HURTS) || (stands && (s.flags & SF_FLOOR_HURTS))) ? 1
	                 : ((s.flags & SF_HURTS_LITTLE) || (stands && (s.flags & SF_FLOOR_HURTS_LITTLE))) ? 0.5f : 0;
	s_shriek -= seconds;
	if (rate > 0)
	{
		s_floor_hurt += rate * seconds;
		if (s_floor_hurt >= 0.25f)
		{
			if (s_shriek <= 0) { ol_sound("shriek1"); s_shriek = 1.2f; }
			s_grunt = std::max(s_grunt, 0.1f);
			ol_hurt(s_floor_hurt, 1, true);
			s_floor_hurt = 0;
		}
	}
	if (s.flags & SF_WATER) { s_top_y = ol_player.y; s_was_on_ground = false; return; }
	if (stands && !s_was_on_ground)
	{
		// The speed at the ground, by half of the sector's gravity.
		const float drop = std::max(0.f, s_top_y - ol_player.y), v = sqrtf(fabsf(s.gravity) * drop);
		if (v > 45) { ol_sound("splat"); ol_hurt(0.2f * (v - 45), 1, true); }
		else if (drop > 6) { ol_sound("land"); }
		else if (drop > 2) { ol_sound("landlite"); }
	}
	s_top_y = stands ? ol_player.y : std::max(s_top_y, ol_player.y);
	s_was_on_ground = stands;
}

float falloff(float d, float radius)
{
	if (d <= radius * 0.25f) { return 1; }
	const float k = std::max(0.f, (radius - d) / (0.75f * radius));
	return k * k;
}

float distance(OlPoint a, OlPoint b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

void preload(const OlItem* i)
{
	for (const auto& d : i->data)
	{
		const std::string value = ol_upper(d.second.c_str());
		const bool list = value.find(".WAV") != std::string::npos;
		if (!list && !ends_with(d.first, "SOUND") && d.first.find("SOUND_") == std::string::npos && d.first.compare(0, 4, "SND_")) { continue; }
		for (size_t at = 0; at < value.size();)
		{
			size_t end = value.find(',', at);
			if (end == std::string::npos) { end = value.size(); }
			ol_sound_load(value.substr(at, end - at).c_str(), i->kept);
			at = end + 1;
		}
	}
}

}  // namespace

float ol_random(float from, float to)
{
	s_seed = s_seed * 1664525 + 1013904223;
	return from + (to - from) * float(s_seed >> 8) / 16777216.f;
}
int ol_random_int(int n) { return std::min(n - 1, int(ol_random(0, float(n)))); }

OlPoint ol_player_eye(void)
{
	OlPoint p;
	int sector;
	ol_move_eye(&p.x, &p.y, &p.z, &sector);
	return p;
}

int ol_have(const char* item) { const OlCarried* c = carried(item); return c ? c->count : 0; }

bool ol_give(const char* item, int count)
{
	const std::string key = ol_upper(item);
	const OlItem* i = ol_item_keep(item);
	const char* kind = i->str("ITEM_CLASS");
	if (same(kind, "armr"))
	{
		// Only a better plate than the one that is worn.
		if (count <= ol_me.armour) { return false; }
		ol_me.armour = float(std::min(count, i->num("MAX_COUNT", 150)));
		return true;
	}
	OlCarried* c = carried(item);
	if (!c) { ol_pockets.push_back({ key, 0 }); c = &ol_pockets.back(); }
	const int most = most_of(key, i);
	if (c->count >= most || count <= 0) { return false; }
	c->count = std::min(most, c->count + count);
	if (same(kind, "gbar")) { ol_me.gold += count; }
	if (same(kind, "gsak")) { ol_me.gold += 5 * count; }
	ol_weapon_found(key.c_str());
	return true;
}

bool ol_take(const char* item, int count)
{
	OlCarried* c = carried(item);
	if (!c || c->count < count) { return false; }
	c->count -= count;
	return true;
}

// Not certain: in the original a tool (a crowbar, a shovel) may have to be in
// the hand. Here it is enough to carry it.
bool ol_have_use(int use_id)
{
	for (const OlCarried& c : ol_pockets) { if (c.count > 0 && ol_item_keep(c.item.c_str())->num("USE_ID", -1) == use_id) { return true; } }
	return false;
}
void ol_take_use(int use_id)
{
	for (OlCarried& c : ol_pockets) { if (c.count > 0 && ol_item_keep(c.item.c_str())->num("USE_ID", -1) == use_id) { c.count--; return; } }
}

void ol_new_game(void)
{
	ol_me = OlMe();
	ol_pockets.clear();
	const OlItem* james = ol_item_keep("cidjames");
	for (int k = 1; k < 16; k++)
	{
		const char* item = james->str(("START_ITEM_" + std::to_string(k)).c_str());
		if (!*item) { break; }
		ol_give(item, james->num(("START_COUNT_" + std::to_string(k)).c_str(), 1));
	}
	if (ol_pockets.empty()) { ol_give("ibullit", 24); }
	ol_me.gold_flash = 0;
}

std::string ol_message(int number, int count)
{
	if (number < 0) { return ""; }
	if (s_messages.empty())
	{
		size_t size = 0;
		uint8_t* d = ol_file_load("LOCAL.MSG", &size);
		s_messages = d ? std::string("\n") + (const char*)d : "\n";
		free(d);
	}
	// A line is: number  priority: "text"
	const std::string start = std::to_string(number);
	for (size_t at = 0; (at = s_messages.find('\n', at)) != std::string::npos;)
	{
		at = s_messages.find_first_not_of(" \t", at + 1);
		if (at == std::string::npos) { return ""; }
		if (s_messages.compare(at, start.size(), start) || isdigit((unsigned char)s_messages[at + start.size()])) { continue; }
		const size_t from = s_messages.find('"', at), to = from == std::string::npos ? from : s_messages.find('"', from + 1);
		if (to == std::string::npos || s_messages.find('\n', at) < from) { continue; }
		std::string text = s_messages.substr(from + 1, to - from - 1);
		const size_t d = text.find("%d");
		if (d != std::string::npos) { text.replace(d, 2, std::to_string(count)); }
		return text;
	}
	return "";
}

void ol_say(int number, int count)
{
	const std::string text = ol_message(number, count);
	if (!text.empty()) { ol_me.message = text; ol_me.message_left = 3; }
}

void ol_hurt(float points, float place, bool past_armour)
{
	if (ol_me.dead || points <= 0 || ol_me.immortal) { return; }
	if (ol_me.badge > 0) { points *= 0.5f; }
	const float plate = past_armour ? 0 : ol_me.armour / 10;
	if (plate > 0)
	{
		if (plate >= points) { ol_me.armour -= roundf(points * 10); points = 0; }
		else { points -= plate; ol_me.armour = 0; }
		ol_sound(ol_me.armour >= 50 ? "armor3" : "armor1");
	}
	points *= place;
	ol_me.health = std::max(0.f, ol_me.health - points);
	if (points > 0) { ol_me.red = std::min(1.f, ol_me.red + 0.3f + points * 0.2f); }
	if (ol_me.health <= 0)
	{
		ol_me.dead = true;
		ol_me.dead_for = 0;
		const char* cry = ol_item_keep("cidjames")->str("SND_DIE");
		ol_sound(*cry ? cry : "jadie");
	}
	else if (points > 0 && s_grunt <= 0) { ol_sound("hit"); s_grunt = 0.3f; }
}

float ol_line_in_body(OlPoint f, OlPoint d, float x, float y, float z, float radius, float height)
{
	const float ox = f.x - x, oz = f.z - z;
	const float a = d.x * d.x + d.z * d.z, b = ox * d.x + oz * d.z, c = ox * ox + oz * oz - radius * radius;
	if (a < 1e-8f) { return -1; }
	const float q = b * b - a * c;
	if (q < 0) { return -1; }
	const float r = sqrtf(q), t1 = (-b + r) / a, t = std::max(0.f, (-b - r) / a);
	if (t1 < 0) { return -1; }
	const float h = f.y + d.y * t;
	return h >= y && h <= y + height ? t : -1;
}

void ol_break_panes(const OlTrace& t)
{
	for (int i = 0; i < t.panes; i++)
	{
		OlSector& s = ol_level.s[t.pane[i].sector];
		OlWall& w = s.w[t.pane[i].wall];
		const OlVertex a = s.v[w.v1], b = s.v[w.v2];
		for (int side = 0; side < 2; side++)
		{
			OlWall* one = &w;
			if (side)
			{
				if (w.adjoin < 0 || w.mirror < 0 || w.mirror >= int(ol_level.s[w.adjoin].w.size())) { break; }
				one = &ol_level.s[w.adjoin].w[w.mirror];
			}
			one->flags = (one->flags & ~uint32_t(WF_SHATTER)) | WF_SHOTS_PASS;
			if (one->mid.tex >= 0) { ol_texture_step(one->mid.tex, -1); }
		}
		ol_sound_at("shattr1", { (a.x + b.x) / 2, s.floor.y + 4, (a.z + b.z) / 2 });
	}
}

OlObject* ol_effect(const char* nwx, OlPoint at, int sector)
{
	OlItem* i = ol_item_of(nwx);
	if (!i->sprite || i->sprite->chors.empty()) { return nullptr; }
	OlObject* o = ol_object_new(i, sector, at.x, at.y, at.z, 0);
	o->once = true;
	s_effects.push_back({ o });
	return o;
}

bool ol_shoot(OlPoint from, int sector, OlPoint dir, float range, float damage, bool blow)
{
	if (ol_me.badge > 0) { damage *= 2; }
	const OlTrace t = ol_trace(from, sector, dir, range, !blow);
	float best = t.t;
	Prop* prop = nullptr;
	for (Prop& p : s_props)
	{
		if (!p.by_shot || p.radius <= 0 || p.object->hidden) { continue; }
		const float base = p.hangs ? p.object->y - p.height : p.object->y;
		const float at = ol_line_in_body(from, dir, p.object->x, base, p.object->z, p.radius, p.height);
		if (at >= 0 && at < best) { best = at; prop = &p; }
	}
	const bool somebody = ol_enemy_hit(from, dir, best, damage, blow);
	if (!blow) { ol_break_panes(t); }
	if (somebody) { return true; }
	if (prop) { react(*prop); return false; }
	// What the bullet strikes hears of it.
	if (t.kind == OlTrace::WALL)
	{
		const OlWall& w = ol_level.s[t.sector].w[t.wall];
		ol_inf_wall_event(t.sector, t.wall, EV_SHOOT);
		for (int k : { w.adjoin, w.dadjoin }) { if (k >= 0) { ol_inf_sector_event(k, EV_SHOOT); } }
	}
	else if (t.kind == OlTrace::FLOOR || t.kind == OlTrace::CEILING) { ol_inf_sector_event(t.sector, EV_SHOOT); }
	if (t.kind == OlTrace::WALL && !blow && ol_random_int(4) == 0) { ol_sound_at("ricochet", t.at, 0.6f); }  // how often: not certain
	return false;
}

void ol_explode(OlPoint at, int sector, bool by_enemy, const OlObject* spare)
{
	const OlItem* stick = ol_item_keep("pdynam");
	const float radius = stick->real("RADIUS", 50), walls = stick->real("WALL_RADIUS", 15), damage = stick->real("DAMAGE", 12);
	ol_sound_at("explode", at, 1.5f);
	const OlPoint from = { at.x, at.y + 0.7f, at.z };
	ol_effect("TNTBOOM.NWX", at, sector);
	const OlPoint me = { ol_player.x, ol_player.y + ol_player.height / 2, ol_player.z };
	const float d = distance(from, me);
	if (d < radius && ol_sees(from, sector, me)) { ol_hurt(damage * falloff(d, radius), 0.5f, false); }
	ol_enemy_blast(from, sector, radius, damage, by_enemy ? 1 : ol_me.badge > 0 ? 2 : 1, spare);
	for (Prop& p : s_props)
	{
		const OlPoint m = middle(p);
		if (p.by_shot && distance(at, m) < radius && ol_sees(from, sector, m)) { react(p); }
	}
	for (Stick& s : s_sticks)
	{
		const OlPoint m = { s.object->x, s.object->y + 0.3f, s.object->z };
		const float far = distance(at, m);
		if (far < radius && far > 0 && ol_sees(from, sector, m)) { s.left = std::min(s.left < 0 ? 9 : s.left, 0.12f + 0.1f * far / radius + ol_random(0, 0.08f)); }
	}
	for (Pickup& p : s_pickups)
	{
		if (!is(p.object->item, "SHOT_PROJECTILEDISPATCH") || p.object->hidden) { continue; }
		const OlPoint m = { p.object->x, p.object->y + 0.3f, p.object->z };
		const float far = distance(at, m);
		if (far < radius && far > 0.01f && ol_sees(from, sector, m)) { s_sticks.push_back({ p.object, 0.12f + 0.1f * far / radius, false, by_enemy, 0, 0, 0 }); p.object = nullptr; }
	}
	s_pickups.erase(std::remove_if(s_pickups.begin(), s_pickups.end(), [](const Pickup& p) { return !p.object; }), s_pickups.end());
	// Walls and sectors that wait for a blast.
	for (int i = 0; i < int(ol_level.s.size()); i++)
	{
		const OlSector& s = ol_level.s[i];
		const float dx = std::max({ s.min_x - at.x, 0.f, at.x - s.max_x }), dz = std::max({ s.min_z - at.z, 0.f, at.z - s.max_z });
		const float dy = std::max({ s.floor.y - at.y, 0.f, at.y - s.ceil.y });
		if (dx * dx + dy * dy + dz * dz > walls * walls && i != sector) { continue; }
		ol_inf_sector_event(i, EV_EXPLOSION);
		for (size_t w = 0; w < s.w.size(); w++)
		{
			const OlVertex a = s.v[s.w[w].v1], b = s.v[s.w[w].v2];
			if (hypotf(a.x - at.x, a.z - at.z) > radius || hypotf(b.x - at.x, b.z - at.z) > radius) { continue; }
			if (s.w[w].flags & WF_SHATTER)
			{
				OlTrace t = {};
				t.panes = 1;
				t.pane[0] = { i, int(w) };
				ol_break_panes(t);
			}
			if (hypotf(a.x - at.x, a.z - at.z) <= walls && hypotf(b.x - at.x, b.z - at.z) <= walls) { ol_inf_wall_event(i, int(w), EV_EXPLOSION); }
		}
	}
}

void ol_things_load(void)
{
	ol_things_free();
	s_seed = 1;
	s_floor_hurt = s_shriek = s_grunt = 0;
	s_top_y = ol_player.y;
	s_was_on_ground = true;
	s_prop_sounds.clear();
	{
		OlText t("SOUNDS.LST");
		while (t.line())
		{
			const char* n = t.str(0);
			if (t.count < 3 || *n < '0' || *n > '9') { continue; }
			const size_t at = size_t(atoi(n));
			if (at < 64) { if (s_prop_sounds.size() <= at) { s_prop_sounds.resize(at + 1); } s_prop_sounds[at] = t.str(2); }
		}
	}
	for (const std::string& s : s_prop_sounds) { ol_sound_load(s.c_str(), true); }
	for (const char* s : { "powerup", "armor1", "armor3", "hit", "jadie", "shriek1", "splat", "land", "landlite", "shattr1", "ricochet", "explode", "fuse" }) { ol_sound_load(s, true); }
	std::vector<OlObject*> gone;
	std::vector<OlItem*> seen;
	for (OlObject* o : ol_level.objects)
	{
		OlItem* i = o->item;
		const std::string type = ol_upper(i->str("TYPE"));
		if (std::find(seen.begin(), seen.end(), i) == seen.end())
		{
			seen.push_back(i);
			preload(i);
			if (*i->str("DROP_ITEM") && !same(i->str("DROP_ITEM"), "null")) { preload(ol_item(i->str("DROP_ITEM"))); }
		}
		if (o == ol_level.player) { continue; }
		if (is_pickup(i)) { add_pickup(o); continue; }
		if (is(i, "GEN_NEW") && (type == "AMB_SOUND" || type == "POINT_SOUND"))
		{
			Generator g = { { o->x, o->y, o->z }, o->sector, ol_upper(i->str("GENERATE")), i->real("FREQ", 5), 0, 1, type == "POINT_SOUND", i->real("MAX_PLAYER_DIST", 200) };
			g.wait = g.every < 0 ? ol_random(0.2f, std::max(0.3f, -g.every)) : ol_random(3, 60 / std::max(0.1f, g.every));
			if (g.wav == "FIRE.WAV") { g.volume = 0.25f; }  // by ear, OutlawsVR
			bool twice = false;
			for (const Generator& k : s_generators) { twice |= !g.point && !k.point && k.wav == g.wav; }
			if (!twice && !g.wav.empty()) { ol_sound_load(g.wav.c_str()); s_generators.push_back(g); }
			continue;
		}
		if (ol_enemy_is(i) || !i->sprite || i->sprite->chors.empty()) { continue; }
		// Scenery. A height below 0 hangs from its place.
		const float radius = i->real("RADIUS", 0), height = i->real("HEIGHT", 0);
		if (type == "SHOOT" || type == "NUDGE")
		{
			s_props.push_back({ o, radius ? fabsf(radius) : 1, height ? fabsf(height) : 2, height < 0, type == "SHOOT", 0, false });
		}
		// Who bumps into it: not certain. A radius below 0 (a bottle) is no hindrance here.
		if (radius > 0 && height > 1.5f) { o->radius = radius; o->height = height; }
	}
	ol_enemies_load();
}

void ol_things_free(void)
{
	s_pickups.clear();
	s_props.clear();
	s_generators.clear();
	s_effects.clear();
	s_sticks.clear();
	ol_enemies_free();
}

void ol_drop(const char* item, OlPoint at, int sector)
{
	OlItem* i = ol_item(item);
	if (!i->sprite || !is_pickup(i)) { return; }
	add_pickup(ol_object_new(i, sector, at.x, at.y, at.z, 0));
}

// It leaves the hand 35 degrees above the look, as PDYNAM.ITM says.
void ol_throw_stick(OlPoint from, float yaw, float pitch, bool lit, float speed, bool by_enemy)
{
	const OlItem* stick = ol_item_keep("PDYNAM");
	const int sector = ol_sector_at(from.x, from.y, from.z);
	if (sector < 0) { return; }
	const OlPoint d = ol_direction(yaw, std::min(80.f, pitch + (by_enemy ? 0 : stick->real("THROW_PITCH", 35))));
	OlObject* o = ol_object_new(ol_item_keep("GDYNAM"), sector, from.x, from.y - 0.5f, from.z, yaw);
	s_sticks.push_back({ o, lit ? stick->real("LIFE", 4500) / 1000 : -1, true, by_enemy, d.x * speed, d.y * speed, d.z * speed });
	if (lit) { ol_sound_at("fuse", from); }
}

namespace {

// How it falls and bounces is our own: not certain.
void stick_flies(Stick& s, float seconds)
{
	OlObject& o = *s.object;
	s.vy += ol_level.s[o.sector].gravity * seconds;
	const float speed = sqrtf(s.vx * s.vx + s.vy * s.vy + s.vz * s.vz), way = speed * seconds;
	if (way < 1e-4f) { return; }
	const OlTrace t = ol_trace({ o.x, o.y + 0.1f, o.z }, o.sector, { s.vx / speed, s.vy / speed, s.vz / speed }, way + 0.3f, true);
	const float go = std::max(0.f, t.kind == OlTrace::OPEN ? way : t.t - 0.3f);
	o.x += s.vx / speed * go;
	o.y += s.vy / speed * go;
	o.z += s.vz / speed * go;
	if (t.sector >= 0 && t.sector != o.sector && t.kind == OlTrace::OPEN) { const int at = ol_sector_at(o.x, o.y + 0.2f, o.z); if (at >= 0) { ol_object_move(&o, at); } }
	if (t.kind == OlTrace::WALL)
	{
		const OlSector& in = ol_level.s[t.sector];
		const OlVertex a = in.v[in.w[t.wall].v1], b = in.v[in.w[t.wall].v2];
		const float len = std::max(0.01f, hypotf(b.x - a.x, b.z - a.z)), nx = (b.z - a.z) / len, nz = -(b.x - a.x) / len;
		const float into = s.vx * nx + s.vz * nz;
		s.vx = (s.vx - 2 * into * nx) * 0.4f;
		s.vz = (s.vz - 2 * into * nz) * 0.4f;
	}
	else if (t.kind == OlTrace::FLOOR)
	{
		s.vx *= 0.5f;
		s.vz *= 0.5f;
		s.vy = -s.vy * 0.35f;
		if (fabsf(s.vy) < 6)
		{
			s.flies = false;
			o.y = ol_level.s[o.sector].floor.at(o.x, o.z);
		}
	}
	else if (t.kind != OlTrace::OPEN) { s.vy = -fabsf(s.vy) * 0.3f; }
}

}  // namespace

bool ol_things_use(void)
{
	const OlPoint eye = ol_player_eye(), dir = ol_direction(ol_player.yaw, ol_player.pitch);
	for (Prop& p : s_props)
	{
		if (p.by_shot) { continue; }
		const float at = ol_line_in_body(eye, dir, p.object->x, p.object->y, p.object->z, p.radius, p.height);
		if (at >= 0 && at <= 6) { react(p); return true; }
	}
	return false;
}

void ol_things_tick(float seconds)
{
	OlMe& me = ol_me;
	s_grunt -= seconds;
	me.message_left = std::max(0.f, me.message_left - seconds);
	me.red = std::max(0.f, me.red - seconds * 1.5f);
	me.gold_flash = std::max(0.f, me.gold_flash - seconds * 4);
	me.badge = std::max(0.f, me.badge - seconds);
	if (me.dead) { me.dead_for += seconds; }
	for (OlObject* o : ol_level.objects) { o->time += seconds; }
	ol_sound_ear(ol_player_eye(), ol_player.yaw);
	generators(seconds);
	if (!me.dead) { dangers(seconds); }

	for (size_t i = 0; i < s_props.size(); i++)
	{
		if (!s_props[i].active || !prop_tick(s_props[i])) { continue; }
		ol_object_delete(s_props[i].object);
		s_props.erase(s_props.begin() + i--);
	}
	for (size_t i = 0; i < s_effects.size(); i++)
	{
		OlObject* o = s_effects[i].object;
		if (o->time < o->item->sprite->chors[0].seconds()) { continue; }
		ol_object_delete(o);
		s_effects.erase(s_effects.begin() + i--);
	}
	for (size_t i = 0; i < s_sticks.size(); i++)
	{
		Stick& s = s_sticks[i];
		OlObject* o = s.object;
		if (s.flies) { stick_flies(s, seconds); }
		if (s.left < 0)
		{
			// Not lit: once it lies still it can be picked up again.
			if (s.flies) { continue; }
			s_sticks.erase(s_sticks.begin() + i--);
			add_pickup(o);
			continue;
		}
		if ((s.left -= seconds) > 0) { continue; }
		const bool by_enemy = s.by_enemy;
		s_sticks.erase(s_sticks.begin() + i);
		const OlPoint at = { o->x, o->y, o->z };
		const int sector = o->sector;
		ol_object_delete(o);
		ol_explode(at, sector, by_enemy, nullptr);
		break;  // the list may have changed
	}
	if (me.dead) { return; }
	const float x = ol_player.x, z = ol_player.z, feet = ol_player.y;
	for (size_t i = 0; i < s_pickups.size(); i++)
	{
		Pickup& p = s_pickups[i];
		const OlObject& o = *p.object;
		const float dx = o.x - x, dz = o.z - z;
		const bool touch = dx * dx + dz * dz <= NEAR_THING * NEAR_THING && o.y >= feet - 1 && o.y <= feet + ol_player.height + 1;
		if (!touch) { p.wait_clear = false; continue; }
		if (p.wait_clear) { continue; }
		if (!pick_up(p.object)) { p.wait_clear = true; continue; }
		ol_object_delete(p.object);
		s_pickups.erase(s_pickups.begin() + i--);
	}
}

void ol_effects_free(void)
{
	for (Effect& e : s_effects) { ol_object_delete(e.object); }
	s_effects.clear();
}

static void object_state(OlState& s, OlObject*& o)
{
	int at = s.loading ? 0 : ol_object_index(o);
	s.io(at);
	o = s.in(at, ol_level.objects.size()) ? ol_level.objects[at] : nullptr;
}

void ol_me_state(OlState& s, OlMe& me, std::vector<OlCarried>& pockets)
{
	s.io(me.health, me.armour, me.badge, me.dead, me.dead_for, me.gold, me.kills, me.secrets, me.lamp);
	if (s.loading) { me.message.clear(); me.message_left = me.red = me.gold_flash = 0; me.immortal = false; }
	const size_t n = s.count(pockets.size(), 200);
	if (s.loading) { pockets.assign(n, { "", 0 }); }
	for (OlCarried& c : pockets) { s.io(c.item); s.io(c.count); }
}

void ol_things_state(OlState& s)
{
	s.io(s_seed, s_floor_hurt, s_shriek, s_grunt, s_top_y, s_was_on_ground);
	const size_t pickups = s.count(s_pickups.size()), props = s.count(s_props.size()), sticks = s.count(s_sticks.size());
	if (!s.same(s_generators.size())) { return; }
	if (s.loading) { s_pickups.assign(pickups, {}); s_props.assign(props, {}); s_sticks.assign(sticks, {}); }
	for (Pickup& p : s_pickups) { object_state(s, p.object); s.io(p.wait_clear); }
	for (Prop& p : s_props) { object_state(s, p.object); s.io(p.radius, p.height, p.hangs, p.by_shot, p.next_step, p.active); }
	for (Stick& p : s_sticks) { object_state(s, p.object); s.io(p.left, p.flies, p.by_enemy, p.vx, p.vy, p.vz); }
	for (Generator& g : s_generators) { s.io(g.wait); }
	if (!s.ok && s.loading) { s_pickups.clear(); s_props.clear(); s_sticks.clear(); }
}
