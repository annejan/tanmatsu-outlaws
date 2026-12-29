// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The body is a circle. Every tick it asks which sectors it touches, going
// through each opening that it fits; the other walls push it out. The numbers
// are those of the game's DEFAULT.PHY and WATER.PHY; the run speed and what
// friction does on a slope are from OutlawsVR (OutlawsPlayer.cpp).
#include "ol_move.h"
#include "ol_inf.h"
#include "ol_level.h"

#include <algorithm>
#include <math.h>

OlBody ol_player;

namespace {

const float RAD = 3.14159265f / 180;
const float WALK = 30, RUN = 45, SWIM = 15, ACCEL = 200, DECEL = 80, JUMP = 20, STEP = 3, STEP_SPEED = 25;
const float WATER_ACCEL = 100, WATER_DECEL = 20, REACH = 6, HAND = 3.5f;
const float HEIGHT = 5.8f, EYE = 5.2f, LOW = 2.5f, LOW_EYE = 2.2f, CROUCH_SPEED = 14;
const int MAX_TOUCHED = 48;

struct Touched { int sector; float x, z; };  // the nearest point of the opening that led there
Touched s_touched[MAX_TOUCHED];
int s_touched_n;

// Whose body the functions below are for.
struct Who { float radius, step; const OlObject* self; bool fenced; } s_who;
void for_player(void) { s_who = { ol_player.radius, STEP, ol_level.player, false }; }

// What is really under and over a point: open water has no bottom at its surface.
float floor_at(int sector, float x, float z)
{
	for (int guard = 0; guard < 8; guard++)
	{
		const int below = ol_level.s[sector].below();
		if (below < 0) { break; }
		sector = below;
	}
	return ol_level.s[sector].floor.at(x, z);
}
float ceiling_at(int sector, float x, float z)
{
	for (int guard = 0; guard < 8; guard++)
	{
		const int above = ol_level.s[sector].above();
		if (above < 0) { break; }
		sector = above;
	}
	const OlSector& s = ol_level.s[sector];
	return (s.flags & SF_SKY) ? 1e6f : s.ceil.at(x, z);
}

// Can the body go through this wall at this point? The sector behind it, or -1.
int way(const OlWall& w, float x, float z, float feet, float height)
{
	if (w.flags & (WF_NO_PASS | WF_SHATTER | (s_who.fenced ? uint32_t(WF_FENCE) : 0u))) { return -1; }
	for (int next : { w.adjoin, w.dadjoin })
	{
		if (next < 0) { continue; }
		const float f = floor_at(next, x, z), c = ceiling_at(next, x, z);
		if (f <= feet + s_who.step && c - std::max(f, feet) >= height - 0.01f) { return next; }
	}
	return -1;
}

// Which sectors the circle touches; walls in the way push it (when `push`).
// The deepest that a wall stands in it.
float gather(float& x, float& z, float feet, float height, int sector, bool push)
{
	float deepest = 0;
	s_touched[0] = { sector, x, z };
	s_touched_n = 1;
	const float r = s_who.radius;
	for (int i = 0; i < s_touched_n; i++)
	{
		const OlSector& s = ol_level.s[s_touched[i].sector];
		// What stands in the sector: round it. Only the way towards it is shut,
		// so nobody is ever stuck in it.
		for (const OlObject* o : s.objects)
		{
			if (o->radius <= 0 || o->hidden || o == s_who.self || o->y > feet + height || o->y + o->height < feet + 1.5f) { continue; }
			const float dx = x - o->x, dz = z - o->z, d = hypotf(dx, dz), room = r + o->radius;
			if (d >= room || d < 1e-3f || !push) { continue; }
			x = o->x + dx / d * room;
			z = o->z + dz / d * room;
		}
		if (x < s.min_x - r || x > s.max_x + r || z < s.min_z - r || z > s.max_z + r) { continue; }
		for (const OlWall& w : s.w)
		{
			const OlVertex &a = s.v[w.v1], &b = s.v[w.v2];
			const float ex = b.x - a.x, ez = b.z - a.z, len2 = ex * ex + ez * ez;
			const float t = len2 > 0 ? std::clamp(((x - a.x) * ex + (z - a.z) * ez) / len2, 0.f, 1.f) : 0;
			const float px = a.x + ex * t, pz = a.z + ez * t, dx = x - px, dz = z - pz, d2 = dx * dx + dz * dz;
			if (d2 >= r * r) { continue; }
			const int next = way(w, px, pz, feet, height);
			if (next >= 0)
			{
				bool seen = false;
				for (int k = 0; k < s_touched_n; k++) { seen |= s_touched[k].sector == next; }
				if (!seen && s_touched_n < MAX_TOUCHED) { s_touched[s_touched_n++] = { next, px, pz }; }
				continue;
			}
			const float d = sqrtf(d2);
			deepest = std::max(deepest, r - d);
			if (!push) { continue; }
			if (d > 1e-4f) { x = px + dx / d * r; z = pz + dz / d * r; }
			else
			{
				const float len = sqrtf(len2), side = s.clockwise ? 1 : -1;
				x += ez / len * side * r;
				z -= ex / len * side * r;
			}
		}
	}
	return deepest;
}

// The highest floor under the circle that a step reaches, and the lowest ceiling.
void support(float x, float z, float feet, float* floor, float* ceiling)
{
	*floor = -1e6f;
	*ceiling = 1e6f;
	for (int i = 0; i < s_touched_n; i++)
	{
		const Touched& t = s_touched[i];
		const bool own = i == 0 || ol_level.s[t.sector].has(x, z);
		const float px = own ? x : t.x, pz = own ? z : t.z;
		const float f = floor_at(t.sector, px, pz), c = ceiling_at(t.sector, px, pz);
		if (f <= feet + s_who.step + 0.01f || i == 0) { *floor = std::max(*floor, f); }
		if (c > feet) { *ceiling = std::min(*ceiling, c); }
	}
}

// The sector of the feet among those touched.
int follow(float x, float z, float feet, int from)
{
	int best = -1;
	float best_floor = -1e9f;
	for (int i = 0; i < s_touched_n; i++)
	{
		const OlSector& s = ol_level.s[s_touched[i].sector];
		if (!s.has(x, z)) { continue; }
		const float f = s.floor.at(x, z);
		if (f <= feet + s_who.step + 0.01f && f > best_floor) { best = s_touched[i].sector; best_floor = f; }
	}
	if (best < 0) { best = ol_level.s[from].has(x, z) ? from : ol_sector_at(x, feet + s_who.step, z); }
	return best < 0 ? from : best;
}

// Through the surface of water, or up a shaft of sectors that lie on each other.
int layer(int sector, float x, float z, float y)
{
	for (int guard = 0; guard < 8; guard++)
	{
		const OlSector& s = ol_level.s[sector];
		if (y < s.floor.at(x, z) - 0.01f && s.below() >= 0) { sector = s.below(); }
		else if (y > s.ceil.at(x, z) + 0.01f && s.above() >= 0) { sector = s.above(); }
		else { break; }
	}
	return sector;
}

// Has the body less room for its height there than it needs and than it has here?
bool low_ceiling(float x, float z)
{
	const OlBody& p = ol_player;
	float floor, ceiling, px = p.x, pz = p.z;
	gather(x, z, p.y, p.height, p.sector, false);
	support(x, z, p.y, &floor, &ceiling);
	const float there = ceiling - std::max(floor, p.on_ground ? floor : p.y);
	if (there >= p.height - 0.05f) { return false; }
	gather(px, pz, p.y, p.height, p.sector, false);
	support(px, pz, p.y, &floor, &ceiling);
	return there < ceiling - std::max(floor, p.on_ground ? floor : p.y) - 0.001f;
}

float toward(float v, float to, float by) { return v < to ? std::min(to, v + by) : std::max(to, v - by); }

}  // namespace

void ol_move_eye(float* x, float* y, float* z, int* sector)
{
	const OlBody& p = ol_player;
	*x = p.x;
	*z = p.z;
	*y = std::min(p.y + p.eye + p.step_left, ceiling_at(p.sector, p.x, p.z) - 0.3f);
	*sector = layer(p.sector, p.x, p.z, *y);
}

void ol_move_start(void)
{
	OlBody& p = ol_player;
	p = OlBody();
	p.radius = 1.3f;
	p.height = HEIGHT;
	p.eye = EYE;
	p.sector = 0;
	if (!ol_level.player) { return; }
	const OlObject& o = *ol_level.player;
	p.x = o.x; p.y = o.y; p.z = o.z;
	p.yaw = o.yaw;
	p.sector = o.sector >= 0 ? o.sector : 0;
}

bool ol_move_blocked(bool push)
{
	for_player();
	float x = ol_player.x, z = ol_player.z, f, c;
	if (push)
	{
		for (int k = 0; k < 6 && gather(x, z, ol_player.y, ol_player.height, ol_player.sector, true) > 0.001f; k++) { }
	}
	if (gather(x, z, ol_player.y, ol_player.height, ol_player.sector, false) > 0.15f) { return true; }
	support(x, z, ol_player.y, &f, &c);
	if (c - f < ol_player.height - 0.1f) { return true; }
	if (push && (x != ol_player.x || z != ol_player.z))
	{
		ol_player.x = x;
		ol_player.z = z;
		if (ol_level.player) { ol_level.player->x = x; ol_level.player->z = z; }
	}
	return false;
}

void ol_move_tick(const OlInput& in, float seconds)
{
	OlBody& p = ol_player;
	OlObject* o = ol_level.player;
	for_player();
	// A lift or a wagon may have moved the player's object.
	if (o) { p.x = o->x; p.y = o->y; p.z = o->z; p.yaw = o->yaw; }
	const float old_x = p.x, old_z = p.z;
	const int old_sector = p.sector;
	const OlSector& s = ol_level.s[p.sector];
	const bool swims = s.flags & SF_WATER;
	const float grip = std::clamp(s.friction, 0.f, 1.f);

	// Down at once, up when there is room.
	if (in.crouch && !swims) { p.crouched = true; }
	else if (p.crouched)
	{
		float x = p.x, z = p.z, f, c;
		const bool walls = gather(x, z, p.y, HEIGHT, p.sector, false) > 0.05f;
		support(x, z, p.y, &f, &c);
		p.crouched = walls || c - p.y < HEIGHT;
	}
	p.height = p.crouched ? LOW : HEIGHT;
	p.eye = toward(p.eye, p.crouched ? LOW_EYE : EYE, 12 * seconds);

	// What the player wants, on the plan.
	float fx = sinf(p.yaw * RAD), fz = cosf(p.yaw * RAD);
	float wx = fx * in.forward + fz * in.side, wz = fz * in.forward - fx * in.side;
	const float want = hypotf(wx, wz), top = swims ? SWIM : p.crouched ? CROUCH_SPEED : in.run ? RUN : WALK;
	if (want > 1) { wx /= want; wz /= want; }
	const float ability = swims ? 1 : p.on_ground ? std::max(grip, 0.05f) : 0.2f;
	if (want > 0.01f)
	{
		// Only as far as the top speed: what is faster (a slide) stays.
		const float accel = (swims ? WATER_ACCEL : ACCEL) * ability * seconds;
		const float dx = wx * top - p.vx, dz = wz * top - p.vz, d = hypotf(dx, dz);
		if (d > 1e-4f) { p.vx += dx / d * std::min(d, accel); p.vz += dz / d * std::min(d, accel); }
	}
	else if (p.on_ground || swims)
	{
		const float v = hypotf(p.vx, p.vz), by = swims ? WATER_DECEL * seconds : DECEL * grip * seconds;
		const float k = v > by ? (v - by) / v : 0;
		p.vx *= k;
		p.vz *= k;
	}
	if (p.on_ground && !swims && grip < 1 && !(s.flags & SF_NO_SLIP))
	{
		p.vx += s.floor.a * s.gravity * (1 - grip) * seconds;
		p.vz += s.floor.b * s.gravity * (1 - grip) * seconds;
	}
	if (swims)
	{
		const float up = in.jump ? SWIM : in.crouch ? -SWIM : in.forward * sinf(p.pitch * RAD) * SWIM;
		p.vy = toward(p.vy, up + s.gravity * 0.1f, 50 * seconds);
	}
	else if (p.on_ground && in.jump) { p.vy = JUMP; p.on_ground = false; }
	else { p.vy += s.gravity * seconds; }

	// The ground of a moving floor and the current of a river carry.
	const bool carried = p.on_ground || (swims && !(s.flags & SF_VEL_FLOOR_ONLY));
	const float mx = (p.vx + (carried ? s.vel_x : 0)) * seconds, mz = (p.vz + (carried ? s.vel_z : 0)) * seconds;
	const int steps = std::clamp(int(hypotf(mx, mz) / (p.radius * 0.5f)) + 1, 1, 16);
	float floor = 0, ceiling = 0;
	for (int i = 0; i < steps; i++)
	{
		const float want_x = p.x + mx / steps, want_z = p.z + mz / steps;
		float x = want_x, z = want_z;
		for (int k = 0; k < 4 && gather(x, z, p.y, p.height, p.sector, true) > 0.001f; k++) { }
		if (gather(x, z, p.y, p.height, p.sector, false) > p.radius * 0.5f) { break; }  // a corner too tight: stay
		// Under a sloped ceiling that comes down there is no wall to stop at.
		if (low_ceiling(x, z)) { x = p.x; if (low_ceiling(x, z)) { x = want_x; z = p.z; if (low_ceiling(x, z)) { break; } } }
		p.x = x;
		p.z = z;
		p.sector = follow(x, z, p.y, p.sector);
		// What a wall took is gone from the speed too.
		if (steps == 1 || i == steps - 1)
		{
			const float bx = x - want_x, bz = z - want_z, b = hypotf(bx, bz);
			if (b > 1e-3f)
			{
				const float into = std::min(0.f, (p.vx * bx + p.vz * bz) / b);
				p.vx -= into * bx / b;
				p.vz -= into * bz / b;
			}
		}
		// Up a stair as it goes.
		gather(x, z, p.y, p.height, p.sector, false);
		support(p.x, p.z, p.y, &floor, &ceiling);
		if ((p.on_ground || swims) && floor > p.y) { p.step_left -= floor - p.y; p.y = floor; }
	}
	{
		float x = p.x, z = p.z;
		gather(x, z, p.y, p.height, p.sector, false);
		support(p.x, p.z, p.y, &floor, &ceiling);
	}
	const bool was_on = p.on_ground;
	if (was_on && !swims && p.vy <= 0 && p.y - floor <= STEP)
	{
		p.step_left += p.y - floor;
		p.y = floor;
	}
	else { p.y += p.vy * seconds; }
	if (p.y + p.height > ceiling) { p.y = std::max(floor, ceiling - p.height); p.vy = std::min(p.vy, 0.f); }
	p.on_ground = p.y <= floor + 0.001f;
	if (p.on_ground) { p.y = floor; p.vy = 0; }
	p.step_left = toward(std::clamp(p.step_left, -STEP, STEP), 0, STEP_SPEED * seconds);
	p.sector = layer(p.sector, p.x, p.z, p.y + 0.1f);

	if (o)
	{
		o->x = p.x; o->y = p.y; o->z = p.z; o->yaw = p.yaw;
		ol_object_move(o, p.sector);
	}
	const int now = p.sector;
	ol_inf_crossed(old_x, old_z, p.x, p.z);
	if (now != old_sector) { ol_inf_sector_event(old_sector, EV_LEAVE); ol_inf_sector_event(now, EV_ENTER); }
	if (p.on_ground && !was_on) { ol_inf_sector_event(now, EV_LAND); }
}

float ol_walk(OlWalker& w, float dx, float dz, float max_drop)
{
	s_who = { w.radius, w.step, w.self, true };
	const float way = hypotf(dx, dz), from_x = w.x, from_z = w.z;
	const int steps = std::clamp(int(way / (w.radius * 0.5f)) + 1, 1, 16);
	for (int i = 0; i < steps; i++)
	{
		float x = w.x + dx / steps, z = w.z + dz / steps, floor, ceiling;
		for (int k = 0; k < 3 && gather(x, z, w.y, w.height, w.sector, true) > 0.001f; k++) { }
		if (gather(x, z, w.y, w.height, w.sector, false) > w.radius * 0.5f) { break; }
		support(x, z, w.y, &floor, &ceiling);
		const int sector = follow(x, z, w.y, w.sector);
		if (ceiling - floor < w.height - 0.1f || floor < w.y - max_drop) { break; }
		if ((ol_level.s[sector].flags & SF_WATER) && !(ol_level.s[w.sector].flags & SF_WATER)) { break; }
		w.x = x;
		w.z = z;
		w.sector = sector;
		if (w.on_ground && floor > w.y) { w.y = floor; }
	}
	return way > 1e-4f ? hypotf(w.x - from_x, w.z - from_z) / way : 1;
}

void ol_fall(OlWalker& w, float seconds)
{
	s_who = { w.radius, w.step, w.self, true };
	float x = w.x, z = w.z, floor, ceiling;
	gather(x, z, w.y, w.height, w.sector, false);
	support(w.x, w.z, w.y, &floor, &ceiling);
	if (w.on_ground && w.vy <= 0 && w.y - floor <= 1) { w.y = floor; w.vy = 0; }
	else
	{
		w.vy += ol_level.s[w.sector].gravity * seconds;
		w.y += w.vy * seconds;
		w.on_ground = w.y <= floor;
		if (w.on_ground) { w.y = floor; w.vy = 0; }
	}
	w.sector = layer(w.sector, w.x, w.z, w.y + 0.1f);
}

bool ol_move_use(void)
{
	// Along the look, from sector to sector, to the first thing that answers.
	const OlBody& p = ol_player;
	const float dx = sinf(p.yaw * RAD), dz = cosf(p.yaw * RAD), slope = tanf(std::clamp(p.pitch, -70.f, 70.f) * RAD);
	int sector = p.sector;
	float at = 0;
	for (int guard = 0; guard < 16; guard++)
	{
		const OlSector& s = ol_level.s[sector];
		int hit = -1;
		float t_hit = REACH;
		for (size_t i = 0; i < s.w.size(); i++)
		{
			const OlVertex &a = s.v[s.w[i].v1], &b = s.v[s.w[i].v2];
			const float ex = b.x - a.x, ez = b.z - a.z, det = dx * ez - dz * ex;
			// Only a wall that is left, not the one that was come in by.
			if ((det > 0) == s.clockwise || fabsf(det) < 1e-6f) { continue; }
			const float ax = a.x - p.x, az = a.z - p.z;
			const float t = (ax * ez - az * ex) / det, u = (ax * dz - az * dx) / det;
			if (u < 0 || u > 1 || t < at - 0.01f || t >= t_hit) { continue; }
			t_hit = t;
			hit = int(i);
		}
		if (hit < 0) { break; }
		const OlWall& w = s.w[hit];
		if (ol_inf_wall_event(sector, hit, EV_NUDGE_FRONT)) { return true; }
		// The hand, not the eye, goes through the opening. Where there is none
		// for it (a door leaf), all that is behind the wall is pushed.
		const float x = p.x + dx * t_hit, z = p.z + dz * t_hit, y = p.y + HAND + slope * t_hit;
		const int behind[2] = { w.adjoin, w.dadjoin }, other[2] = { w.mirror, w.dmirror };
		int next = -1;
		for (int k = 0; k < 2 && next < 0; k++)
		{
			if (behind[k] >= 0 && y >= ol_level.s[behind[k]].floor.at(x, z) && y <= ol_level.s[behind[k]].ceil.at(x, z)) { next = behind[k]; }
		}
		for (int k = 0; k < 2; k++)
		{
			if (behind[k] < 0 || (next >= 0 && behind[k] != next)) { continue; }
			const bool wall = other[k] >= 0 && other[k] < int(ol_level.s[behind[k]].w.size());
			if (wall && ol_inf_wall_event(behind[k], other[k], EV_NUDGE_BACK)) { return true; }
			if (ol_inf_sector_event(behind[k], EV_NUDGE_BACK)) { return true; }
		}
		if (next < 0) { break; }
		sector = next;
		at = t_hit;
	}
	return ol_inf_sector_event(p.sector, EV_NUDGE_FRONT);
}
