// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "ol_bench.h"
#include "ol_enemy.h"
#include "ol_game.h"
#include "ol_level.h"
#include "ol_port.h"
#include "ol_things.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

uint8_t* s_pixels;
bool (*s_turn)(void);

struct Sum {
	char name[32];
	int n;
	uint64_t start;
	double game, all, clip, walls, flats, sky, sprites;  // microseconds, added up
	float least, most;                                   // a picture, with the game
	OlCamera worst;
	OlRenderStats stats;                                 // of the slowest
	bool on;
} s_sum;

}  // namespace

void ol_bench_begin(const char* name)
{
	s_sum = {};
	snprintf(s_sum.name, sizeof(s_sum.name), "%s", name);
	s_sum.on = true;
	s_sum.least = 1e9f;
	OlMachine m;
	ol_machine(&m, true);
	s_sum.start = ol_time_us();
}

void ol_bench_add(uint32_t game, const OlCamera& c)
{
	const float us = 1.f / OL_CLOCK_MHZ;
	const OlRenderTime& t = ol_render_time;
	const float all = (game + t.all) * us;
	s_sum.n++;
	s_sum.game += game * us;
	s_sum.all += t.all * us;
	s_sum.clip += t.clip * us;
	s_sum.walls += t.walls * us;
	s_sum.flats += t.flats * us;
	s_sum.sky += t.sky * us;
	s_sum.sprites += t.sprites * us;
	s_sum.least = std::min(s_sum.least, all);
	if (all > s_sum.most) { s_sum.most = all; s_sum.worst = c; s_sum.stats = ol_render_stats; }
}

void ol_bench_end(void)
{
	const Sum& s = s_sum;
	if (!s.on || !s.n) { return; }
	const double seconds = (ol_time_us() - s.start) / 1e6;
	OlMachine m;
	ol_machine(&m, false);
	const double k = 1.0 / (1000.0 * s.n), output = m.output_us * k;
	ol_log("%s: %d pictures, %.1f a second; %.2f ms each: game %.2f, draw %.2f, output %.2f", s.name, s.n, s.n / seconds, (s.game + s.all) * k + output, s.game * k,
	       s.all * k, output);
	ol_log("  draw: clip %.2f, walls %.2f, floors %.2f, sky %.2f, sprites %.2f, rest %.2f", s.clip * k, s.walls * k, s.flats * k, s.sky * k, s.sprites * k,
	       (s.all - s.clip - s.walls - s.flats - s.sky - s.sprites) * k);
	ol_log("  game and draw: least %.2f ms, most %.2f at %.1f %.1f %.1f yaw %.0f pitch %.0f: %d sectors, %d segments, %d windows, %d sprites, depth %d", s.least / 1000,
	       s.most / 1000, s.worst.x, s.worst.y, s.worst.z, s.worst.yaw, s.worst.pitch, s.stats.sectors, s.stats.segments, s.stats.windows, s.stats.sprites, s.stats.depth);
	ol_log("  panel: %u refreshes, %u late, longest %.1f ms; free: internal %u (least %u), PSRAM %u (least %u), stack %u", m.refreshes, m.late, m.longest_us / 1000.0,
	       m.internal, m.internal_least, m.psram, m.psram_least, m.stack);
	s_sum.on = false;
}

void ol_test_player(OlControls& in, float seconds)
{
	static float x, z;
	static int still;
	OlEnemyInfo e, best = {};
	float near = 90;
	const OlPoint eye = ol_player_eye();
	for (int i = 0; ol_enemy_info(i, &e); i++)
	{
		const float d = hypotf(e.x - eye.x, e.z - eye.z);
		if (d >= near || !strcmp(e.state, "dead") || !ol_sees(eye, ol_player.sector, { e.x, e.y + 4, e.z })) { continue; }
		near = d;
		best = e;
	}
	const bool moved = hypotf(ol_player.x - x, ol_player.z - z) > 0.1f;
	x = ol_player.x;
	z = ol_player.z;
	if (best.name)
	{
		const float yaw = atan2f(best.x - eye.x, best.z - eye.z) * 57.29578f, pitch = atan2f(best.y + 4 - eye.y, near) * 57.29578f;
		const float turn = remainderf(yaw - ol_player.yaw, 360), look = pitch - ol_player.pitch;
		in.turn = std::clamp(turn, -240 * seconds, 240 * seconds);
		in.look = std::clamp(look, -120 * seconds, 120 * seconds);
		if (ol_weapon_loaded() == 0 && ol_weapon_reserve() == 0) { in.hand.choose = ol_have("ICART") > 0 ? 3 : 1; }
		in.hand.fire = fabsf(turn) < 3 && fabsf(look) < 3;
		still = 0;
		return;
	}
	in.move.forward = 1;
	in.move.run = true;
	still = moved ? 0 : still + 1;
	if (ol_random_int(90) == 0) { in.turn = ol_random(-60, 60); }
	if (still > 8) { in.turn = float(ol_random_int(200) + 40); in.use = true; still = 0; }
}

static bool show(const OlCamera& c, uint32_t game, bool all = false)
{
	const uint32_t from = ol_clock();
	if (all) { ol_game_draw(s_pixels); } else { ol_render(s_pixels, c); }
	// What the game draws over the picture counts as the game's.
	if (s_sum.on) { ol_bench_add(all ? game + (ol_clock() - from) - ol_render_time.all : game, c); }
	ol_video_show(s_pixels, all ? ol_game_palette() : ol_render_palette(c.sector));
	return s_turn();
}

bool ol_bench_run(char* text, uint8_t* pixels, bool (*turn)(void))
{
	s_pixels = pixels;
	s_turn = turn;
	const float tick = 1 / 30.f;
	for (char *next = nullptr, *line = strtok_r(text, "\r\n", &next); line; line = strtok_r(nullptr, "\r\n", &next))
	{
		char cmd[16] = "", name[32] = "";
		float v[8] = {};
		if (sscanf(line, "%15s %31s", cmd, name) < 1 || cmd[0] == '#') { continue; }
		const int n = sscanf(line, "%*s %f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
		if (!strcmp(cmd, "size"))
		{
			if (!ol_video_size(int(v[0]), int(v[1]))) { return false; }
			ol_render_size(int(v[0]), int(v[1]), v[2] > 0 ? v[2] : 1);
			ol_log("size %.0f x %.0f", v[0], v[1]);
		}
		else if (!strcmp(cmd, "hunt"))
		{
			for (int i = 0; i < int(v[0] / tick + 0.5f); i++)
			{
				OlControls in = {};
				ol_test_player(in, tick);
				const uint32_t from = ol_clock();
				ol_game_tick(in, tick);
				if (!show(ol_game_camera(), ol_clock() - from, true)) { return false; }
			}
			const OlEnemyCount c = ol_enemy_count();
			ol_log("  outlaws %d of %d, awake %d; health %.1f", c.alive, c.all, c.awake, ol_me.health);
		}
		else if (!strcmp(cmd, "level") || !strcmp(cmd, "play"))
		{
			char how[16] = "";
			sscanf(line, "%*s %*s %15s", how);
			const uint32_t hard = *cmd == 'l' ? OL_EVERYTHING : !strcmp(how, "good") ? OL_GOOD : !strcmp(how, "ugly") ? OL_UGLY : OL_BAD;
			OlMachine m;
			ol_machine(&m, true);
			if (*cmd == 'p') { ol_game_new(); }
			if (!ol_game_level(name, hard)) { return false; }
			ol_me.immortal = *cmd == 'p';
			ol_machine(&m, false);
			ol_log("  free after the load: internal %u (least %u), PSRAM %u (least %u); panel %u late, longest %.1f ms", m.internal, m.internal_least, m.psram,
			       m.psram_least, m.late, m.longest_us / 1000.0);
		}
		else if (!strcmp(cmd, "view"))
		{
			float seconds = 1;
			OlCamera c = {};
			sscanf(line, "%*s %*s %f %f %f %f %f %f", &seconds, &c.x, &c.y, &c.z, &c.yaw, &c.pitch);
			c.sector = ol_sector_at(c.x, c.y, c.z);
			for (int i = 0; i < 3; i++) { if (!show(c, 0)) { return false; } }  // the textures into the cache
			ol_bench_begin(name);
			while (ol_time_us() - s_sum.start < seconds * 1e6f) { if (!show(c, 0)) { return false; } }
			ol_bench_end();
		}
		else if (!strcmp(cmd, "stand")) { ol_game_stand(v[0], v[1], v[2], n > 3 ? v[3] : 1e6f); }
		else if (!strcmp(cmd, "path")) { ol_bench_begin(name); }
		else if (!strcmp(cmd, "end")) { ol_bench_end(); }
		else if (!strcmp(cmd, "go"))
		{
			OlControls in = {};
			in.move = { v[1], v[2], v[4] > 0, false, false };
			in.turn = v[3] * tick;
			in.use = v[5] > 0;
			for (int i = 0; i < int(v[0] / tick + 0.5f); i++)
			{
				const uint32_t from = ol_clock();
				ol_game_tick(in, tick);
				const uint32_t game = ol_clock() - from;
				in.use = false;
				if (!show(ol_game_camera(), game)) { return false; }
			}
		}
		else if (!strcmp(cmd, "shot"))
		{
			if (!ol_video_shot(name)) { ol_log("shot %s: not written", name); }
		}
		else { ol_log("what is: %s", line); }
	}
	return true;
}
