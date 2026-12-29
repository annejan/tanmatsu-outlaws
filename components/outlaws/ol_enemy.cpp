// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// How they watch, decide, walk and shoot is from OutlawsVR (OutlawsEnemy.cpp),
// which found the states, the table and most numbers in the original program.
#include "ol_enemy.h"
#include "ol_files.h"
#include "ol_level.h"
#include "ol_move.h"
#include "ol_sound.h"
#include "ol_state.h"
#include "ol_things.h"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <strings.h>
#include <vector>

namespace {

const float TURN_RATE = 270, PI = 3.14159265f;

// What one kind of them is like: the ITM file over the game's defaults.
struct Kind
{
	const OlItem* item;
	float height, radius, health, walk, run, fov, fov_dist, los, shoot_wait, taunt_wait, confidence, calm;
	float move_error, weapon_error, panic_error, max_step, max_drop, damage, spread, range;
	int aggression, mode, pellets;
	int watch, walks, runs, duck, shoot, hit, chest_die, leg_die, walk_shoot, run_shoot;
	std::string shot, hurt, die, drop;
	std::vector<std::string> sees, seeks, alert;   // what they shout
	bool boss, ends, stays, armed, thrower;
};

enum State { WATCH, FACE, GO, DUCK, SHOOT, HIT, DEAD };
const char* const STATES[] = { "watch", "face", "go", "duck", "shoot", "hit", "dead" };

struct Enemy
{
	OlObject* o;
	OlWalker body;
	const Kind* kind;
	State state = WATCH, after = FACE;
	float health, confidence = 7, panic = 0;
	float look = 0, wait = 0, shoot = 0, taunt = 0, unseen = 100, seen_for = 0, stuck = 0, limit = 0;
	OlPoint target = {};       // where the player was seen last
	float goal_x = 0, goal_z = 0, last_yaw = 0;
	bool sees = false, sees_legs = false, runs = false, dropped = false, drops_later = false, moving_shot = false;
	float floor = 0;           // of its sector at the last tick
	uint8_t rest = 0;          // ticks since it felt for the floor
	int cursor = 0, bursts = 0, hits_taken = 0, shots = 0, hits = 0;
};

std::vector<Kind*> s_kinds;
std::vector<Enemy> s_enemies;
bool s_boss_down;
float s_talk;       // until somebody may shout again

// Easy, middle and hard: factors for the ITM's numbers.
struct Scale { float speed, wait, health, confidence, damage, error, aggression; };
const Scale SCALES[3] = { { 0.8f, 2, 1, 0.3f, 0.8f, 2, 0.3f }, { 1, 2, 0.75f, 1, 2.5f, 0.75f, 0.75f }, { 1.4f, 1.5f, 1, 1.6f, 4, 1, 1.3f } };
int hardness(void) { return ol_level.difficulty == 0x10000000u ? 0 : ol_level.difficulty == 0x80000000u ? 2 : 1; }

// What to do next, by confidence (down) and aggressiveness (across).
enum { COVER = 1, ADVANCE = 2, RETREAT = 4 };
const uint8_t DECIDE[8][8] = {
	{ 4, 4, 4, 4, 4, 4, 1, 1 }, { 4, 4, 4, 4, 4, 1, 1, 1 }, { 4, 4, 4, 4, 1, 1, 1, 2 }, { 4, 4, 4, 1, 1, 1, 2, 2 },
	{ 4, 4, 1, 1, 1, 2, 2, 2 }, { 4, 1, 1, 1, 2, 2, 2, 2 }, { 1, 1, 1, 2, 2, 2, 2, 2 }, { 1, 1, 2, 2, 2, 2, 2, 2 },
};

const char* const BOSSES[] = { "SANCHEZ_NEW", "TWOFEATHERS_NEW", "BLOODEYE_NEW", "BOB_NEW", "BUCKSHOT_NEW", "DRDEATH_NEW", "DYNAMITE_NEW",
	"FARMER_NEW", "MARY_NEW", "SIMMS_NEW", "SLIM_NEW" };
const char* const ENDS_LEVEL[] = { "SANCHEZ_NEW", "TWOFEATHERS_NEW", "BOB_NEW", "DRDEATH_NEW", "FARMER_NEW", "SIMMS_NEW", "SLIM_NEW" };
template <size_t N> bool among(const std::string& f, const char* const (&list)[N])
{
	for (const char* n : list) { if (f == n) { return true; } }
	return false;
}
bool is_boss(const std::string& f) { return among(f, BOSSES) || (f.size() > 6 && !f.compare(0, 2, "SH") && !f.compare(f.size() - 4, 4, "_NEW")); }

std::vector<std::string> list_of(const char* text)
{
	std::vector<std::string> out;
	for (const char* p = text; *p;)
	{
		const char* end = strchr(p, ',');
		const size_t n = end ? size_t(end - p) : strlen(p);
		if (n) { out.push_back(ol_upper(std::string(p, n).c_str())); }
		p += n + (end ? 1 : 0);
	}
	return out;
}

const Kind* kind_of(const OlItem* i)
{
	for (const Kind* k : s_kinds) { if (k->item == i) { return k; } }
	const Scale& hard = SCALES[hardness()];
	const bool boss = is_boss(i->func), crowd = i->func == "CHICKEN_NEW" || i->func == "CIVILIAN_NEW";
	Kind* k = new Kind;
	k->item = i;
	k->boss = boss;
	k->ends = among(i->func, ENDS_LEVEL) || !strcasecmp(i->str("BOSS"), "TRUE");
	k->stays = i->func == "SLIM_NEW" || i->func == "DRDEATH_NEW" || i->func == "BOB_NEW";
	k->armed = !crowd;
	k->height = i->real("HEIGHT", 6);
	k->radius = i->real("RADIUS", 1);
	k->health = i->real("HEALTH", boss ? 6 : 2) * (boss ? 1 : hard.health);
	k->aggression = i->num("AGGRESSIVENESS", i->num("AGRESSIVENESS", 4));
	k->mode = i->num("BASE_MODE", 0);
	k->walk = i->real("WALK_SPEED", 8) * hard.speed;
	k->run = i->real("RUN_SPEED", 12) * hard.speed;
	k->fov = i->real("FOV", boss ? 179 : 145);
	k->fov_dist = i->real("FOV_DIST", 300);
	k->los = i->real("LOS_TIMER_TIME", 0.25f);
	k->shoot_wait = i->real("SHOOT_TIMER_TIME", 2) * hard.wait;
	k->taunt_wait = i->real("TAUNT_TIMER_TIME", boss ? 15 : 25);
	k->confidence = i->real("CONFIDENCE", 0.75f) * hard.confidence;
	k->calm = i->real("PANIC_RATE", 2);
	k->move_error = i->real("MOVE_INACCURACY", boss ? 5 : 20) * hard.error;
	k->weapon_error = i->real("WEAPON_INACCURACY", boss ? 1 : 4) * hard.error;
	k->panic_error = i->real("PANIC_INACCURACY", 7) * hard.error;
	k->max_step = i->real("MAX_STEP", 3);
	k->max_drop = i->real("MAX_DROP", 15);
	k->damage = i->real("DAMAGE", 1) * hard.damage;
	k->pellets = std::max(1, i->num("SHOT_MULTIPLES", 1));
	k->aggression = std::clamp(int(k->aggression * hard.aggression + 0.5f), 0, 7);
	k->watch = i->num("WATCH_CHOR", 0);
	k->walks = i->num("WALK_CHOR", 1);
	k->runs = i->num("RUN_CHOR", 2);
	k->duck = i->num("DUCK_CHOR", 3);
	k->shoot = i->num("SHOOT_CHOR", 10);
	k->hit = i->num("HIT_CHOR", 20);
	k->chest_die = i->num("CHEST_DIE_CHOR", 21);
	k->leg_die = i->num("LEG_DIE_CHOR", 22);
	k->walk_shoot = i->num("WALK_SHOOT_CHOR", 31);
	k->run_shoot = i->num("RUN_SHOOT_CHOR", 32);
	auto text = [&](const char* key, const char* otherwise) { const char* t = i->str(key); return ol_upper(*t ? t : otherwise); };
	k->shot = text("SHOOT_SOUND", "enmyshot");
	k->hurt = text("HIT_SOUND", "bgy1hit");
	k->die = text("DIE_SOUND", "bgy1die");
	k->drop = crowd ? "" : text("DROP_ITEM", "");
	if (k->drop == "NULL") { k->drop.clear(); }
	k->sees = list_of(i->str("LOS_TAUNTS"));
	k->seeks = list_of(i->str("NO_LOS_TAUNTS"));
	k->alert = list_of(i->str("ALERT_TAUNTS"));
	k->thrower = *i->str("THROW_ITEM") != 0;
	// The spread and the reach are those of the weapon that it carries.
	const std::string weapon = text("WEAPON", "");
	const OlItem* w = ol_item(weapon == "SHOTGUN" ? "bgsgun" : weapon == "FIST" ? "bgfist" : !weapon.compare(0, 6, "WEAPON") && ol_item_known(weapon.c_str()) ? weapon.c_str() : "ipistol");
	k->spread = w->real("SPREAD_1", 0);
	k->range = w->real("EFFRANGE_1", 120);
	for (const std::string* s : { &k->shot, &k->hurt, &k->die }) { ol_sound_load(s->c_str()); }
	s_kinds.push_back(k);
	return k;
}

void show(Enemy& e, int chor, bool once)
{
	const OlSprite* s = e.o->item->sprite;
	if (!s || chor < 0 || chor >= int(s->chors.size())) { return; }
	if (e.o->chor == chor && !once && !e.o->once) { return; }
	e.o->chor = chor;
	e.o->time = 0;
	e.o->once = once;
	e.cursor = 0;
}

float seconds_of(const Enemy& e) { return e.o->item->sprite->chors[e.o->chor].seconds(); }
OlPoint middle(const Enemy& e, float part) { return { e.o->x, e.o->y + e.kind->height * part, e.o->z }; }
float turn_between(float from, float to) { float d = fmodf(to - from, 360); return d > 180 ? d - 360 : d < -180 ? d + 360 : d; }
float yaw_to(const Enemy& e, float x, float z) { return atan2f(x - e.o->x, z - e.o->z) * 180 / PI; }
float away(const Enemy& e) { return hypotf(ol_player.x - e.o->x, ol_player.z - e.o->z); }
void meters(Enemy& e, float confidence, float panic)
{
	e.confidence = std::clamp(e.confidence + confidence, 0.f, 7.f);
	e.panic = std::clamp(e.panic + panic, 0.f, 7.f);
}

void shout(const Enemy& e, const std::vector<std::string>& lines)
{
	if (lines.empty() || s_talk > 0 || away(e) > 200) { return; }
	ol_sound_taunt(lines[ol_random_int(int(lines.size()))].c_str(), middle(e, 0.9f));
	s_talk = 2.5f;
}

float shoot_time(const Enemy& e)
{
	const float t = e.kind->shoot_wait;
	if (e.kind->mode == 1) { return std::max(0.5f, 4 * (t + ol_random(0, 2.047f)) - 4.096f); }
	return std::max(0.2f, t + ol_random(-1, 1));
}

void look(Enemy& e)
{
	const Kind& k = *e.kind;
	const OlPoint eye = middle(e, 0.9f), feet = { ol_player.x, ol_player.y + 0.3f, ol_player.z }, head = ol_player_eye();
	const float dx = fabsf(ol_player.x - e.o->x), dy = fabsf(ol_player.y - e.o->y), dz = fabsf(ol_player.z - e.o->z);
	const float most = std::max({ dx, dy, dz }), least = std::min({ dx, dy, dz }), d = most + (dx + dy + dz - most - least) / 2;
	e.look = std::min(5.f, k.los * std::max(1.f, floorf(d / 25)));
	bool can = false, legs = false;
	if (!ol_me.dead)
	{
		float reach = k.fov_dist * std::min(1.2f, ol_player.height / 6.5f);
		const float light = float(std::min(31, ol_level.s[ol_player.sector].ambient));
		reach *= std::min(1.2f, light / 23) * (light < 10 ? 0.8f : 1.f);
		const float turned = fabsf(turn_between(e.o->yaw, yaw_to(e, ol_player.x, ol_player.z)));
		const bool in_front = e.unseen < 10 && e.state != WATCH ? true : turned < k.fov;
		if (e.state == WATCH) { reach *= std::max(0.2f, 1 - turned / 180); }
		if (d < reach && in_front)
		{
			legs = ol_sees(eye, e.o->sector, feet);
			can = ol_sees(eye, e.o->sector, head) || (!legs && ol_sees(eye, e.o->sector, { ol_player.x, ol_player.y + ol_player.height * 0.6f, ol_player.z }));
		}
	}
	if (can)
	{
		if (e.unseen > 1.5f && e.state != WATCH) { e.shoot = std::min(e.shoot, ol_random(0.2f, 1)); }
		e.unseen = 0;
		e.target = { ol_player.x, ol_player.y, ol_player.z };
	}
	e.sees = can;
	e.sees_legs = legs;
}

void state(Enemy& e, State s)
{
	e.state = s;
	e.stuck = 0;
	e.moving_shot = false;
	switch (s)
	{
	case FACE: e.wait = 1; show(e, e.kind->watch, false); break;
	case DUCK: e.wait = std::max(1.f, 7.904f + ol_random(0, 8.191f) - e.kind->aggression); show(e, e.kind->duck, false); break;
	default: break;
	}
}

void wake(Enemy& e, bool tell)
{
	if (e.state != WATCH) { return; }
	e.target = { ol_player.x, ol_player.y, ol_player.z };
	e.unseen = 0;
	e.shoot = ol_random(0, 1.523f);
	state(e, FACE);
	shout(e, e.kind->alert);
	if (!tell) { return; }
	for (Enemy& o : s_enemies)
	{
		if (&o != &e && o.state == WATCH && o.kind->mode == 0 && !o.kind->boss && hypotf(o.o->x - e.o->x, o.o->z - e.o->z) < 50) { wake(o, false); }
	}
}

// Is the way there open, and is there a floor that it may stand on?
bool can_go(const Enemy& e, float x, float z)
{
	const OlPoint from = middle(e, 0.6f);
	const float dx = x - from.x, dz = z - from.z, d = hypotf(dx, dz);
	if (d < 0.5f) { return false; }
	const OlTrace t = ol_trace(from, e.o->sector, { dx / d, 0, dz / d }, d + e.kind->radius, false);
	if (t.kind != OlTrace::OPEN || t.sector < 0) { return false; }
	const float f = ol_level.s[t.sector].floor.at(x, z);
	return f > e.o->y - e.kind->max_drop && f < e.o->y + 6 && !(ol_level.s[t.sector].flags & (SF_WATER | SF_KILLS | SF_FLOOR_KILLS));
}

bool go(Enemy& e, float x, float z)
{
	e.goal_x = x;
	e.goal_z = z;
	e.limit = 8;
	state(e, GO);
	e.runs = hypotf(x - e.o->x, z - e.o->z) > 10;
	show(e, e.runs ? e.kind->runs : e.kind->walks, false);
	return true;
}

bool advance(Enemy& e)
{
	const float base = yaw_to(e, e.target.x, e.target.z);
	for (int i = 0; i < 10; i++)
	{
		const float far = ol_random(5, 15), wide = 20 + 15.f * i;
		const OlPoint d = ol_direction(base + ol_random(-wide, wide), 0);
		if (can_go(e, e.o->x + d.x * far, e.o->z + d.z * far)) { return go(e, e.o->x + d.x * far, e.o->z + d.z * far); }
	}
	return false;
}
bool retreat(Enemy& e)
{
	if (away(e) > 50) { return false; }
	const float base = yaw_to(e, e.target.x, e.target.z) + 180;
	for (int i = 0; i < 10; i++)
	{
		const float far = ol_random(5, 25), wide = 20 + 15.f * i;
		const OlPoint d = ol_direction(base + ol_random(-wide, wide), 0);
		if (can_go(e, e.o->x + d.x * far, e.o->z + d.z * far)) { return go(e, e.o->x + d.x * far, e.o->z + d.z * far); }
	}
	return false;
}
bool cover(Enemy& e)
{
	const OlPoint eye = ol_player_eye();
	for (int i = 0; i < 12; i++)  // the original tries 36 at once
	{
		const float far = ol_random(5, 25);
		const OlPoint d = ol_direction(ol_random(0, 360), 0);
		const float x = e.o->x + d.x * far, z = e.o->z + d.z * far;
		if (can_go(e, x, z) && !ol_sees(eye, ol_player.sector, { x, e.o->y + e.kind->height * 0.7f, z })) { return go(e, x, z); }
	}
	return retreat(e);
}

void decide(Enemy& e)
{
	const Kind& k = *e.kind;
	if (k.stays || k.mode == 1) { state(e, FACE); return; }
	if (e.sees && !e.sees_legs && k.armed && ol_random_int(2)) { state(e, DUCK); return; }
	const int what = k.boss ? int(ADVANCE) : !k.armed ? int(RETREAT) : DECIDE[std::clamp(int(e.confidence), 0, 7)][k.aggression];
	const bool goes = what == ADVANCE ? advance(e) : what == COVER ? cover(e) : retreat(e);
	if (!goes) { state(e, FACE); }
}

void fire(Enemy& e)
{
	const Kind& k = *e.kind;
	const OlPoint gun = middle(e, 0.75f);
	e.shots++;
	if (k.thrower)
	{
		const float d = away(e), speed = std::clamp(d * 1.6f, 15.f, k.item->real("THROW_VELOCITY", 60));
		ol_throw_stick(gun, yaw_to(e, e.target.x, e.target.z), 25, true, speed, true);
		return;
	}
	const float dx = e.target.x - gun.x, dz = e.target.z - gun.z, dy = ol_player.y + ol_player.height * 0.75f - gun.y;
	const float yaw = atan2f(dx, dz) * 180 / PI, pitch = atan2f(dy, hypotf(dx, dz)) * 180 / PI;
	const float turned = std::min(45.f, fabsf(turn_between(e.last_yaw, yaw)));
	const float off = turned / 45 * k.move_error, afraid = e.panic / 7 * k.panic_error;
	const float shot_yaw = yaw + ol_random(-off, off) + ol_random(-k.weapon_error, k.weapon_error) + ol_random(-afraid, afraid);
	const float shot_pitch = pitch + ol_random(-k.weapon_error, k.weapon_error) + ol_random(-afraid, afraid);
	e.last_yaw = e.o->yaw = yaw;
	ol_sound_at(k.shot.c_str(), gun);
	bool any = false;
	for (int i = 0; i < k.pellets; i++)
	{
		const OlPoint d = ol_direction(shot_yaw + (i ? ol_random(-k.spread, k.spread) : 0), shot_pitch + (i ? ol_random(-k.spread, k.spread) : 0));
		const OlTrace t = ol_trace(gun, e.o->sector, d, k.range, true);
		ol_break_panes(t);
		const float at = ol_line_in_body(gun, d, ol_player.x, ol_player.y, ol_player.z, ol_player.radius, ol_player.height);
		if (at < 0 || at > t.t) { continue; }
		// How far beside the middle it went through.
		const float beside = fabsf((ol_player.x - gun.x) * d.z - (ol_player.z - gun.z) * d.x) / std::max(0.1f, hypotf(d.x, d.z)) / ol_player.radius;
		const float high = (gun.y + d.y * at - ol_player.y) / ol_player.height;
		ol_hurt(k.damage, beside < 1 / 3.f ? (high > 0.5f ? 1.5f : 1) : beside < 2 / 3.f ? 1 : 0.5f, false);
		any = true;
	}
	if (!any) { return; }
	e.hits++;
	meters(e, 4, -3);
	for (Enemy& o : s_enemies) { if (&o != &e && o.state != DEAD && hypotf(o.o->x - e.o->x, o.o->z - e.o->z) < 50) { meters(o, 2, 2); } }
}

void shoot(Enemy& e, bool on_the_move)
{
	const Kind& k = *e.kind;
	e.after = on_the_move ? GO : e.state == DUCK ? DUCK : FACE;
	e.moving_shot = on_the_move;
	e.state = SHOOT;
	e.shoot = shoot_time(e);
	e.bursts = k.mode == 1 ? 0 : std::min(ol_random_int(4), ol_random_int(4));
	show(e, on_the_move ? (e.runs ? k.run_shoot : k.walk_shoot) : k.shoot, true);
}

void die(Enemy& e, bool legs)
{
	e.state = DEAD;
	e.o->radius = 0;
	show(e, legs ? e.kind->leg_die : e.kind->chest_die, true);
	ol_sound_at(e.kind->die.c_str(), middle(e, 0.7f));
	e.drops_later = !e.kind->drop.empty();
	ol_me.kills++;
	s_boss_down |= e.kind->ends;
}

void hurt(Enemy& e, float damage, bool legs)
{
	if (e.state == DEAD) { return; }
	const bool slept = e.state == WATCH;
	e.health -= damage;
	e.target = { ol_player.x, ol_player.y, ol_player.z };
	e.unseen = std::min(e.unseen, 1.f);
	if (e.health <= 0) { die(e, legs); }
	else
	{
		ol_sound_at(e.kind->hurt.c_str(), middle(e, 0.7f));
		meters(e, -3, 3);
		e.after = ++e.hits_taken % 5 == 0 ? GO : FACE;
		e.state = HIT;
		show(e, e.kind->hit, true);
		if (e.kind->aggression >= 4) { e.shoot = 0; }  // it fires back at once
	}
	if (slept) { for (Enemy& o : s_enemies) { if (o.state == WATCH && o.kind->mode == 0 && hypotf(o.o->x - e.o->x, o.o->z - e.o->z) < 50) { wake(o, false); } } }
}

void turn_to(Enemy& e, float yaw, float seconds)
{
	const float d = turn_between(e.o->yaw, yaw), most = TURN_RATE * seconds;
	e.o->yaw = fmodf(e.o->yaw + std::clamp(d, -most, most) + 720, 360);
}

void tick(Enemy& e, float seconds)
{
	const Kind& k = *e.kind;
	OlObject& o = *e.o;
	// To feel for the floor costs more than all else: one that stands does it
	// eight times less often, unless its floor moves.
	const float floor = ol_level.s[o.sector].floor.y;
	if (e.state == GO || e.moving_shot || !e.body.on_ground || floor != e.floor || ++e.rest >= 8)
	{
		ol_fall(e.body, seconds);
		e.floor = floor;
		e.rest = 0;
	}
	if (e.state == DEAD)
	{
		if (e.drops_later && o.time >= seconds_of(e)) { e.drops_later = false; ol_drop(k.drop.c_str(), { o.x, o.y, o.z }, o.sector); }
	}
	else
	{
		e.look -= seconds;
		e.unseen += seconds;
		e.seen_for = e.sees ? e.seen_for + seconds : 0;
		if (e.look <= 0) { look(e); }
		if (e.state != WATCH)
		{
			meters(e, k.confidence * seconds, -k.calm * seconds);
			e.shoot -= seconds;
			e.taunt -= seconds;
			if (e.taunt <= 0) { e.taunt = k.taunt_wait * ol_random(0.6f, 1.4f); shout(e, e.sees ? k.sees : k.seeks); }
		}
	}
	const float to_target = yaw_to(e, e.target.x, e.target.z);
	const bool may_shoot = k.armed && e.sees && e.shoot <= 0 && !ol_me.dead;
	OlChorStep step;
	while (o.item->sprite && ol_chor_step(o.item->sprite->chors[o.chor], o.time, e.cursor, step))
	{
		if (step.op == CHOR_EVENT && step.value == 1 && e.state == SHOOT) { fire(e); }
		if (step.op == CHOR_GONE) { o.hidden = true; }
	}
	switch (e.state)
	{
	case WATCH:
		if (e.sees && (k.mode != 2 || e.sees_legs) && (k.mode != 3 || away(e) < 15)) { wake(e, true); }
		break;
	case FACE:
		turn_to(e, to_target, seconds);
		if (may_shoot && fabsf(turn_between(o.yaw, to_target)) < 20) { shoot(e, false); break; }
		if ((e.wait -= seconds) <= 0) { decide(e); }
		break;
	case DUCK:
		turn_to(e, to_target, seconds);
		if (may_shoot) { shoot(e, false); break; }
		if ((e.wait -= seconds) <= 0) { decide(e); }
		break;
	case SHOOT:
		if (!e.moving_shot) { turn_to(e, to_target, seconds); }
		else { const OlPoint d = ol_direction(yaw_to(e, e.goal_x, e.goal_z), 0); const float way = (e.runs ? k.run : k.walk) * seconds; ol_walk(e.body, d.x * way, d.z * way, k.max_drop); }
		if (o.time < seconds_of(e) + (e.moving_shot ? 0.15f : 0)) { break; }
		if (e.bursts > 0 && e.sees) { e.bursts--; show(e, o.chor, true); break; }
		if (e.after == GO) { go(e, e.goal_x, e.goal_z); }
		else { state(e, e.after); }
		break;
	case HIT:
		if (o.time < std::max(0.3f, seconds_of(e))) { break; }
		if (e.after == GO) { decide(e); }
		else { state(e, FACE); }
		break;
	case GO:
	{
		const float dx = e.goal_x - o.x, dz = e.goal_z - o.z, far = hypotf(dx, dz);
		e.limit -= seconds;
		if (far < 1.7f || e.limit <= 0) { state(e, FACE); break; }
		turn_to(e, atan2f(dx, dz) * 180 / PI, seconds);
		const float way = std::min(far, (e.runs ? k.run : k.walk) * seconds);
		const float went = ol_walk(e.body, dx / far * way, dz / far * way, k.max_drop);
		e.stuck = went < 0.3f ? e.stuck + seconds : 0;
		if (e.stuck > 1.2f) { decide(e); break; }
		if (may_shoot)
		{
			const bool can = (e.runs ? k.run_shoot : k.walk_shoot) < int(o.item->sprite->chors.size()) && !k.thrower;
			if (can && ol_random_int(2) && fabsf(turn_between(o.yaw, to_target)) < 60) { shoot(e, true); }
			else { shoot(e, false); }
		}
		break;
	}
	case DEAD: break;
	}
	o.x = e.body.x;
	o.y = e.body.y;
	o.z = e.body.z;
	if (o.sector != e.body.sector) { ol_object_move(&o, e.body.sector); }
}

}  // namespace

bool ol_enemy_is(const OlItem* i) { return i->func == "BGY_NEW" || i->func == "CHICKEN_NEW" || i->func == "CIVILIAN_NEW" || is_boss(i->func); }

void ol_enemies_load(void)
{
	ol_enemies_free();
	for (OlObject* o : ol_level.objects)
	{
		if (!ol_enemy_is(o->item) || !o->item->sprite || o->item->sprite->chors.empty() || o->sector < 0) { continue; }
		if (!ol_level.s[o->sector].has(o->x, o->z))
		{
			const int sector = ol_sector_at(o->x, o->y + 1, o->z);
			if (sector < 0) { continue; }  // beside the map
			ol_object_move(o, sector);
		}
		const Kind* k = kind_of(o->item);
		if (k->radius <= 0) { continue; }  // only a voice
		// One named outlaw may have several places: here the first one counts.
		bool twice = false;
		if (k->boss) { for (const Enemy& e : s_enemies) { twice |= e.kind->item->func == o->item->func; } }
		if (twice) { o->hidden = true; continue; }
		Enemy e;
		e.o = o;
		e.kind = k;
		e.health = k->health;
		e.look = ol_random(0, k->los * 2);
		e.taunt = k->taunt_wait * ol_random(0.2f, 1);
		e.last_yaw = o->yaw;
		e.body = { o->x, o->y, o->z, 0, o->sector, k->radius, k->height, k->max_step, o, true };
		o->radius = k->radius;
		o->height = k->height;
		e.rest = uint8_t(s_enemies.size() & 7);
		s_enemies.push_back(e);
		show(s_enemies.back(), k->watch, false);
	}
}

void ol_enemies_free(void)
{
	s_enemies.clear();
	for (Kind* k : s_kinds) { delete k; }
	s_kinds.clear();
	s_boss_down = false;
	s_talk = 0;
}

void ol_enemies_tick(float seconds)
{
	s_talk = std::max(0.f, s_talk - seconds);
	for (Enemy& e : s_enemies) { tick(e, seconds); }
}

bool ol_enemy_hit(OlPoint from, OlPoint dir, float range, float damage, bool blow)
{
	Enemy* best = nullptr;
	float at = range;
	for (Enemy& e : s_enemies)
	{
		if (e.state == DEAD || e.o->hidden) { continue; }
		const float h = e.state == DUCK ? e.kind->height * 0.6f : e.kind->height;
		const float t = ol_line_in_body(from, dir, e.o->x, e.o->y, e.o->z, e.kind->radius, h);
		if (t >= 0 && t < at) { at = t; best = &e; }
	}
	if (!best) { return false; }
	Enemy& e = *best;
	const float beside = fabsf((e.o->x - from.x) * dir.z - (e.o->z - from.z) * dir.x) / std::max(0.1f, hypotf(dir.x, dir.z)) / e.kind->radius;
	const float high = (from.y + dir.y * at - e.o->y) / e.kind->height;
	float times = beside > 2 / 3.f ? 0.5f : beside < 1 / 3.f && high > 0.5f ? 2 : 1;
	if (e.state == DUCK) { times *= 0.5f; }
	if (at < 7 && !blow) { times *= 4; }
	hurt(e, damage * times, high < 0.5f);
	return true;
}

void ol_enemy_blast(OlPoint at, int sector, float radius, float damage, float times, const OlObject* spare)
{
	for (Enemy& e : s_enemies)
	{
		if (e.state == DEAD || e.o->hidden || e.o == spare) { continue; }
		const OlPoint m = middle(e, 0.5f);
		const float d = sqrtf((m.x - at.x) * (m.x - at.x) + (m.y - at.y) * (m.y - at.y) + (m.z - at.z) * (m.z - at.z));
		if (d >= radius || !ol_sees(at, sector, m)) { continue; }
		const float k = d <= radius * 0.25f ? 1 : (radius - d) / (0.75f * radius);
		hurt(e, e.kind->boss ? 3 : damage * k * k * times, false);
	}
}

void ol_enemy_noise(OlPoint at)
{
	const int chance = hardness() == 2 ? 14 : 26;
	for (Enemy& e : s_enemies)
	{
		if (e.state == DEAD || hypotf(e.o->x - at.x, e.o->z - at.z) > 150) { continue; }
		if (e.state == WATCH)
		{
			if (ol_random_int(256) < chance || ol_sees(middle(e, 0.9f), e.o->sector, at)) { wake(e, false); }
		}
		else if (e.sees) { meters(e, -1, 4); }
	}
}

OlEnemyCount ol_enemy_count(void)
{
	OlEnemyCount c = { int(s_enemies.size()), 0, 0, s_boss_down };
	for (const Enemy& e : s_enemies) { c.alive += e.state != DEAD; c.awake += e.state != DEAD && e.state != WATCH; }
	return c;
}

bool ol_enemy_info(int n, OlEnemyInfo* out)
{
	if (n < 0 || n >= int(s_enemies.size())) { return false; }
	const Enemy& e = s_enemies[n];
	*out = { e.o->item->name.c_str(), STATES[e.state], e.o->x, e.o->y, e.o->z, e.o->yaw, e.health, e.confidence, e.panic, e.o->sector, e.shots, e.hits };
	return true;
}

void ol_enemies_state(OlState& s)
{
	if (!s.same(s_enemies.size())) { return; }
	s.io(s_boss_down, s_talk);
	for (Enemy& e : s_enemies)
	{
		int object = ol_object_index(e.o);
		s.io(object);
		if (!s.in(object, ol_level.objects.size())) { return; }
		if (s.loading && ol_level.objects[object]->item != e.kind->item) { s.ok = false; return; }
		e.o = ol_level.objects[object];
		e.body.self = e.o;
		s.io(e.body.x, e.body.y, e.body.z, e.body.vy, e.body.sector, e.body.on_ground);
		s.io(e.state, e.after, e.health, e.confidence, e.panic, e.look, e.wait, e.shoot, e.taunt, e.unseen, e.seen_for, e.stuck, e.limit);
		s.io(e.target.x, e.target.y, e.target.z, e.goal_x, e.goal_z, e.last_yaw);
		s.io(e.sees, e.sees_legs, e.runs, e.dropped, e.drops_later, e.moving_shot, e.floor, e.rest);
		s.io(e.cursor, e.bursts, e.hits_taken, e.shots, e.hits);
		if (!s.in(e.body.sector, ol_level.s.size()) || !s.in(e.state, DEAD + 1) || !s.in(e.after, DEAD + 1)) { return; }
	}
}
