// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-only
//
// outlaws <folder with the LABs> <script> [output folder]
//
// A script has one command a line:
//   level <name>            load it and stand where the player starts
//   at <x> <y> <z> <yaw> [pitch]   put the camera there (y: the eye)
//   turn <degrees>          and pitch <degrees>
//   shot <name>             a picture, 800x480
//   round <name> <n>        n pictures all round
//   holes <step>            look around in every sector; count undrawn pixels
#include <algorithm>
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include "ol_files.h"
#include "ol_level.h"
#include "ol_render.h"

static const int W = 400, H = 200;
static uint8_t s_pixels[W * H];
static OlCamera s_camera;
static std::string s_out = ".";

static double now(void)
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Pixels that nothing draws: those that differ with another colour below them.
static int undrawn(const OlCamera& c)
{
	static uint8_t one[W * H], two[W * H];
	ol_render_clear = 255;
	ol_render(one, c);
	ol_render_clear = 16;
	ol_render(two, c);
	ol_render_clear = -1;
	int n = 0;
	for (int i = 0; i < W * H; i++) { n += one[i] != two[i]; }
	return n;
}

static void shot(const std::string& name)
{
	const double t = now();
	ol_render(s_pixels, s_camera);
	const double ms = (now() - t) * 1000;
	const OlRenderStats r = ol_render_stats;
	printf("%s: sector %d, at %.1f %.1f %.1f yaw %.0f; %.2f ms, %d sectors, %d segments, %d windows, %d sprites, depth %d, %d holes\n",
	       name.c_str(), s_camera.sector, s_camera.x, s_camera.y, s_camera.z, s_camera.yaw, ms, r.sectors, r.segments, r.windows, r.sprites, r.depth, undrawn(s_camera));
	FILE* f = fopen((s_out + "/" + name + ".ppm").c_str(), "wb");
	if (!f) { return; }
	const uint8_t* pal = ol_render_palette(s_camera.sector);
	fprintf(f, "P6\n800 480\n255\n");
	for (int y = 0; y < 480; y++)
	{
		for (int x = 0; x < 800; x++) { fwrite(pal + s_pixels[y * H / 480 * W + x / 2] * 3, 1, 3, f); }
	}
	fclose(f);
}

static void holes(int step)
{
	int bad = 0, views = 0;
	double worst = 0, total = 0;
	for (size_t i = 0; i < ol_level.s.size(); i++)
	{
		const OlSector& s = ol_level.s[i];
		if (s.w.empty() || (s.flags & SF_NO_WALLS)) { continue; }
		// Inside: a little way in from the middle of a wall.
		OlCamera c = {};
		c.sector = -1;
		for (const OlWall& w : s.w)
		{
			const OlVertex &a = s.v[w.v1], &b = s.v[w.v2];
			const float len = hypotf(b.x - a.x, b.z - a.z), in = 1.5f;
			c.x = (a.x + b.x) / 2 + (b.z - a.z) / len * in;
			c.z = (a.z + b.z) / 2 - (b.x - a.x) / len * in;
			if (len > 1 && s.has(c.x, c.z)) { c.sector = int(i); break; }
		}
		const float f = s.floor.at(c.x, c.z), top = s.ceil.at(c.x, c.z);
		if (c.sector < 0 || top - f < 2) { continue; }
		c.y = std::min(f + 5.f, (f + top) / 2);
		for (int yaw = 0; yaw < 360; yaw += step)
		{
			c.yaw = yaw;
			const double t = now();
			ol_render(s_pixels, c);
			const double ms = (now() - t) * 1000;
			worst = std::max(worst, ms);
			total += ms;
			views++;
			const int n = undrawn(c);
			if (n > 0)
			{
				if (bad++ < 12) { printf("  holes: %d pixels, at %.1f %.1f %.1f %d (sector %d)\n", n, c.x, c.y, c.z, yaw, c.sector); }
			}
		}
	}
	printf("%s: %d of %d views with holes; %.2f ms, at worst %.2f\n", ol_level.name.c_str(), bad, views, total / std::max(1, views), worst);
}

int main(int argc, char** argv)
{
	if (argc < 3) { fprintf(stderr, "outlaws <folder with the LABs> <script> [output folder]\n"); return 2; }
	if (argc > 3) { s_out = argv[3]; }
	if (!ol_files_open(argv[1])) { fprintf(stderr, "no outlaws.lab in %s\n", argv[1]); return 1; }
	FILE* script = fopen(argv[2], "r");
	if (!script) { fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
	ol_render_size(W, H);
	char line[256];
	while (fgets(line, sizeof line, script))
	{
		char cmd[32] = "", name[64] = "";
		float v[5] = {};
		if (sscanf(line, "%31s %63s", cmd, name) < 1 || cmd[0] == '#') { continue; }
		const int n = sscanf(line, "%*s %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4]);
		if (!strcmp(cmd, "level"))
		{
			const double t = now();
			if (!ol_level_load(name, 0)) { fprintf(stderr, "no level %s\n", name); return 1; }
			ol_render_level();
			size_t walls = 0;
			for (const OlSector& s : ol_level.s) { walls += s.w.size(); }
			printf("%s: %zu sectors, %zu walls, %zu objects; textures %zu KB, sprites %zu KB; %.0f ms\n", name, ol_level.s.size(), walls,
			       ol_level.objects.size(), ol_images_bytes() >> 10, ol_sprites_bytes() >> 10, (now() - t) * 1000);
			if (ol_level.player)
			{
				const OlObject& p = *ol_level.player;
				s_camera = { p.x, p.y + 5.2f, p.z, p.yaw, 0, p.sector };
			}
		}
		else if (!strcmp(cmd, "at") && n >= 4)
		{
			s_camera = { v[0], v[1], v[2], v[3], n > 4 ? v[4] : 0, ol_sector_at(v[0], v[1], v[2]) };
		}
		else if (!strcmp(cmd, "turn")) { s_camera.yaw += v[0]; }
		else if (!strcmp(cmd, "pitch")) { s_camera.pitch = v[0]; }
		else if (!strcmp(cmd, "shot")) { shot(name); }
		else if (!strcmp(cmd, "round"))
		{
			int views = 4;
			sscanf(line, "%*s %*s %d", &views);
			for (int i = 0; i < views; i++) { shot(std::string(name) + "_" + std::to_string(i)); s_camera.yaw += 360.f / views; }
		}
		else if (!strcmp(cmd, "holes")) { holes(n > 0 && v[0] > 0 ? int(v[0]) : 45); }
		else { fprintf(stderr, "what is: %s", line); return 2; }
	}
	fclose(script);
	return 0;
}
