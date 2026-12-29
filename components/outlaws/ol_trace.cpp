// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_trace.h"
#include "ol_level.h"

#include <algorithm>
#include <math.h>

static bool stops(const OlWall& w, bool shot)
{
	if (!(w.flags & WF_MID) || w.mid.tex < 0) { return false; }
	const OlTexture& t = ol_textures[w.mid.tex];
	if (t.placeholder || t.image < 0) { return false; }
	if (shot) { return !(w.flags & WF_SHOTS_PASS); }
	return !ol_images[t.image].holes && !ol_images[t.image].shades;
}

OlTrace ol_trace(OlPoint from, int sector, OlPoint d, float range, bool shot)
{
	OlTrace r = {};
	r.water = -1;
	r.wall = -1;
	r.sector = sector;
	r.t = range;
	float at = 0;
	for (int guard = 0; guard < 200 && r.sector >= 0; guard++)
	{
		const OlSector& s = ol_level.s[r.sector];
		// The wall where it leaves the sector.
		int wall = -1;
		float t_wall = 1e9f;
		for (size_t i = 0; i < s.w.size(); i++)
		{
			const OlVertex &a = s.v[s.w[i].v1], &b = s.v[s.w[i].v2];
			const float ex = b.x - a.x, ez = b.z - a.z, det = d.x * ez - d.z * ex;
			if ((det > 0) == s.clockwise || fabsf(det) < 1e-7f) { continue; }
			const float ax = a.x - from.x, az = a.z - from.z;
			const float t = (ax * ez - az * ex) / det, u = (ax * d.z - az * d.x) / det;
			if (u < -1e-5f || u > 1.00001f || t < at - 0.01f || t >= t_wall) { continue; }
			t_wall = t;
			wall = int(i);
		}
		// The floor or the ceiling, if that comes first.
		float t_plane = 1e9f;
		bool is_floor = false;
		for (const OlPlane* p : { &s.floor, &s.ceil })
		{
			const bool down = p == &s.floor;
			const float over = from.y - p->at(from.x, from.z), rate = d.y - p->a * d.x - p->b * d.z;
			if (down ? rate >= -1e-7f : rate <= 1e-7f) { continue; }
			const float t = std::max(at, -over / rate);
			if (t < t_plane) { t_plane = t; is_floor = down; }
		}
		const float t = std::min(t_wall, t_plane);
		if (t >= range || (wall < 0 && t_plane > 1e8f)) { r.kind = OlTrace::OPEN; r.t = range; break; }
		at = r.t = t;
		if (t_plane <= t_wall)
		{
			const int next = is_floor ? s.below() : s.above();
			if (next >= 0)
			{
				if (((s.flags ^ ol_level.s[next].flags) & SF_WATER) && r.water < 0) { r.water = t; }
				r.sector = next;
				continue;
			}
			r.kind = (s.flags & (is_floor ? SF_SKY_FLOOR : SF_SKY)) ? OlTrace::SKY : is_floor ? OlTrace::FLOOR : OlTrace::CEILING;
			break;
		}
		const OlWall& w = s.w[wall];
		const float x = from.x + d.x * t, y = from.y + d.y * t, z = from.z + d.z * t;
		int next = -1;
		for (int k : { w.adjoin, w.dadjoin })
		{
			if (k < 0 || next >= 0) { continue; }
			const OlSector& o = ol_level.s[k];
			if (y >= o.floor.at(x, z) && (y <= o.ceil.at(x, z) || (o.flags & SF_SKY && s.flags & SF_SKY))) { next = k; }
		}
		if (next >= 0 && shot && (w.flags & WF_SHATTER))
		{
			if (r.panes < 4) { r.pane[r.panes++] = { r.sector, wall }; }
		}
		else if (next >= 0 && stops(w, shot)) { next = -1; }
		if (next < 0) { r.kind = OlTrace::WALL; r.wall = wall; break; }
		r.sector = next;
	}
	r.at = { from.x + d.x * r.t, from.y + d.y * r.t, from.z + d.z * r.t };
	return r;
}

bool ol_sees(OlPoint a, int sector, OlPoint b)
{
	OlPoint d = { b.x - a.x, b.y - a.y, b.z - a.z };
	const float far = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
	if (far < 0.01f) { return true; }
	d = { d.x / far, d.y / far, d.z / far };
	return ol_trace(a, sector, d, far, false).kind == OlTrace::OPEN;
}

OlPoint ol_direction(float yaw, float pitch)
{
	const float r = 3.14159265f / 180, c = cosf(pitch * r);
	return { sinf(yaw * r) * c, sinf(pitch * r), cosf(yaw * r) * c };
}
