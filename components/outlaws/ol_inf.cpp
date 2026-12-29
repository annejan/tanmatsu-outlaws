// SPDX-FileCopyrightText: 2026 Outlaws VR contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The rules (what each class, stop and message does, the default speeds, which
// events reach a trigger without a mask, the doors that have no script) are
// from OutlawsVR (OutlawsInf.cpp, OutlawsInfRuntime.cpp). Here they work on the
// level itself: heights and corners move in ol_level.
#include "ol_inf.h"
#include "ol_files.h"
#include "ol_level.h"
#include "ol_state.h"

#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

OlInfHost ol_inf_host;
OlInfStats ol_inf_stats;

namespace {

const float RAD = 3.14159265f / 180;

enum Kind : uint8_t { K_NONE, K_FLOOR, K_CEILING, K_BOTH, K_SLIDE, K_SPIN, K_LIGHT, K_SLOPE_FLOOR, K_SLOPE_CEILING, K_SCROLL_FLOOR, K_SCROLL_CEILING, K_SCROLL_WALL };
const char* const KIND_NAMES[] = { "?", "floor", "ceiling", "floor+ceiling", "slide", "spin", "light", "slope", "slope up", "scroll floor", "scroll ceiling", "scroll wall" };
enum MessageType : uint8_t { M_TRIGGER, M_NEXT, M_PREV, M_GOTO, M_ON, M_OFF, M_USER, M_END, M_SPAWN, M_DONE, M_MOVIE, M_OTHER };
enum Action : uint8_t { A_HOLD, A_WAIT, A_TERMINATE, A_COMPLETE };

struct Target { std::string name, id; };
struct Message { Target to; MessageType type = M_TRIGGER; int arg = 0; std::string text; };
struct Stop {
	float value = 0;
	bool relative = false;
	std::string sector;  // its floor is the height
	Action action = A_WAIT;
	float wait = 4;
	std::vector<Message> messages;
};
struct Client { Target to; Message message; bool has = false; };
// One CLASS of the file, elevator or trigger.
struct Class {
	bool trigger = false, one_shot = false, switches = false, carries = false;
	Kind kind = K_NONE;
	uint32_t mask = 0;
	bool whole = false;        // a door without a script: every wall moves, no flags are set
	bool has_mask = false, has_speed = false, has_center = false, master = true;
	float speed = 0, angle = 0, cx = 0, cz = 0;
	int start = 0, item = -1, item_flags = 0, item_not = -1;
	std::string sound[4];
	std::vector<std::string> slaves;
	std::vector<Stop> stops;
	std::vector<Client> clients;
	std::vector<Message> messages;
};
struct Corner { int sector, v; float x, z; };
struct Base { float floor, ceil, slope_floor, slope_ceil; int light; };
struct Elevator : Class {
	std::string name;
	std::vector<int> sectors;  // the first is the master
	std::vector<int> walls;    // K_SCROLL_WALL: only these of the master; empty: the flagged ones
	std::vector<Corner> corners;
	std::vector<Base> base;
	float at = 0, wait = 0, dir_x = 0, dir_z = 0;
	int stop = 0, goal = -1;
	unsigned started = 0;
	bool waiting = false, dead = false;
	int gate = -1;             // a scroll that runs only while this light is up
};
struct Trigger : Class { int sector = -1, wall = -1; bool armed = true; };

std::vector<Elevator> s_elevators;
std::vector<Trigger> s_triggers;
unsigned s_tick;
int s_depth;

float slope_units(float degrees) { return float(int(degrees * (16384.f / 360))); }

bool number(const char* s)
{
	if (*s == '-' || *s == '+') { s++; }
	bool digit = false;
	for (; *s; s++)
	{
		if (isdigit(uint8_t(*s))) { digit = true; }
		else if (*s != '.') { return false; }
	}
	return digit;
}

// NAME, NAME(#id) or !#id
Target target(const char* text)
{
	Target t;
	const std::string s = ol_upper(text);
	const size_t open = s.find('(');
	if (open != std::string::npos)
	{
		t.name = s.substr(0, open);
		t.id = s.substr(open + 1);
		if (!t.id.empty() && t.id.back() == ')') { t.id.pop_back(); }
		if (!t.id.empty() && t.id[0] == '#') { t.id.erase(0, 1); }
	}
	else if (!s.compare(0, 2, "!#")) { t.id = s.substr(2); }
	else { t.name = s; }
	return t;
}

uint32_t hex(const std::string& s) { return uint32_t(strtoull(s.c_str(), nullptr, 16)); }

void find_sectors(const Target& t, std::vector<int>& out)
{
	out.clear();
	if (t.name.empty() && t.id.empty()) { return; }
	for (int pass = 0; pass < 2 && out.empty(); pass++)
	{
		// An id can be that of a wall: then only the name counts.
		const bool by_id = !pass && !t.id.empty();
		if (pass && (t.name.empty() || t.id.empty())) { break; }
		for (size_t i = 0; i < ol_level.s.size(); i++)
		{
			const OlSector& s = ol_level.s[i];
			if ((!by_id || s.id == hex(t.id)) && (t.name.empty() || s.name == t.name)) { out.push_back(int(i)); }
		}
	}
}

int find_wall(const std::vector<int>& sectors, const std::string& id, int& sector)
{
	for (int s : sectors)
	{
		for (size_t w = 0; w < ol_level.s[s].w.size(); w++) { if (ol_level.s[s].w[w].id == hex(id)) { sector = s; return int(w); } }
	}
	// Without a # it can be the wall's place in the sector.
	if (!sectors.empty() && !id.empty() && isdigit(uint8_t(id[0])) && size_t(atoi(id.c_str())) < ol_level.s[sectors[0]].w.size())
	{
		sector = sectors[0];
		return atoi(id.c_str());
	}
	return -1;
}

// ---- the file ----

MessageType message_type(const char* text)
{
	static const struct { const char* name; MessageType type; } TYPES[] = {
		{ "NEXT_STOP", M_NEXT }, { "PREV_STOP", M_PREV }, { "GOTO_STOP", M_GOTO }, { "MASTER_ON", M_ON }, { "MASTER_OFF", M_OFF },
		{ "USER_MSG", M_USER }, { "END_LEVEL", M_END }, { "COMPLETE", M_END }, { "SPAWN_LEVEL", M_SPAWN }, { "M_TRIGGER", M_TRIGGER },
		{ "TRIGGER", M_TRIGGER }, { "DONE", M_DONE }, { "TRIGGER_MOVIE", M_MOVIE },
	};
	for (const auto& t : TYPES) { if (!strcasecmp(text, t.name)) { return t.type; } }
	return M_OTHER;
}

Class read_class(const char* what, const std::string& sub)
{
	static const struct { const char* name; Kind kind; float speed; } KINDS[] = {
		{ "MOVE_FLOOR", K_FLOOR, 8 }, { "BASIC", K_FLOOR, 8 }, { "INV", K_FLOOR, 8 }, { "DOOR", K_FLOOR, 8 }, { "MOVE_CEILING", K_CEILING, 8 },
		{ "MOVE_FC", K_BOTH, 8 }, { "MORPH_MOVE", K_SLIDE, 15 }, { "MORPH_SPIN", K_SPIN, 22.5f }, { "CHANGE_LIGHT", K_LIGHT, 32 },
		{ "SLOPE_FLOOR", K_SLOPE_FLOOR, 1024 }, { "SLOPE_CEILING", K_SLOPE_CEILING, 1024 }, { "SCROLL_FLOOR", K_SCROLL_FLOOR, 32 },
		{ "SCROLL_CEILING", K_SCROLL_CEILING, 32 }, { "SCROLL_WALL", K_SCROLL_WALL, 32 },
	};
	Class c;
	if (!strcasecmp(what, "TRIGGER"))
	{
		c.trigger = true;
		c.one_shot = sub == "SINGLE" || sub.find("SWITCH1") != std::string::npos;
		c.switches = c.one_shot || sub == "TOGGLE";
		return c;
	}
	std::string base = sub;
	if (!base.empty() && (base.back() == '1' || base.back() == '2')) { c.carries = base.back() == '2'; base.pop_back(); }
	for (const auto& k : KINDS) { if (base == k.name) { c.kind = k.kind; c.speed = k.speed; } }
	return c;
}

struct Item { bool line = false; Target where; std::string wall; std::vector<Class> classes; };

void read_file(const char* level, std::vector<Item>& items)
{
	size_t size;
	char* data = (char*)ol_file_load((std::string(level) + ".INF").c_str(), &size);
	if (!data) { return; }
	Class* c = nullptr;
	Action last_action = A_WAIT;
	float last_wait = 4;
	for (char *line = data, *next; line; line = next)
	{
		next = strchr(line, '\n');
		if (next) { *next++ = 0; }
		// A # starts a comment, but not in an id: #F491, (#A8B2), !#7A22
		for (char* p = line; *p; p++)
		{
			if (*p == '#' && (p == line || isspace(uint8_t(p[-1]))) && !isxdigit(uint8_t(p[1]))) { *p = 0; break; }
		}
		const char* t[24];
		int n = 0;
		for (char* p = strtok(line, " \t\r\v\f"); p && n < 24; p = strtok(nullptr, " \t\r\v\f")) { t[n++] = p; }
		if (!n) { continue; }
		auto is = [&](const char* key) { return !strcasecmp(t[0], key); };
		auto real = [&](int i, float otherwise) { return i < n ? strtof(t[i], nullptr) : otherwise; };
		if (is("ITEM:"))
		{
			items.emplace_back();
			Item& item = items.back();
			c = nullptr;
			for (int i = 1; i < n; i++)
			{
				if (!strcasecmp(t[i], "LINE") && i == 1) { item.line = true; }
				else if (!strcasecmp(t[i], "NAME:") && i + 1 < n) { item.where = target(t[++i]); }
				else if (!strncasecmp(t[i], "NAME:", 5) && t[i][5]) { item.where = target(t[i] + 5); }
				else if (!strcasecmp(t[i], "NUM:") && i + 1 < n) { i++; item.wall = t[i] + (t[i][0] == '#'); }
			}
		}
		else if (items.empty()) { continue; }
		else if (is("CLASS:") && n > 2)
		{
			items.back().classes.push_back(read_class(t[1], ol_upper(t[2])));
			c = &items.back().classes.back();
		}
		else if (is("SEQEND")) { c = nullptr; }
		else if (!c || n < 2) { continue; }
		else if (is("EVENT_MASK:")) { c->mask = uint32_t(strtoll(t[1], nullptr, 10)); c->has_mask = true; }
		else if (is("SPEED:") || is("SPEED")) { c->speed = real(1, 0); c->has_speed = true; }
		else if (is("START:")) { c->start = std::max(0, atoi(t[1])); }
		else if (is("ANGLE:")) { c->angle = real(1, 0); }
		else if (is("CENTER:")) { c->cx = real(1, 0); c->cz = real(2, 0); c->has_center = true; }
		else if (is("MASTER:")) { c->master = strcasecmp(t[1], "OFF") != 0; }
		else if (is("OBJECT:")) { c->item = atoi(t[1]); c->item_flags = n > 2 ? atoi(t[2]) : 0; }
		else if (is("OBJECT_EXCLUDE:")) { c->item_not = atoi(t[1]); }
		else if (is("SLAVE:")) { c->slaves.push_back(t[1]); }
		else if (is("CLIENT:")) { c->clients.push_back({ target(t[1]), Message(), false }); }
		else if (is("SOUND:") && n > 2 && atoi(t[1]) > 0 && atoi(t[1]) < 4) { c->sound[atoi(t[1])] = ol_upper(t[2]); }
		else if (is("STOP:"))
		{
			Stop s;
			const char* v = t[1];
			if (*v == '@') { s.relative = true; v++; }
			if (isdigit(uint8_t(*v)) || *v == '-' || *v == '.') { s.value = strtof(v, nullptr); }
			else if (!s.relative) { s.sector = ol_upper(v); }
			if (n > 2)
			{
				if (!strcasecmp(t[2], "HOLD")) { s.action = A_HOLD; }
				else if (!strcasecmp(t[2], "TERMINATE")) { s.action = A_TERMINATE; }
				else if (!strcasecmp(t[2], "COMPLETE")) { s.action = A_COMPLETE; }
				else if (number(t[2])) { s.wait = strtof(t[2], nullptr); }
				else { s.action = last_action; s.wait = last_wait; }
				last_action = s.action;
				last_wait = s.wait;
			}
			c->stops.push_back(s);
		}
		else if (is("MESSAGE:"))
		{
			// MESSAGE: [<stop> <target>] [TYPE [number]]
			Message m;
			int i = 1, stop = -1;
			if (n > 2 && number(t[1]) && message_type(t[2]) == M_OTHER) { stop = atoi(t[1]); m.to = target(t[2]); i = 3; }
			if (i < n)
			{
				m.type = message_type(t[i]);
				if (i + 1 < n && number(t[i + 1])) { m.arg = atoi(t[i + 1]); }
				else { for (int k = i + 1; k < n; k++) { m.text += (k > i + 1 ? " " : "") + std::string(t[k]); } }
			}
			if (stop >= 0) { if (!c->stops.empty()) { c->stops[std::min(size_t(stop), c->stops.size() - 1)].messages.push_back(m); } }
			else if (!c->clients.empty() && !c->clients.back().has) { c->clients.back().message = m; c->clients.back().has = true; }
			else { c->messages.push_back(m); }
		}
	}
	free(data);
}

// ---- moving things ----

float stop_value(const Elevator& e, int n)
{
	const Stop& s = e.stops[n];
	const bool vertical = e.kind == K_FLOOR || e.kind == K_CEILING || e.kind == K_BOTH;
	const float base = !vertical ? 0 : e.kind == K_CEILING ? e.base[0].ceil : e.base[0].floor;
	if (!s.sector.empty())
	{
		std::vector<int> found;
		find_sectors({ s.sector, "" }, found);
		return found.empty() ? base : ol_level.s[found[0]].floor.y;
	}
	const bool slope = e.kind == K_SLOPE_FLOOR || e.kind == K_SLOPE_CEILING;
	if (s.relative && (e.kind == K_SPIN || slope)) { return 0; }
	return slope ? slope_units(s.value) : s.relative ? base + s.value : s.value;
}

// The planes that hang on this sector's walls move with them.
void planes_after(int sector)
{
	ol_planes_update(sector);
	for (size_t i = 0; i < ol_level.s.size(); i++)
	{
		const OlSector& s = ol_level.s[i];
		if (int(i) != sector && (s.floor.ref_sector == sector || s.ceil.ref_sector == sector)) { ol_planes_update(int(i)); }
	}
}

void move_floor(int sector, float y, bool carry)
{
	OlSector& s = ol_level.s[sector];
	const float by = y - s.floor.y;
	if (by == 0) { return; }
	for (OlObject* o : s.objects)
	{
		if (carry && fabsf(o->y - s.floor.at(o->x, o->z)) < 0.3f) { o->y += by; }
	}
	s.floor.y = y;
	// An anchored wall keeps its picture where it is; one beside the floor
	// that moves carries it along.
	for (OlWall& w : s.w)
	{
		if (w.flags & WF_ANCHOR) { w.mid.y += by; w.top.y += by; w.bot.y += by; }
		if (w.adjoin >= 0 && w.mirror >= 0 && w.mirror < int(ol_level.s[w.adjoin].w.size()))
		{
			OlWall& m = ol_level.s[w.adjoin].w[w.mirror];
			if (m.flags & WF_ANCHOR) { m.bot.y -= by; }
		}
	}
	planes_after(sector);
}

void apply(Elevator& e)
{
	const float at = e.at;
	switch (e.kind)
	{
		case K_FLOOR: case K_CEILING: case K_BOTH:
		{
			const float by = at - (e.kind == K_CEILING ? e.base[0].ceil : e.base[0].floor);
			for (size_t i = 0; i < e.sectors.size(); i++)
			{
				if (e.kind != K_FLOOR) { ol_level.s[e.sectors[i]].ceil.y = e.base[i].ceil + by; planes_after(e.sectors[i]); }
				if (e.kind != K_CEILING) { move_floor(e.sectors[i], e.base[i].floor + by, true); }
			}
			break;
		}
		case K_LIGHT:
			for (size_t i = 0; i < e.sectors.size(); i++) { ol_level.s[e.sectors[i]].ambient = e.base[i].light + int(floorf(at)) - e.base[0].light; }
			break;
		case K_SLOPE_FLOOR: case K_SLOPE_CEILING:
			for (size_t i = 0; i < e.sectors.size(); i++)
			{
				OlSector& s = ol_level.s[e.sectors[i]];
				if (e.kind == K_SLOPE_FLOOR) { s.floor.slope = e.base[i].slope_floor + at - e.base[0].slope_floor; }
				else { s.ceil.slope = e.base[i].slope_ceil + at - e.base[0].slope_ceil; }
				ol_planes_update(e.sectors[i]);
			}
			break;
		default: break;
	}
}

// A step of a slide or a spin (against the clock, seen from above): by where the corners are now, so that two
// elevators can share one.
void morph(Elevator& e, float by)
{
	if (by == 0) { return; }
	float cs = 1, sn = 0, mx = 0, mz = 0;
	if (e.kind == K_SPIN) { cs = cosf(by * RAD); sn = sinf(by * RAD); }
	else { mx = e.dir_x * by; mz = e.dir_z * by; }
	auto turn = [&](float& x, float& z) {
		const float dx = x - e.cx, dz = z - e.cz;
		x = e.kind == K_SPIN ? e.cx + dx * cs - dz * sn : x + mx;
		z = e.kind == K_SPIN ? e.cz + dx * sn + dz * cs : z + mz;
	};
	std::vector<int> touched;
	for (const Corner& c : e.corners)
	{
		OlVertex& v = ol_level.s[c.sector].v[c.v];
		turn(v.x, v.z);
		if (std::find(touched.begin(), touched.end(), c.sector) == touched.end()) { touched.push_back(c.sector); }
	}
	for (int s : touched) { ol_bounds_update(s); planes_after(s); }
	if (e.carries)
	{
		for (int s : e.sectors)
		{
			for (OlObject* o : ol_level.s[s].objects) { turn(o->x, o->z); if (e.kind == K_SPIN) { o->yaw -= by; } }
		}
	}
}

void scroll(Elevator& e, float by)
{
	const float x = e.dir_x * by / 8, z = e.dir_z * by / 8;
	for (size_t i = 0; i < e.sectors.size(); i++)
	{
		OlSector& s = ol_level.s[e.sectors[i]];
		if (e.kind != K_SCROLL_WALL)
		{
			OlPlane& p = e.kind == K_SCROLL_FLOOR ? s.floor : s.ceil;
			p.u0 -= p.ux * x + p.uz * z;
			p.v0 -= p.vx * x + p.vz * z;
			p.scroll_x += x;
			p.scroll_z += z;
			continue;
		}
		for (size_t w = 0; w < s.w.size(); w++)
		{
			OlWall& l = s.w[w];
			const bool named = !e.walls.empty();
			if (named && (i || std::find(e.walls.begin(), e.walls.end(), int(w)) == e.walls.end())) { continue; }
			uint32_t f = l.flags & (WF_SCROLL_TOP | WF_SCROLL_MID | WF_SCROLL_BOTTOM | WF_SCROLL_SIGN);
			if (!f && named) { f = WF_SCROLL_TOP | WF_SCROLL_MID | WF_SCROLL_BOTTOM; }
			if (f & WF_SCROLL_TOP) { l.top.x += x; l.top.y += z; }
			if (f & WF_SCROLL_MID) { l.mid.x += x; l.mid.y += z; }
			if (f & WF_SCROLL_BOTTOM) { l.bot.x += x; l.bot.y += z; }
			if (f & WF_SCROLL_SIGN) { l.sign.x += x; l.sign.y += z; }
		}
	}
}

bool is_scroll(const Elevator& e) { return e.kind >= K_SCROLL_FLOOR; }

void set(Elevator& e, float to)
{
	const float by = to - e.at;
	e.at = to;
	if (e.kind == K_SLIDE || e.kind == K_SPIN) { morph(e, by); }
	else if (is_scroll(e)) { scroll(e, by); }
	else { apply(e); }
}

void sound(const Elevator& e, int which, bool loop = false, bool on = true)
{
	if (ol_inf_host.sound && !e.sound[which].empty()) { ol_inf_host.sound(e.sound[which].c_str(), e.sectors[0], loop, on); }
}

// ---- messages ----

void send(const Message& m, bool from_player);

bool has(int item) { return ol_inf_host.has_item && ol_inf_host.has_item(item); }
void use_up(const Class& c) { if (c.item >= 0 && (c.item_flags & 0x80000) && ol_inf_host.use_item) { ol_inf_host.use_item(c.item); } }

void start(Elevator& e, int goal)
{
	const bool moving = e.goal >= 0;
	e.goal = goal;
	e.waiting = false;
	if (moving) { return; }
	e.started = s_tick;
	if (fabsf(stop_value(e, goal) - e.at) > 1e-5f) { sound(e, 1); sound(e, 2, true); }
}

void elevator_message(Elevator& e, const Message& m, bool from_player)
{
	const int n = int(e.stops.size());
	if (m.type == M_ON) { e.master = true; return; }
	if (!e.master || e.dead || !n) { return; }
	if (from_player && e.item >= 0)
	{
		if (!has(e.item)) { return; }
		use_up(e);
	}
	const int next = ((e.goal >= 0 ? e.goal : e.stop) + 1) % n;
	switch (m.type)
	{
		case M_OFF:
			if (e.goal >= 0) { sound(e, 2, true, false); sound(e, 3); }
			e.master = false;
			break;
		case M_TRIGGER:
			// A ceiling goes to its last stop: an open door stays open.
			if (e.kind == K_CEILING) { if (e.goal >= 0 || fabsf(stop_value(e, n - 1) - e.at) > 1e-5f) { start(e, n - 1); } }
			else if (e.goal < 0) { start(e, next); }
			break;
		// One blast can reach two that each send the other on: a move that
		// began in this tick is left alone.
		case M_NEXT: if (e.goal < 0 || e.started != s_tick) { start(e, next); } break;
		case M_PREV: start(e, ((e.goal >= 0 ? e.goal : e.stop) + n - 1) % n); break;
		case M_GOTO: if (m.arg >= 0 && m.arg < n && fabsf(stop_value(e, m.arg) - e.at) > 1e-5f) { start(e, m.arg); } break;
		default: break;
	}
}

bool allowed(const Trigger& t) { return !((t.item_not >= 0 && has(t.item_not)) || (t.item >= 0 && !has(t.item))); }

void fire(Trigger& t, bool checked)
{
	if (!t.armed || (!checked && !allowed(t))) { return; }
	use_up(t);
	if (t.one_shot) { t.armed = false; }
	auto deliver = [&](const Target& to, Message m) { m.to = to; send(m, true); };
	for (const Client& c : t.clients)
	{
		if (c.has) { deliver(c.to, c.message); }
		else if (t.messages.empty()) { deliver(c.to, Message()); }
		else { for (const Message& m : t.messages) { deliver(c.to, m); } }
	}
	if (t.clients.empty()) { for (const Message& m : t.messages) { send(m, true); } }
}

void trigger_message(Trigger& t, const Message& m)
{
	if (m.type == M_TRIGGER) { fire(t, false); }
	else if (m.type == M_ON || m.type == M_DONE) { t.armed = true; }
	else if (m.type == M_OFF) { t.armed = false; }
}

// A switch shows its next picture: from now on this wall has its own texture.
void wall_message(int sector, int wall, const Message& m)
{
	for (size_t i = 0; i < s_triggers.size(); i++)
	{
		if (s_triggers[i].sector == sector && s_triggers[i].wall == wall) { trigger_message(s_triggers[i], m); }
	}
	if (m.type != M_NEXT && m.type != M_GOTO) { return; }
	OlWall& w = ol_level.s[sector].w[wall];
	for (OlPart* p : { &w.sign, &w.mid, &w.bot, &w.top })
	{
		if (p->tex >= 0 && ol_texture_step(p->tex, m.type == M_GOTO ? m.arg : -1)) { break; }
	}
}

void send(const Message& m, bool from_player)
{
	if (m.type == M_USER) { if (ol_inf_host.user_message) { ol_inf_host.user_message(m.arg); } return; }
	if (m.type == M_END || m.type == M_SPAWN || m.type == M_MOVIE)
	{
		const std::string what = m.type == M_END ? "END_LEVEL" : (m.type == M_SPAWN ? "SPAWN_LEVEL " : "TRIGGER_MOVIE ") + m.text;
		if (ol_inf_host.level_event) { ol_inf_host.level_event(what.c_str()); }
		return;
	}
	if (s_depth > 16) { return; }
	s_depth++;
	std::vector<int> found;
	int sector = -1, wall = -1;
	if (!m.to.name.empty() && !m.to.id.empty())
	{
		find_sectors({ m.to.name, "" }, found);
		wall = find_wall(found, m.to.id, sector);
	}
	if (wall >= 0) { wall_message(sector, wall, m); }
	else
	{
		find_sectors(m.to, found);
		for (int s : found)
		{
			for (size_t i = 0; i < s_elevators.size(); i++) { if (s_elevators[i].sectors[0] == s) { elevator_message(s_elevators[i], m, from_player); } }
			for (size_t i = 0; i < s_triggers.size(); i++) { if (s_triggers[i].wall < 0 && s_triggers[i].sector == s) { trigger_message(s_triggers[i], m); } }
		}
	}
	s_depth--;
}

bool fire_all(int sector, int wall, uint32_t event)
{
	// Ask for the items first: one trigger can take the item that another asks for.
	std::vector<size_t> go;
	bool taken = false;
	for (size_t i = 0; i < s_triggers.size(); i++)
	{
		const Trigger& t = s_triggers[i];
		if (t.sector != sector || t.wall != wall || !(t.mask & event) || !t.armed) { continue; }
		taken = true;
		if (allowed(t)) { go.push_back(i); }
	}
	for (size_t i : go) { fire(s_triggers[i], true); }
	return taken;
}

void arrive(Elevator& e)
{
	e.stop = e.goal;
	e.goal = -1;
	const Stop& s = e.stops[e.stop];
	if (s.action != A_WAIT || s.wait > 0) { sound(e, 2, true, false); sound(e, 3); }
	if (s.action == A_TERMINATE || s.action == A_COMPLETE)
	{
		e.dead = true;
		if (s.action == A_COMPLETE && ol_inf_host.level_event) { ol_inf_host.level_event("END_LEVEL"); }
		return;
	}
	e.waiting = s.action == A_WAIT;
	e.wait = s.wait;
	for (const Message& m : s.messages) { send(m, false); }
}

// ---- from the file to the level ----

void add_elevator(const Item& item, const Class& c, int sector)
{
	Elevator e;
	static_cast<Class&>(e) = c;
	e.name = item.where.name;
	e.sectors.push_back(sector);
	std::vector<int> found;
	for (const std::string& s : c.slaves)
	{
		find_sectors(target(s.c_str()), found);
		for (int i : found) { if (std::find(e.sectors.begin(), e.sectors.end(), i) == e.sectors.end()) { e.sectors.push_back(i); } }
	}
	for (int i : e.sectors)
	{
		const OlSector& s = ol_level.s[i];
		e.base.push_back({ s.floor.y, s.ceil.y, s.floor.slope, s.ceil.slope, s.ambient });
	}
	const OlSector& own = ol_level.s[sector];
	e.dir_x = sinf(c.angle * RAD);
	e.dir_z = cosf(c.angle * RAD);
	if (e.kind == K_SLOPE_FLOOR || e.kind == K_SLOPE_CEILING)
	{
		if (!(e.kind == K_SLOPE_FLOOR ? own.floor : own.ceil).sloped) { ol_inf_stats.missing++; return; }
		if (c.has_speed) { e.speed = slope_units(c.speed); }
		e.at = e.kind == K_SLOPE_FLOOR ? own.floor.slope : own.ceil.slope;
	}
	else if (e.kind == K_FLOOR || e.kind == K_BOTH) { e.at = own.floor.y; }
	else if (e.kind == K_CEILING) { e.at = own.ceil.y; }
	else if (e.kind == K_LIGHT) { e.at = own.ambient; }
	else if (e.kind == K_SCROLL_FLOOR || e.kind == K_SCROLL_CEILING)
	{
		// On a slope the angle counts from its hinge, and it is the picture
		// that moves that way, not its corner.
		const OlPlane& p = e.kind == K_SCROLL_FLOOR ? own.floor : own.ceil;
		const float steep = hypotf(p.a, p.b);
		if (p.sloped && steep > 1e-5f)
		{
			const OlSector& r = p.ref_sector >= 0 ? ol_level.s[p.ref_sector] : own;
			const OlVertex &a = r.v[r.w[p.ref_wall].v1], &b = r.v[r.w[p.ref_wall].v2];
			const float len = hypotf(b.x - a.x, b.z - a.z), side = r.clockwise ? 1 : -1;
			const float ax = (b.x - a.x) / len, az = (b.z - a.z) / len, nx = -az * side, nz = ax * side;
			const float s = e.dir_x, k = e.dir_z;
			e.dir_x = -(ax * s + nx * k);
			e.dir_z = -(az * s + nz * k);
		}
	}
	else if (e.kind == K_SCROLL_WALL && !item.wall.empty())
	{
		int s;
		const int w = find_wall({ sector }, item.wall, s);
		if (w >= 0) { e.walls.push_back(w); }
	}
	else if (e.kind == K_SLIDE || e.kind == K_SPIN)
	{
		auto corner = [&](int s, int v) {
			for (const Corner& k : e.corners) { if (k.sector == s && k.v == v) { return; } }
			e.corners.push_back({ s, v, 0, 0 });
		};
		// A leaf that swings as a whole takes its hole in the room along, marked
		// or not (the hideout's RHSECRET is not).
		if (e.kind == K_SPIN)
		{
			bool all = true;
			for (const OlWall& w : own.w) { all &= (w.flags & WF_MORPHS) != 0; }
			e.whole |= all;
		}
		for (int i : e.sectors)
		{
			for (const OlWall& w : ol_level.s[i].w)
			{
				if (!(w.flags & WF_MORPHS) && !e.whole) { continue; }
				corner(i, w.v1);
				if (w.adjoin < 0 || w.mirror < 0 || w.mirror >= int(ol_level.s[w.adjoin].w.size())) { continue; }
				const OlWall& m = ol_level.s[w.adjoin].w[w.mirror];
				if ((m.flags & WF_MORPHS) || e.whole) { corner(w.adjoin, m.v1); }
			}
		}
	}
	s_elevators.push_back(e);
}

void add_item(const Item& item)
{
	std::vector<int> found;
	find_sectors(item.line ? Target{ item.where.name, "" } : item.where, found);
	if (found.empty()) { ol_inf_stats.missing++; return; }
	int sector = found[0], wall = -1;
	if (item.line && (wall = find_wall(found, item.wall, sector)) < 0) { ol_inf_stats.missing++; return; }
	for (const Class& c : item.classes)
	{
		if (c.trigger)
		{
			Trigger t;
			static_cast<Class&>(t) = c;
			t.sector = sector;
			t.wall = wall;
			t.armed = c.master;
			if (!c.has_mask)
			{
				// Every event of the player: no shot, and no blast on a wall.
				t.mask = ~uint32_t(EV_SHOOT);
				if (item.line) { t.mask &= ~(EV_EXPLOSION | 0x80u | 0x8000u | 0x10000u); }
				if (item.line && c.switches) { t.mask &= ~(EV_CROSS_FRONT | EV_CROSS_BACK); }
			}
			s_triggers.push_back(t);
		}
		else if (!item.line && c.kind != K_NONE && (!c.stops.empty() || c.kind >= K_SCROLL_FLOOR)) { add_elevator(item, c, sector); }
	}
}

// A sector marked as a door without a script swings a quarter turn.
void add_doors(void)
{
	for (size_t i = 0; i < ol_level.s.size(); i++)
	{
		const OlSector& s = ol_level.s[i];
		if (!(s.flags & SF_DOOR) || s.w.empty()) { continue; }
		bool scripted = false;
		for (const Elevator& e : s_elevators) { scripted |= e.sectors[0] == int(i); }
		if (scripted) { continue; }
		const OlWall* longest = nullptr;
		float best = -1;
		for (const OlWall& w : s.w)
		{
			const float len = hypotf(s.v[w.v2].x - s.v[w.v1].x, s.v[w.v2].z - s.v[w.v1].z);
			if (len > best) { best = len; longest = &w; }
		}
		Class c;
		c.kind = K_SPIN;
		c.mask = EV_NUDGE_FRONT | EV_NUDGE_BACK;
		c.has_mask = true;
		c.whole = true;
		c.speed = 90;
		c.cx = s.v[longest->v1].x;
		c.cz = s.v[longest->v1].z;
		Stop shut, open;
		shut.action = open.action = A_HOLD;
		open.value = (s.flags & SF_DOOR_REVERSE) ? -90 : 90;
		c.stops = { shut, open };
		c.sound[1] = "DOOR3.WAV";
		Item item;
		item.where.name = s.name.empty() ? "door " + std::to_string(i) : s.name;
		add_elevator(item, c, int(i));
	}
}

}  // namespace

void ol_inf_free(void)
{
	s_elevators.clear();
	s_triggers.clear();
	ol_inf_stats = OlInfStats();
	s_tick = 0;
}

void ol_inf_load(const char* level)
{
	ol_inf_free();
	std::vector<Item> items;
	read_file(level, items);
	for (const Item& i : items)
	{
		const size_t first = s_elevators.size();
		add_item(i);
		// A light after a scroll without stops, in one item: the scroll runs
		// while the light is up (the roll of the town's piano).
		int light = -1;
		for (size_t k = first; k < s_elevators.size(); k++) { if (s_elevators[k].kind == K_LIGHT) { light = int(k); } }
		for (size_t k = first; k < s_elevators.size(); k++)
		{
			if (light >= 0 && is_scroll(s_elevators[k]) && s_elevators[k].stops.empty()) { s_elevators[k].gate = light; }
		}
	}
	add_doors();
	for (Elevator& e : s_elevators)
	{
		if (e.stops.empty()) { ol_inf_stats.scrolls++; continue; }
		ol_inf_stats.elevators++;
		e.stop = std::clamp(e.start, 0, int(e.stops.size()) - 1);
		set(e, stop_value(e, e.stop));
		const Stop& s = e.stops[e.stop];
		e.waiting = s.action == A_WAIT;
		e.wait = s.wait;
		e.dead = s.action == A_TERMINATE;
	}
	ol_inf_stats.triggers = int(s_triggers.size());
}

void ol_inf_tick(float seconds)
{
	s_tick++;
	ol_inf_stats.moving = 0;
	for (size_t i = 0; i < s_elevators.size(); i++)
	{
		Elevator& e = s_elevators[i];
		if (e.dead || !e.master) { continue; }
		if (e.stops.empty())
		{
			if (e.gate < 0 || s_elevators[e.gate].at > s_elevators[e.gate].stops[0].value) { scroll(e, e.speed * seconds); }
			continue;
		}
		if (e.goal >= 0)
		{
			ol_inf_stats.moving++;
			const float goal = stop_value(e, e.goal), left = goal - e.at, step = e.speed > 0 ? e.speed * seconds : 1e9f;
			const float from = e.at;
			const bool there = fabsf(left) <= step;
			// A door that swings pushes the player aside; what cannot do so waits.
			const bool solid = e.kind <= K_SPIN && ol_inf_host.in_the_way, push = e.kind == K_SPIN;
			const bool before = solid && ol_inf_host.in_the_way(false);
			set(e, there ? goal : e.at + (left > 0 ? step : -step));
			if (solid && !before && ol_inf_host.in_the_way(push)) { set(e, from); continue; }
			if (there) { arrive(e); }
		}
		else if (e.waiting && (e.wait -= seconds) <= 0)
		{
			e.waiting = false;
			start(e, (e.stop + 1) % int(e.stops.size()));
		}
	}
}

bool ol_inf_sector_event(int sector, uint32_t event)
{
	bool taken = fire_all(sector, -1, event);
	for (size_t i = 0; i < s_elevators.size(); i++)
	{
		Elevator& e = s_elevators[i];
		if (e.sectors[0] != sector || e.stops.empty() || !e.master || e.dead) { continue; }
		if (!((e.has_mask ? e.mask : 0) & event)) { continue; }
		taken = true;
		elevator_message(e, Message(), true);
	}
	return taken;
}

bool ol_inf_wall_event(int sector, int wall, uint32_t event) { return fire_all(sector, wall, event); }

void ol_inf_crossed(float x0, float z0, float x1, float z1)
{
	if (x0 == x1 && z0 == z1) { return; }
	for (size_t i = 0; i < s_triggers.size(); i++)
	{
		const Trigger& t = s_triggers[i];
		if (t.wall < 0 || !(t.mask & (EV_CROSS_FRONT | EV_CROSS_BACK))) { continue; }
		const OlSector& s = ol_level.s[t.sector];
		const OlVertex &a = s.v[s.w[t.wall].v1], &b = s.v[s.w[t.wall].v2];
		auto side = [](float ax, float az, float bx, float bz, float px, float pz) { return (bx - ax) * (pz - az) - (bz - az) * (px - ax); };
		const float d0 = side(a.x, a.z, b.x, b.z, x0, z0), d1 = side(a.x, a.z, b.x, b.z, x1, z1);
		if ((d0 > 0) == (d1 > 0) || (side(x0, z0, x1, z1, a.x, a.z) > 0) == (side(x0, z0, x1, z1, b.x, b.z) > 0)) { continue; }
		fire_all(t.sector, t.wall, (d0 < 0) == s.clockwise ? EV_CROSS_FRONT : EV_CROSS_BACK);
	}
}

bool ol_inf_info(int n, OlInfInfo* out)
{
	if (n < 0 || n >= int(s_elevators.size())) { return false; }
	const Elevator& e = s_elevators[n];
	*out = { e.name.c_str(), KIND_NAMES[e.kind], e.sectors[0], e.stop, int(e.stops.size()), e.at, e.goal >= 0, e.item >= 0 };
	return true;
}

void ol_inf_state(OlState& s)
{
	if (!s.same(s_elevators.size()) || !s.same(s_triggers.size())) { return; }
	s.io(s_tick);
	for (Elevator& e : s_elevators)
	{
		s.io(e.at, e.wait, e.stop, e.goal, e.started, e.waiting, e.dead, e.master);
		const int n = int(e.stops.size());
		if (e.stop < 0 || e.goal < -1 || (n && (e.stop >= n || e.goal >= n))) { s.ok = false; e.stop = 0; e.goal = -1; return; }
		if (s.loading && e.goal >= 0) { sound(e, 2, true); }  // it is on its way
	}
	for (Trigger& t : s_triggers) { s.io(t.armed); }
}
