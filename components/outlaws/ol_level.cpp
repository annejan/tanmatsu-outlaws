// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The fields of the files and the rules for slopes and for how a texture lies
// on a floor are from OutlawsVR (OutlawsLevel.cpp).
#include "ol_level.h"
#include "ol_state.h"
#include "ol_files.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

OlLevel ol_level;
static std::vector<OlItem*> s_items;
static const float RAD = 3.14159265f / 180;

bool OlSector::has(float x, float z) const
{
	if (x < min_x || x > max_x || z < min_z || z > max_z) { return false; }
	bool in = false;
	for (const OlWall& l : w)
	{
		const OlVertex &a = v[l.v1], &b = v[l.v2];
		if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) { in = !in; }
	}
	return in;
}
int OlSector::below(void) const
{
	return vadjoin >= 0 && fabsf(floor.y - ol_level.s[vadjoin].ceil.y) < 0.01f ? vadjoin : -1;
}
int OlSector::above(void) const
{
	return vadjoin >= 0 && fabsf(ceil.y - ol_level.s[vadjoin].floor.y) < 0.01f ? vadjoin : -1;
}

void ol_bounds_update(int sector)
{
	OlSector& s = ol_level.s[sector];
	s.min_x = s.min_z = 1e9f;
	s.max_x = s.max_z = -1e9f;
	for (const OlVertex& p : s.v)
	{
		s.min_x = std::min(s.min_x, p.x); s.max_x = std::max(s.max_x, p.x);
		s.min_z = std::min(s.min_z, p.z); s.max_z = std::max(s.max_z, p.z);
	}
	float sum = 0;
	for (const OlWall& l : s.w) { sum += (s.v[l.v2].x - s.v[l.v1].x) * (s.v[l.v2].z + s.v[l.v1].z - 2 * s.min_z); }
	s.clockwise = sum > 0;
}

static void plane_update(const OlSector& s, OlPlane& p, bool floor)
{
	p.a = p.b = 0;
	p.c = p.y;
	const bool on = s.flags & (floor ? SF_SLOPED_FLOOR : SF_SLOPED_CEILING);
	const OlSector* ref = p.ref_sector >= 0 && p.ref_sector < int(ol_level.s.size()) ? &ol_level.s[p.ref_sector] : &s;
	float cs = 1, sn = 0, ox = 0, oz = 0, across = 1;
	p.sloped = false;
	if (on && p.ref_wall >= 0 && p.ref_wall < int(ref->w.size()))
	{
		const OlVertex a = ref->v[ref->w[p.ref_wall].v1], b = ref->v[ref->w[p.ref_wall].v2];
		const float len = hypotf(b.x - a.x, b.z - a.z);
		if (len > 1e-4f)
		{
			// The height falls with the distance from the hinge wall, into its sector.
			const float ex = (b.x - a.x) / len, ez = (b.z - a.z) / len, side = ref->clockwise ? 1 : -1;
			const float nx = -ez * side, nz = ex * side;
			const float angle = p.slope * (90.f / 4096) * RAD, t = tanf(angle);
			p.a = -t * nx;
			p.b = -t * nz;
			p.c = p.y + t * (nx * a.x + nz * a.z);
			p.sloped = true;
			// The texture is turned with the hinge and keeps its size up the slope.
			const int wall_angle = int(atan2f(b.x - a.x, b.z - a.z) / (360 * RAD) * 16384) & 0x3fff;
			const float turn = ((0x6000 - wall_angle) & 0x3fff) * (360 * RAD / 16384);
			cs = cosf(turn);
			sn = sinf(turn);
			ox = b.x - p.ox * sn + p.oy * cs;
			oz = b.z - p.ox * cs - p.oy * sn;
			across = std::max(0.05f, cosf(angle));
		}
	}
	if (!p.sloped)
	{
		cs = cosf(p.angle * RAD);
		sn = sinf(p.angle * RAD);
		ox = p.ox;
		oz = p.oy;
	}
	ox += p.scroll_x;
	oz += p.scroll_z;
	const float v = floor ? 8 : -8;
	p.ux = -8 * cs / across;
	p.uz = -8 * sn / across;
	p.vx = -v * sn;
	p.vz = v * cs;
	p.u0 = -(p.ux * ox + p.uz * oz);
	p.v0 = -(p.vx * ox + p.vz * oz);
}

void ol_planes_update(int sector)
{
	OlSector& s = ol_level.s[sector];
	plane_update(s, s.floor, true);
	plane_update(s, s.ceil, false);
}

int ol_sector_at(float x, float y, float z)
{
	int best = -1, lowest = -1;
	float best_y = -1e9f, low_y = 1e9f;
	for (size_t i = 0; i < ol_level.s.size(); i++)
	{
		const OlSector& s = ol_level.s[i];
		if (!s.has(x, z)) { continue; }
		const float f = s.floor.at(x, z);
		if (f <= y + 0.01f && f > best_y) { best = int(i); best_y = f; }
		if (f < low_y) { lowest = int(i); low_y = f; }
	}
	return best >= 0 ? best : lowest;
}

float OlItem::real(const char* key, float otherwise) const
{
	for (const auto& d : data) { if (d.first == key) { return strtof(d.second.c_str(), nullptr); } }
	return otherwise;
}

const char* OlItem::str(const char* key) const
{
	for (const auto& d : data) { if (d.first == key) { return d.second.c_str(); } }
	return "";
}

static std::string item_key(const char* name)
{
	std::string key = ol_upper(name);
	const size_t dot = key.rfind(".ITM");
	if (dot != std::string::npos) { key.resize(dot); }
	return key;
}

bool ol_item_known(const char* name) { return ol_file_exists((item_key(name) + ".ITM").c_str()); }

OlItem* ol_item_keep(const char* name)
{
	OlItem* i = ol_item(name);
	i->kept = true;
	if (i->sprite) { i->sprite->kept = true; }
	return i;
}

OlItem* ol_item_of(const char* nwx)
{
	const std::string key = ol_upper(nwx);
	for (OlItem* i : s_items) { if (i->name == key) { return i; } }
	OlItem* i = new OlItem;
	i->name = i->anim = key;
	i->kept = true;
	i->sprite = ol_sprite_load(nwx);
	if (i->sprite) { i->sprite->kept = true; }
	s_items.push_back(i);
	return i;
}

OlItem* ol_item(const char* name)
{
	const std::string key = item_key(name);
	for (OlItem* i : s_items) { if (i->name == key) { return i; } }
	OlItem* item = new OlItem;
	item->name = key;
	s_items.push_back(item);
	OlText text((key + ".ITM").c_str());
	while (text.line())
	{
		if (text.is(0, "FUNC")) { item->func = ol_upper(text.str(1)); }
		else if (text.is(0, "ANIM") && item->anim.empty()) { item->anim = ol_upper(text.str(1)); }
		else if (text.count >= 3 && (text.is(0, "FLOAT") || text.is(0, "INT") || text.is(0, "STR")))
		{
			std::string value = text.str(2);
			for (int i = 3; i < text.count; i++) { value += text.str(i); }  // a list with spaces after its commas
			item->data.push_back({ ol_upper(text.str(1)), value });
		}
	}
	// Tables, statues and stools have a picture of their name and no ITM file.
	if (!text.ok() && ol_file_exists((key + ".NWX").c_str())) { item->anim = key + ".NWX"; }
	if (item->anim.size() > 4 && !item->anim.compare(item->anim.size() - 4, 4, ".NWX")) { item->sprite = ol_sprite_load(item->anim.c_str()); }
	// The few 3D models, a stick of dynamite and a knife, are plain pictures of our own.
	else if (item->anim == "GDYNAM.3DO" || item->anim == "GKNIFE.3DO")
	{
		const bool stick = item->anim[1] == 'D';
		const int W = 22, H = 6;
		uint8_t px[W * H] = {};
		for (int x = 0; x < W; x++)
		{
			for (int y = 0; y < H; y++)
			{
				if (stick) { px[y * W + x] = x < 19 ? (y == 0 || y == H - 1 || x == 0 || x == 18 ? 60 : y < 3 ? 217 : 214) : y == 3 ? 126 : 0; }
				else if (y > 0 && y < 5) { px[y * W + x] = x < 8 ? (y == 1 ? 126 : 61) : x + y < 24 ? (y < 3 ? 30 : 26) : 0; }
			}
		}
		item->sprite = ol_sprite_make(item->anim.c_str(), W, H, px);
	}
	return item;
}

OlObject* ol_object_new(OlItem* item, int sector, float x, float y, float z, float yaw)
{
	OlObject* o = new OlObject;
	o->item = item;
	o->x = x; o->y = y; o->z = z; o->yaw = yaw;
	ol_object_move(o, sector);
	ol_level.objects.push_back(o);
	return o;
}

void ol_object_delete(OlObject* o)
{
	ol_object_move(o, -1);
	auto& list = ol_level.objects;
	list.erase(std::remove(list.begin(), list.end(), o), list.end());
	delete o;
}

void ol_object_move(OlObject* o, int sector)
{
	if (o->sector == sector) { return; }
	if (o->sector >= 0)
	{
		auto& list = ol_level.s[o->sector].objects;
		list.erase(std::remove(list.begin(), list.end(), o), list.end());
	}
	o->sector = sector;
	if (sector >= 0) { ol_level.s[sector].objects.push_back(o); }
}

static uint32_t hex(const char* text) { return uint32_t(strtoull(text, nullptr, 16)); }

static bool load_sectors(const std::string& name)
{
	OlText t((name + ".LVT").c_str());
	if (!t.ok()) { return false; }
	OlSector* s = nullptr;
	while (t.line())
	{
		if (t.is(0, "SECTOR"))
		{
			ol_level.s.emplace_back();
			s = &ol_level.s.back();
			s->id = hex(t.str(1));
		}
		else if (!s)
		{
			if (t.is(0, "PALETTE:")) { ol_level.palettes.push_back(t.str(1)); }
			else if (t.is(0, "CMAP:")) { ol_level.cmaps.push_back(t.str(1)); }
			else if (t.is(0, "MUSIC")) { ol_level.music = t.str(1); }
			else if (t.is(0, "PARALLAX")) { ol_level.parallax_x = t.real(1, 1024); ol_level.parallax_y = t.real(2, 1024); }
			else if (t.is(0, "TEXTURE:")) { ol_texture_load(t.str(1)); }
			else if (t.is(0, "SHADE:") && t.num(1) > 0 && t.num(1) < 16)
			{
				ol_level.shades[t.num(1)] = { uint8_t(t.num(2)), uint8_t(t.num(3)), uint8_t(t.num(4)), uint8_t(t.num(5)), *t.str(6) };
			}
		}
		else if (t.is(0, "NAME")) { s->name = ol_upper(t.str(1)); }
		else if (t.is(0, "AMBIENT")) { s->ambient = t.num(1, 31); }
		else if (t.is(0, "PALETTE")) { s->palette = t.num(1); }
		else if (t.is(0, "CMAP")) { s->cmap = t.num(1); }
		else if (t.is(0, "FRICTION")) { s->friction = t.real(1, 1); }
		else if (t.is(0, "GRAVITY")) { s->gravity = t.real(1, -60); }
		else if (t.is(0, "VELOCITY")) { s->vel_x = t.real(1); s->vel_y = t.real(2); s->vel_z = t.real(3); }
		else if (t.is(0, "VADJOIN")) { s->vadjoin = t.num(1, -1); }
		else if (t.is(0, "LAYER")) { s->layer = t.num(1); }
		else if (t.is(0, "FLAGS")) { s->flags = t.num(1); s->flags2 = t.num(2); }
		else if ((t.is(0, "FLOOR") || t.is(0, "CEILING")) && t.is(1, "Y"))
		{
			OlPlane& p = t.is(0, "FLOOR") ? s->floor : s->ceil;
			p.y = t.real(2); p.tex = t.num(3, -1); p.ox = t.real(4); p.oy = t.real(5); p.angle = t.real(6);
		}
		else if (t.is(0, "SLOPEDFLOOR") || t.is(0, "SLOPEDCEILING"))
		{
			OlPlane& p = t.is(0, "SLOPEDFLOOR") ? s->floor : s->ceil;
			p.ref_sector = t.num(1, -1); p.ref_wall = t.num(2, -1); p.slope = t.real(3);
		}
		else if (t.is(0, "X:")) { s->v.push_back({ t.real(1), t.real(3) }); }
		else if (t.is(0, "WALL:"))
		{
			OlWall w;
			int i;
			auto part = [&](const char* key, OlPart& p) {
				if ((i = t.find(key)) >= 0) { p = { t.num(i + 1, -1), t.real(i + 2), t.real(i + 3) }; }
			};
			auto field = [&](const char* key, int& out) { if ((i = t.find(key)) >= 0) { out = t.num(i + 1, -1); } };
			w.id = hex(t.str(1));
			field("V1:", w.v1);
			field("V2:", w.v2);
			part("MID:", w.mid);
			part("TOP:", w.top);
			part("BOT:", w.bot);
			part("OVERLAY:", w.sign);
			field("ADJOIN:", w.adjoin);
			field("MIRROR:", w.mirror);
			field("DADJOIN:", w.dadjoin);
			field("DMIRROR:", w.dmirror);
			field("LIGHT:", w.light);
			if ((i = t.find("FLAGS:")) >= 0) { w.flags = t.num(i + 1); w.flags2 = t.num(i + 2); }
			s->w.push_back(w);
		}
	}
	// Numbers out of range would be read outside their lists for ever after.
	const int sectors = int(ol_level.s.size()), textures = int(ol_textures.size());
	for (OlSector& c : ol_level.s)
	{
		const int nv = int(c.v.size());
		c.w.erase(std::remove_if(c.w.begin(), c.w.end(), [&](const OlWall& w) {
			return w.v1 < 0 || w.v2 < 0 || w.v1 >= nv || w.v2 >= nv; }), c.w.end());
		for (OlWall& w : c.w)
		{
			for (int* a : { &w.adjoin, &w.dadjoin }) { if (*a >= sectors) { *a = -1; } }
			for (OlPart* p : { &w.mid, &w.top, &w.bot, &w.sign }) { if (p->tex >= textures) { p->tex = -1; } }
		}
		if (c.vadjoin >= sectors) { c.vadjoin = -1; }
		for (OlPlane* p : { &c.floor, &c.ceil }) { if (p->tex >= textures) { p->tex = -1; } }
	}
	for (int i = 0; i < sectors; i++) { ol_bounds_update(i); }
	for (int i = 0; i < sectors; i++) { ol_planes_update(i); }
	return sectors > 0;
}

static void load_objects(const std::string& name, uint32_t difficulty)
{
	OlText t((name + ".OBT").c_str());
	while (t.line())
	{
		if (!t.is(0, "NAME:")) { continue; }
		OlObject* o = new OlObject;
		int i;
		auto real = [&](const char* key, float& out) { if ((i = t.find(key)) >= 0) { out = t.real(i + 1); } };
		o->item = ol_item(t.str(1));
		uint32_t sector = 0;
		if ((i = t.find("ID:")) >= 0) { o->id = hex(t.str(i + 1)); }
		if ((i = t.find("SECTOR:")) >= 0) { sector = hex(t.str(i + 1)); }
		real("X:", o->x); real("Y:", o->y); real("Z:", o->z);
		real("PCH:", o->pitch); real("YAW:", o->yaw);
		if ((i = t.find("FLAGS:")) >= 0) { o->flags = t.num(i + 1); o->flags2 = t.num(i + 2); }
		if (!o->on_difficulty(difficulty)) { delete o; continue; }
		int at = -1;
		for (size_t k = 0; k < ol_level.s.size(); k++) { if (ol_level.s[k].id == sector) { at = int(k); break; } }
		if (at < 0) { at = ol_sector_at(o->x, o->y, o->z); }
		ol_object_move(o, at);
		ol_level.objects.push_back(o);
		o->born = ++ol_level.born;
		// The makers left things beside the map (MINER has a start there): the
		// start is the last one inside its sector.
		if (o->item->name == "PLAYER")
		{
			const bool inside = at >= 0 && ol_level.s[at].has(o->x, o->z);
			if (!ol_level.player || inside) { ol_level.player = o; }
		}
	}
}

// For the savegames: do not change it, or every game is of another edition.
// What it takes is what a savegame's numbers point into. Not the files
// themselves: tools/pack.py may leave out their comments.
static uint32_t edition(void)
{
	uint32_t sum = 2166136261u;
	auto add = [&sum](const auto& value)
	{
		static_assert(sizeof value == 4, "the same on every machine");
		uint8_t bytes[4];
		memcpy(bytes, &value, 4);
		for (uint8_t b : bytes) { sum = (sum ^ b) * 16777619u; }
	};
	for (const OlSector& s : ol_level.s)
	{
		add(s.id);
		add(uint32_t(s.v.size()));
		for (const OlVertex& v : s.v) { add(v.x); add(v.z); }
		for (const OlWall& w : s.w) { add(w.id); add(w.v1); add(w.v2); add(w.adjoin); add(w.dadjoin); }
	}
	for (const OlObject* o : ol_level.objects) { add(o->id); add(o->born); }
	return sum;
}

bool ol_level_load(const char* name, uint32_t difficulty)
{
	ol_level_free();
	const std::string key = ol_upper(name);
	ol_level.name = key;
	ol_level.difficulty = difficulty;
	if (!load_sectors(key)) { return false; }
	load_objects(key, difficulty);
	ol_level.edition = edition();
	return true;
}

void ol_level_free(void)
{
	for (OlObject* o : ol_level.objects) { delete o; }
	size_t n = 0;
	for (OlItem* i : s_items) { if (i->kept) { s_items[n++] = i; } else { delete i; } }
	s_items.resize(n);
	ol_sprites_free(false);
	ol_textures_free();
	ol_level = OlLevel();
}

void ol_items_free(void)
{
	ol_level_free();
	for (OlItem* i : s_items) { delete i; }
	s_items.clear();
	ol_sprites_free(true);
}

// ---- For a savegame -----------------------------------------------------------

static void textures_state(OlState& s)
{
	// First those of the level, then the copies that walls got of their own.
	size_t plain = 0;
	while (plain < ol_textures.size() && !ol_textures[plain].own) { plain++; }
	if (!s.same(plain)) { return; }
	const size_t n = s.count(ol_textures.size());
	for (size_t i = 0; i < n; i++)
	{
		if (i >= plain)
		{
			int from = 0;
			if (!s.loading) { while (ol_textures[from].name != ol_textures[i].name) { from++; } }
			s.io(from);
			if (!s.in(from, plain)) { return; }
			if (s.loading) { const OlTexture copy = ol_textures[from]; ol_textures.push_back(copy); ol_textures[i].own = true; }
		}
		OlTexture& t = ol_textures[i];
		if (t.steps.empty()) { continue; }
		// Which step showed the picture: its number can be another one next time.
		int shown = -1;
		for (size_t k = 0; k < t.steps.size(); k++) { if (t.steps[k].op == OlAtxStep::TEXTURE && t.steps[k].image == t.image) { shown = int(k); break; } }
		s.io(shown, t.step, t.rate, t.wait, t.stopped);
		if (s.loading && shown >= 0 && s.in(shown, t.steps.size())) { t.image = t.steps[shown].image; }
	}
}

static void objects_state(OlState& s)
{
	const std::vector<OlObject*> fresh = ol_level.objects;
	std::vector<OlObject*> list, unused = fresh;
	if (!s.same(ol_level.born)) { return; }
	const size_t n = s.count(fresh.size());
	for (size_t i = 0; i < n && s.ok; i++)
	{
		OlObject none, *o = s.loading ? &none : fresh[i];
		std::string item = s.loading ? "" : o->item->name;
		bool kept = !s.loading && o->item->kept;
		int born = o->born, sector = o->sector;
		s.io(born, item, kept, sector);
		if (s.loading)
		{
			if (!s.ok || born < 0 || born > int(fresh.size()) || sector < -1 || sector >= int(ol_level.s.size())) { s.ok = false; break; }
			if (born)
			{
				o = unused[born - 1];
				unused[born - 1] = nullptr;
				if (!o) { s.ok = false; break; }
				if (o->item->name != item) { s.ok = false; list.push_back(o); break; }
			}
			else { o = new OlObject; o->item = kept ? ol_item_keep(item.c_str()) : ol_item(item.c_str()); }
			o->sector = sector;
			list.push_back(o);
		}
		s.io(o->x, o->y, o->z, o->yaw, o->pitch, o->flags, o->flags2, o->chor, o->time, o->hidden, o->once, o->radius, o->height);
		const OlSprite* p = o->item->sprite;
		if (s.loading && o->chor && (!p || !s.in(o->chor, p->chors.size()))) { s.ok = false; }
	}
	if (!s.loading) { return; }
	// Also after an error every object is in the list once: it is freed from there.
	if (!s.ok) { for (OlObject* o : unused) { if (o) { list.push_back(o); } } }
	else { for (OlObject* o : unused) { if (o == ol_level.player && o) { s.ok = false; list.push_back(o); } else { delete o; } } }
	ol_level.objects = list;
	for (OlSector& c : ol_level.s) { c.objects.clear(); }
	for (OlObject* o : list) { if (o->sector >= 0) { ol_level.s[o->sector].objects.push_back(o); } }
}

int ol_object_index(const OlObject* o)
{
	const auto& l = ol_level.objects;
	const auto at = std::find(l.begin(), l.end(), o);
	return at == l.end() ? -1 : int(at - l.begin());
}

void ol_level_state(OlState& s)
{
	textures_state(s);
	if (!s.same(ol_level.s.size())) { return; }
	for (OlSector& c : ol_level.s)
	{
		if (!s.same(c.v.size()) || !s.same(c.w.size())) { return; }
		s.io(c.ambient);
		for (OlPlane* p : { &c.floor, &c.ceil }) { s.io(p->y, p->slope, p->scroll_x, p->scroll_z); }
		for (OlVertex& v : c.v) { s.io(v.x, v.z); }
		for (OlWall& w : c.w)
		{
			s.io(w.flags);
			for (OlPart* p : { &w.mid, &w.top, &w.bot, &w.sign })
			{
				int16_t tex = int16_t(p->tex);
				s.io(tex);
				if (tex < 0) { if (s.loading) { p->tex = -1; } continue; }
				if (!s.in(tex, ol_textures.size())) { return; }
				p->tex = tex;
				s.io(p->x, p->y);
			}
		}
	}
	if (s.loading)
	{
		// All bounds first: a slope can hang on a wall of another sector.
		for (size_t i = 0; i < ol_level.s.size(); i++) { ol_bounds_update(int(i)); }
		for (size_t i = 0; i < ol_level.s.size(); i++) { ol_planes_update(int(i)); }
	}
	objects_state(s);
}
