// SPDX-FileCopyrightText: 2026 The Force Engine contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-only
//
// The software renderer for Outlaws, built on the one of The Force Engine for
// Dark Forces. From there, unchanged: the camera, wall_process() (clip and
// project a wall), wall_mergeSort() (which wall is in front, per range of
// columns) and the light. Its draw() was the model for the walk through the
// sectors. New here, because Dark Forces has none of it: floors and ceilings
// that slope, walls with two openings, floors that open into the sector
// below, textures of any size on floors, and the sprites' file format.
//
// A sector is drawn into a window: for each column a first and a last row.
// Its walls split each column in ceiling, wall and floor; every opening
// becomes a window for the sector behind it.
#include <TFE_Jedi/Math/core_math.h>
#include <TFE_Jedi/Renderer/RClassic_Float/rclassicFloat.h>
#include <TFE_Jedi/Renderer/RClassic_Float/rclassicFloatSharedState.h>
#include <TFE_Jedi/Renderer/RClassic_Float/rlightingFloat.h>
#include <TFE_Jedi/Renderer/RClassic_Float/rwallFloat.h>
#include <TFE_Jedi/Renderer/rcommon.h>

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "ol_level.h"
#include "ol_port.h"
#include "ol_render.h"

namespace TFE_Jedi { namespace RClassic_Float {
	f32  solveForZ_Numerator(RWallSegmentFloat* wallSegment);
	f32  solveForZ(RWallSegmentFloat* wallSegment, s32 x, f32 numerator, f32* outViewDx);
	void setupScreenParameters(s32 w, s32 h, s32 x0, s32 y0);
	void setupProjectionParameters(f32 halfWidthFlt, s32 xc, s32 yc);
	void setWidthFraction(f32 widthFract);
} }
using namespace TFE_Jedi;
using namespace TFE_Jedi::RClassic_Float;

OlRenderStats ol_render_stats;
OlRenderTime ol_render_time;
int ol_render_clear = -1;

static const int MAX_DEPTH = 40, MAX_VISITS = 6000, MAX_COLUMNS = 400, MAX_ROWS = 240;

// The heights of a surface at a wall's two ends.
struct Edge { float a, b; float at(float t) const { return a + (b - a) * t; } };
struct Band { Edge anchor; const OlPart* part; const OlTexture* tex; };
// What a wall and a thing need before their first pixel. One picture can look
// into a sector through 200 windows, most of them a column or two wide: this
// is worked out once for a picture.
struct Setup {
	float length;
	Edge floor, ceil, lo[2], hi[2];  // of the wall's own sector, and of the openings
	int next[2], n;                  // the sectors behind, the lower one first
	Band bands[3];                   // the solid parts from below
	int parts;
	const OlTexture* sign;
};
struct Seen {  // a thing
	float z, left, down, sx, sy;
	int x0, x1, r0, r1;  // columns with both ends, rows without the last
	const OlSprite* sprite;
	const OlCell* cell;
	const uint8_t* light;
	bool mirrored;
};

// What the renderer keeps for a sector: the walls as the engine sees them.
struct View {
	std::vector<RWall> walls;
	std::vector<WallCached> cached;
	std::vector<vec2_float> v;
	std::vector<Seen> things;
	int frame = -1, first = 0, count = 0, things_frame = -1;
};
struct Window { int x0, x1; int16_t *top, *bot; };  // by column; rows top <= y < bot
struct Opening { int segment, next; Window win; int mid; float z; };

static std::vector<View> s_views;
static std::vector<Setup> s_setups;           // of the walls in this picture
static std::vector<int> s_setup_of;           // by sector and wall; below 0: not yet
static std::vector<int> s_setup_used;         // the places in it
static std::vector<int> s_setup_first;        // the first wall of a sector in it
static std::vector<int16_t> s_arena;
static size_t s_arena_at;
static uint8_t s_cmaps[8][32 * 256];
static OL_FAST uint8_t s_cmap[32 * 256];  // a copy of the one at the camera
static int s_cmap_is = -1;
static uint8_t s_palettes[8][768];
static uint8_t s_shade[8][16][256];  // a shade over a colour, for each palette
static uint8_t (*s_shades)[256];
static int cmap_of(const OlSector& s);
// The light at the camera, by a quarter of a unit: how much of 31 is lost. The
// original's lantern has 1 + 0.2362 for each; from OutlawsVR's notes on it.
static uint8_t s_ramp[128];
static float s_zoom = 1, s_near, s_focal, s_focal_y;
static OlCamera s_camera;
static float s_sin, s_cos, s_sky_table[MAX_COLUMNS];
static float s_depth[MAX_DEPTH + 1][MAX_COLUMNS];

// ---------------------------------------------------------------------------

void ol_render_size(int width, int height, float pixel_aspect)
{
	width = std::min(width, MAX_COLUMNS);
	height = std::min(height, MAX_ROWS);
	s_width = width;
	s_height = height;
	s_maxWallCount = s_maxDepthCount = 0xffff;
	s_maxSegCount = MAX_SEG_EXT;
	setupScreenParameters(width, height, 0, 0);
	setupProjectionParameters(f32(width / 2), width / 2, height / 2);
	s_rcfltState.focalLenAspect = s_rcfltState.focalLength / pixel_aspect;
	setWidthFraction(1.0f);
	computeCameraTransform(nullptr, 1, 0, 0, 0, 0);
	s_worldAmbient = MAX_LIGHT_LEVEL;  // no light at the camera
	s_cameraLightSource = 0;
	s_lightSourceRamp = s_ramp;
	s_flatLighting = JFALSE;
	for (int i = 0; i < 128; i++) { s_ramp[i] = uint8_t(std::min(31, 1 + int(0.2362f * i))); }
	s_near = s_rcfltState.nearPlaneHalfLen;
	s_focal = s_rcfltState.focalLength;
	s_focal_y = s_rcfltState.focalLenAspect;
	s_zoom = 0;
	ol_render_zoom(1);
	s_arena.resize(size_t(width) * 2 * 400);
}

void ol_render_zoom(float zoom)
{
	if (zoom == s_zoom) { return; }
	s_zoom = zoom;
	s_rcfltState.nearPlaneHalfLen = s_near / zoom;
	s_rcfltState.focalLength = s_focal * zoom;
	s_rcfltState.focalLenAspect = s_focal_y * zoom;
	const float scale = s_rcfltState.nearPlaneHalfLen * 2 / s_width;
	for (int x = 0; x < s_width; x++) { s_sky_table[x] = atanf((x - s_width / 2) * scale) / (2 * PI); }
}

void ol_render_lamp(int flicker)
{
	s_cameraLightSource = flicker > 0;
	s_worldAmbient = flicker > 0 ? flicker : MAX_LIGHT_LEVEL;
}

void ol_render_get_size(int* width, int* height) { *width = s_width; *height = s_height; }

static int nearest(const uint8_t* palette, int r, int g, int b)
{
	int best = 16, best_d = 1 << 30;
	for (int i = 16; i < 256; i++)
	{
		const int dr = palette[i * 3] - r, dg = palette[i * 3 + 1] - g, db = palette[i * 3 + 2] - b;
		const int d = dr * dr * 2 + dg * dg * 4 + db * db;
		if (d < best_d) { best_d = d; best = i; }
	}
	return best;
}

void ol_render_level(void)
{
	s_cmap_is = -1;
	s_views.clear();
	s_views.resize(ol_level.s.size());
	s_setup_first.clear();
	int walls = 0;
	for (const OlSector& s : ol_level.s) { s_setup_first.push_back(walls); walls += int(s.w.size()); }
	s_setup_of.assign(walls, -1);
	s_setup_used.clear();
	s_setups.clear();
	for (size_t i = 0; i < ol_level.s.size(); i++)
	{
		const OlSector& s = ol_level.s[i];
		View& view = s_views[i];
		view.walls.resize(s.w.size());
		view.cached.resize(s.w.size());
		view.v.resize(s.v.size());
		for (size_t w = 0; w < s.w.size(); w++)
		{
			memset(&view.walls[w], 0, sizeof(RWall));
			memset(&view.cached[w], 0, sizeof(WallCached));
			view.walls[w].drawFrame = -1;
			view.walls[w].id = int(w);
			view.cached[w].wall = &view.walls[w];
			view.cached[w].v0 = &view.v[s.w[w].v1];
			view.cached[w].v1 = &view.v[s.w[w].v2];
			// "Texel length" is only a scale for u: with 1, u runs from 0 to 1.
			view.cached[w].texelLength = 1;
		}
	}
	for (size_t i = 0; i < 8 && i < ol_level.palettes.size(); i++)
	{
		OlPcx p;
		if (!ol_pcx_load((ol_level.palettes[i] + ".PCX").c_str(), p)) { ol_log("palette %s: not loaded", ol_level.palettes[i].c_str()); continue; }
		memcpy(s_palettes[i], p.palette, 768);
		for (int k = 1; k < 16; k++)
		{
			const OlShade& sh = ol_level.shades[k];
			for (int c = 0; c < 256; c++)
			{
				const uint8_t* q = &p.palette[c * 3];
				const int n = sh.percent;
				s_shade[i][k][c] = !n ? c : nearest(p.palette, (q[0] * (100 - n) + sh.r * n) / 100, (q[1] * (100 - n) + sh.g * n) / 100, (q[2] * (100 - n) + sh.b * n) / 100);
			}
		}
	}
	for (size_t i = 0; i < 8 && i < ol_level.cmaps.size(); i++)
	{
		OlPcx p;
		const bool ok = ol_pcx_load((ol_level.cmaps[i] + ".PCX").c_str(), p) && p.w == 256 && p.h >= 32;
		if (!ok) { ol_log("colour map %s: not loaded", ol_level.cmaps[i].c_str()); }
		// The brightest is the first row of the picture and the last light level.
		for (int l = 0; l < 32; l++) { for (int c = 0; c < 256; c++) { s_cmaps[i][l * 256 + c] = ok ? p.px[(31 - l) * 256 + c] : c; } }
	}
}

const uint8_t* ol_render_light(int sector, int level) { return s_cmaps[cmap_of(ol_level.s[sector])] + std::clamp(level, 0, 31) * 256; }
const uint8_t (*ol_render_shades(int sector))[256]
{
	const int p = ol_level.s[sector].palette;
	return s_shade[p >= 0 && p < 8 ? p : 0];
}

const uint8_t* ol_render_palette(int sector)
{
	const int p = sector >= 0 ? ol_level.s[sector].palette : 0;
	return s_palettes[p >= 0 && p < 8 && p < int(ol_level.palettes.size()) ? p : 0];
}

// ---------------------------------------------------------------------------

static inline int row_of(float y) { return y <= 0 ? 0 : y >= s_height ? s_height : int(ceilf(y - 0.5f)); }
static const OlTexture* texture(int i) { return i >= 0 && ol_textures[i].image >= 0 ? &ol_textures[i] : nullptr; }
static bool placeholder(int i) { return i < 0 || ol_textures[i].placeholder; }

static OL_FAST uint8_t s_identity[256];

// One column of a wall. v: the texel at the middle of row y0; it falls by dv a row.
static void column(const OlImage& im, int u, float v, float dv, int x, int y0, int y1, const uint8_t* light, bool see_through)
{
	const uint8_t* tex = im.px + (size_t(u) << im.log_h);
	const uint32_t mask = (1u << im.log_h) - 1;
	if (!light) { light = s_identity; }
	v *= im.sv;
	dv *= im.sv;
	const float h = float(mask + 1);
	v -= floorf(v / h) * h;
	uint32_t at = uint32_t(v * 65536);
	const uint32_t step = uint32_t(int32_t(dv * 65536));
	uint8_t* out = s_display + y0 * s_width + x;
	if (!see_through)
	{
		for (int y = y0; y < y1; y++, out += s_width, at -= step) { *out = light[tex[(at >> 16) & mask]]; }
		return;
	}
	for (int y = y0; y < y1; y++, out += s_width, at -= step)
	{
		const uint8_t c = tex[(at >> 16) & mask];
		if (c >= 16) { *out = light[c]; }
		else if (c) { *out = s_shades[c][*out]; }
	}
}

static void sky(const OlPlane& p, const Window& w)
{
	const OlTexture* t = texture(p.tex);
	if (!t) { return; }
	const OlImage& im = ol_images[t->image];
	const float step = 200.f / s_height;
	const float yaw = s_camera.yaw / 360 * ol_level.parallax_x;
	const float pitch = -s_camera.pitch / 360 * ol_level.parallax_y;
	for (int x = w.x0; x <= w.x1; x++)
	{
		if (w.top[x] >= w.bot[x]) { continue; }
		const int u = int(floorf((p.ox + yaw + s_sky_table[x] * ol_level.parallax_x) * im.su)) & ((1 << im.log_w) - 1);
		const float v = im.h - 1 - (w.top[x] * step) - pitch - p.oy;
		column(im, u, v, step, x, w.top[x], w.bot[x], nullptr, false);
	}
}

// To 16.16; a step of more than half the range means nothing anyway.
static inline uint32_t fixed(float f) { return uint32_t(int32_t(std::clamp(f, -32767.f, 32767.f) * 65536)); }

// A floor or a ceiling, level or sloped, in the rows of `w`. For a plane,
// 1/z is linear on the screen; u and v are linear in z along a ray.
static void flat(const OlPlane& p, const Window& w)
{
	const OlTexture* t = texture(p.tex);
	if (!t) { return; }
	const OlImage& im = ol_images[t->image];
	const float height = p.at(s_camera.x, s_camera.z) - s_camera.y;  // the plane over the eye
	const float fx = s_rcfltState.focalLength, fy = s_rcfltState.focalLenAspect;
	const float cx = s_rcfltState.projOffsetX, cy = s_rcfltState.projOffsetY;
	// How the height, u and v change along the view's right and forward.
	const float hr = p.a * s_cos - p.b * s_sin, hf = p.a * s_sin + p.b * s_cos;
	const float ur = (p.ux * s_cos - p.uz * s_sin) * im.su, uf = (p.ux * s_sin + p.uz * s_cos) * im.su;
	const float vr = (p.vx * s_cos - p.vz * s_sin) * im.sv, vf = (p.vx * s_sin + p.vz * s_cos) * im.sv;
	const float size_u = float(1 << im.log_w), size_v = float(1 << im.log_h);
	float u0 = (p.ux * s_camera.x + p.uz * s_camera.z + p.u0) * im.su, v0 = (p.vx * s_camera.x + p.vz * s_camera.z + p.v0) * im.sv;
	u0 -= floorf(u0 / size_u) * size_u;
	v0 -= floorf(v0 / size_v) * size_v;
	const float per_u = 1 / size_u, per_v = 1 / size_v;
	const uint32_t mask_u = (1u << im.log_w) - 1, mask_v = (1u << im.log_h) - 1;
	const float rh = fabsf(height) < 0.01f ? (height < 0 ? -100.f : 100.f) : 1 / height;

	auto span = [&](int y, int x0, int x1) {  // x0 <= x < x1
		// height + z * (hr * sx + hf) = z * (cy - y) / fy
		const float base = ((cy - (y + 0.5f)) / fy - hf) * rh, slope = -hr / fx * rh;
		auto depth = [&](int x) { const float r = base + slope * (x - cx); return r > 0.0004f ? 1 / r : 2500.f; };
		uint8_t* out = s_display + y * s_width + x0;
		const int block = p.sloped ? 16 : 4096;
		float z = depth(x0);
		auto coord = [&](float r, float f, float o, int x, float depth_z) { return o + depth_z * (r * (x - cx) / fx + f); };
		float u = coord(ur, uf, u0, x0, z), v = coord(vr, vf, v0, x0, z);
		for (int x = x0; x < x1;)
		{
			const int n = std::min(block, x1 - x);
			const float z1 = p.sloped ? depth(x + n) : z;
			const float un = coord(ur, uf, u0, x + n, z1), vn = coord(vr, vf, v0, x + n, z1);
			// 16.16 in 32 bits: the chip has no instruction for more. Whole
			// pictures are taken off first, so that it fits.
			uint32_t ui = fixed(u - floorf(u * per_u) * size_u), vi = fixed(v - floorf(v * per_v) * size_v);
			const uint32_t du = fixed((un - u) / n), dv = fixed((vn - v) / n);
			const uint8_t* light = computeLighting(z, 0);
			if (!light) { light = s_identity; }
			for (int i = 0; i < n; i++, ui += du, vi += dv)
			{
				*out++ = light[im.px[(((ui >> 16) & mask_u) << im.log_h) | ((vi >> 16) & mask_v)]];
			}
			x += n;
			u = un;
			v = vn;
			z = z1;
		}
	};
	// Columns to rows: a row opens where a column first has it and is drawn
	// where a column no longer has it.
	static OL_FAST int16_t start[MAX_ROWS];
	int t1 = 0, b1 = 0;
	for (int x = w.x0; x <= w.x1 + 1; x++)
	{
		int t2 = 0, b2 = 0;
		if (x <= w.x1 && w.top[x] < w.bot[x]) { t2 = w.top[x]; b2 = w.bot[x]; }
		if (t1 >= b1) { t1 = b1 = t2; }
		if (t2 >= b2) { t2 = b2 = b1; }
		for (int y = t1; y < std::min(b1, t2); y++) { span(y, start[y], x); }
		for (int y = std::max(t1, b2); y < b1; y++) { span(y, start[y], x); }
		for (int y = t2; y < std::min(b2, t1); y++) { start[y] = x; }
		for (int y = std::max(t2, b1); y < b2; y++) { start[y] = x; }
		t1 = t2;
		b1 = b2;
	}
}

static Window window_new(int x0, int x1)
{
	const size_t n = x1 - x0 + 1;
	Window w = { x0, x1, nullptr, nullptr };
	if (s_arena_at + n * 2 > s_arena.size()) { return w; }
	w.top = s_arena.data() + s_arena_at - x0;
	w.bot = w.top + n;
	s_arena_at += n * 2;
	return w;
}

// Narrow to the columns that have a row. False: none has.
static bool window_trim(Window& w)
{
	if (!w.top) { return false; }
	while (w.x0 <= w.x1 && w.top[w.x0] >= w.bot[w.x0]) { w.x0++; }
	while (w.x0 <= w.x1 && w.top[w.x1] >= w.bot[w.x1]) { w.x1--; }
	return w.x0 <= w.x1;
}

static Edge edge(const OlPlane& p, const OlVertex& a, const OlVertex& b) { return { p.at(a.x, a.z), p.at(b.x, b.z) }; }

static void sprites(const OlSector& s, View& view, const Window& win, const float* depth);

static int cmap_of(const OlSector& s) { return s.cmap >= 0 && s.cmap < 8 ? s.cmap : 0; }

static const Setup& setup(int sector, int wall)
{
	int& at = s_setup_of[s_setup_first[sector] + wall];
	if (at >= 0) { return s_setups[at]; }
	at = int(s_setups.size());
	s_setup_used.push_back(s_setup_first[sector] + wall);
	s_setups.emplace_back();
	Setup& q = s_setups.back();
	const OlSector& s = ol_level.s[sector];
	const OlWall& w = s.w[wall];
	const OlVertex &a = s.v[w.v1], &b = s.v[w.v2];
	q.length = hypotf(b.x - a.x, b.z - a.z);
	q.floor = edge(s.floor, a, b);
	q.ceil = edge(s.ceil, a, b);
	int& n = q.n;
	n = 0;
	if (w.adjoin >= 0) { q.next[n++] = w.adjoin; }
	if (w.dadjoin >= 0) { q.next[n++] = w.dadjoin; }
	if (n == 2 && ol_level.s[q.next[0]].floor.y > ol_level.s[q.next[1]].floor.y) { std::swap(q.next[0], q.next[1]); }
	for (int k = 0; k < n; k++)
	{
		const OlSector& o = ol_level.s[q.next[k]];
		q.lo[k] = edge(o.floor, a, b);
		q.hi[k] = edge(o.ceil, a, b);
		// The sector behind draws the sky in the place of the wall's part.
		if (k == n - 1 && (o.flags & (SF_NO_WALLS | SF_SKY_TOP))) { q.hi[k] = { 1e6f, 1e6f }; }
		if (k == 0 && (o.flags & SF_SKY_BOTTOM)) { q.lo[k] = { -1e6f, -1e6f }; }
	}
	// The solid parts: under the first opening, between, over the last.
	q.parts = 0;
	auto band = [&](const OlPart& p, Edge anchor) { q.bands[q.parts++] = { anchor, &p, placeholder(p.tex) ? nullptr : texture(p.tex) }; };
	const Edge base = { s.floor.y, s.floor.y };
	if (!n) { band(w.mid, base); }
	else
	{
		band(w.bot, base);
		if (n == 2) { band(w.mid, q.hi[0]); }
		const OlSector& upper = ol_level.s[q.next[n - 1]];
		band(w.top, upper.ceil.sloped ? base : Edge{ upper.ceil.y, upper.ceil.y });
		// A part without a picture shows what is behind it, a shut one the middle picture.
		if (!q.bands[0].tex) { q.lo[0] = { -1e6f, -1e6f }; }
		if (!q.bands[q.parts - 1].tex) { q.hi[n - 1] = { 1e6f, 1e6f }; }
	}
	q.sign = w.sign.tex >= 0 && !placeholder(w.sign.tex) ? texture(w.sign.tex) : nullptr;
	return q;
}

static void draw(int index, const Window& win, int depth_level, float near_z)
{
	if (depth_level >= MAX_DEPTH || ol_render_stats.sectors >= MAX_VISITS) { return; }
	ol_render_stats.sectors++;
	ol_render_stats.depth = std::max(ol_render_stats.depth, depth_level + 1);
	OlSector& s = ol_level.s[index];
	View& view = s_views[index];
	const size_t arena = s_arena_at;
	const int first_out = s_curWallSeg;
	float* depth = s_depth[depth_level];

	if (view.frame != s_drawFrame)
	{
		view.frame = s_drawFrame;
		for (size_t i = 0; i < s.v.size(); i++)
		{
			const float x = s.v[i].x - s_camera.x, z = s.v[i].z - s_camera.z;
			view.v[i].x = x * s_cos - z * s_sin;
			view.v[i].z = x * s_sin + z * s_cos;
		}
		const uint32_t from = ol_clock();
		view.first = s_nextWall;
		for (WallCached& w : view.cached) { wall_process(&w); }
		view.count = s_nextWall - view.first;
		ol_render_time.clip += ol_clock() - from;
	}

	auto set_light = [&]() {
		const int cmap = cmap_of(s);
		s_colorMap = cmap == s_cmap_is ? s_cmap : s_cmaps[cmap];
		s_sectorAmbient = std::clamp(s.ambient, 0, MAX_LIGHT_LEVEL);
		s_scaledAmbient = (s_sectorAmbient >> 1) + (s_sectorAmbient >> 2) + (s_sectorAmbient >> 3);
	};
	set_light();

	s_windowMinX_Pixels = win.x0;
	s_windowMaxX_Pixels = win.x1;
	s_rcfltState.windowMinZ = near_z;
	RWallSegmentFloat* segs = &s_rcfltState.wallSegListDst[first_out];
	const uint32_t sort_from = ol_clock();
	const int count = view.count ? wall_mergeSort(segs, s_maxSegCount - first_out, view.first, view.count) : 0;
	s_curWallSeg += count;
	std::sort(segs, segs + count, [](const RWallSegmentFloat& a, const RWallSegmentFloat& b) { return a.wallX0 < b.wallX0; });
	ol_render_stats.segments += count;
	ol_render_time.clip += ol_clock() - sort_from;

	// Where no wall stands, the ceiling meets the floor at the horizon.
	Window ceil = window_new(win.x0, win.x1), floor = window_new(win.x0, win.x1);
	if (!floor.top) { s_arena_at = arena; return; }
	for (int x = win.x0; x <= win.x1; x++)
	{
		const int mid = std::clamp(s_screenYMidFlt, int(win.top[x]), std::max(int(win.top[x]), int(win.bot[x])));
		ceil.top[x] = win.top[x];
		ceil.bot[x] = floor.top[x] = mid;
		floor.bot[x] = win.bot[x];
		depth[x] = 1e9f;
	}

	static std::vector<Opening> openings;
	const size_t first_opening = openings.size();
	const float fy = s_rcfltState.focalLenAspect, mid_y = s_rcfltState.projOffsetY;
	const bool no_walls = s.flags & SF_NO_WALLS;

	const uint32_t walls_from = ol_clock();
	for (int i = 0; i < count; i++)
	{
		RWallSegmentFloat* seg = &segs[i];
		const OlWall& w = s.w[seg->srcWall->wall->id];
		const Setup& q = setup(index, seg->srcWall->wall->id);
		const float length = q.length;
		const Edge &fl = q.floor, &ce = q.ceil, *lo = q.lo, *hi = q.hi;
		const int* next = q.next;
		int n = q.n;
		const Band* bands = q.bands;
		const int parts = q.parts;
		const Edge base = { s.floor.y, s.floor.y };
		const OlTexture* sign = q.sign;

		Window win_k[2];
		for (int k = 0; k < n; k++)
		{
			win_k[k] = window_new(seg->wallX0, seg->wallX1);
			if (!win_k[k].top) { n = k; break; }
		}
		const float num = solveForZ_Numerator(seg);
		for (int x = seg->wallX0; x <= seg->wallX1; x++)
		{
			float dx = 0;
			const float z = std::max(0.01f, solveForZ(seg, x, num, &dx));
			const float t = std::clamp(seg->uCoord0 + (seg->orient == WORIENT_DZ_DX ? dx : z - seg->z0) * seg->uScale, 0.f, 1.f);
			const float scale = fy / z, texel = 8 * z / fy;
			const int top = win.top[x], bot = std::max(top, int(win.bot[x]));
			auto row = [&](float h) { return std::clamp(row_of(mid_y - (h - s_camera.y) * scale), top, bot); };
			const float hf = fl.at(t), hc = std::max(hf, ce.at(t));
			const int yf = row(hf), yc = row(hc);
			depth[x] = z;
			// Without walls the sky goes down to the horizon.
			if (!no_walls || n) { ceil.bot[x] = yc; floor.top[x] = yf; }

			const uint8_t* light = nullptr;
			bool lit = false;
			auto solid = [&](const Band& d, int y0, int y1) {
				if (y0 >= y1 || no_walls) { return; }
				if (!lit) { light = computeLighting(z, w.light); lit = true; }
				const OlTexture* pic = d.tex;
				const OlPart* part = d.part;
				Edge anchor = d.anchor;
				if (!pic) { part = &w.mid; pic = texture(w.mid.tex); anchor = base; }
				if (!pic) { return; }
				const OlImage& im = ol_images[pic->image];
				int u = int(floorf((t * length + part->x) * 8 * im.su)) & ((1 << im.log_w) - 1);
				if (w.flags & WF_FLIP) { u = (1 << im.log_w) - 1 - u; }
				auto v_at = [&](float from, float offset) { return (s_camera.y + (mid_y - (y0 + 0.5f)) / scale - from) * 8 + offset * 8; };
				column(im, u, v_at(anchor.at(t), part->y), texel, x, y0, y1, light, false);
				if (sign)
				{
					const OlImage& si = ol_images[sign->image];
					const float su = (t * length + part->x - w.sign.x) * 8;
					if (su >= 0 && su < si.w)
					{
						const float foot = anchor.at(t) - w.sign.y;
						const int s1 = std::min(y1, row(foot)), s0 = std::max(y0, row(foot + si.h / 8.f));
						if (s0 < s1)
						{
							const float v = (s_camera.y + (mid_y - (s0 + 0.5f)) / scale - foot) * 8;
							column(si, std::min(int(su * si.su), (1 << si.log_w) - 1), v, texel, x, s0, s1, light, true);
						}
					}
				}
			};
			if (!n) { solid(bands[0], yc, yf); continue; }
			int at = yf;  // upwards
			float floor_k = hf;
			for (int k = 0; k < n; k++)
			{
				const float l = std::clamp(lo[k].at(t), floor_k, hc), h = std::clamp(hi[k].at(t), l, hc);
				const int yl = row(l), yh = row(h);
				solid(bands[k], yl, at);
				win_k[k].top[x] = yh;
				win_k[k].bot[x] = yl;
				at = yh;
				floor_k = h;
			}
			solid(bands[parts - 1], yc, at);
		}
		for (int k = 0; k < n; k++)
		{
			if (window_trim(win_k[k]))
			{
				const int mid = (w.flags & WF_MID) && !placeholder(w.mid.tex) ? 1 : 0;
				openings.push_back({ first_out + i, next[k], win_k[k], mid, std::min(seg->z0, seg->z1) });
			}
		}
	}

	ol_render_time.walls += ol_clock() - walls_from;

	auto surface = [&](OlPlane& p, Window region, bool is_floor) {
		if (!window_trim(region)) { return; }
		if (s.flags & (is_floor ? SF_SKY_FLOOR : SF_SKY)) {
			const uint32_t from = ol_clock();
			sky(p, region);
			ol_render_time.sky += ol_clock() - from;
			return;
		}
		const int through = is_floor ? s.below() : s.above();
		if (through >= 0 && !((s.flags | ol_level.s[through].flags) & SF_WATER))
		{
			ol_render_stats.windows++;
			draw(through, region, depth_level + 1, near_z);
			set_light();
			return;
		}
		const uint32_t from = ol_clock();
		flat(p, region);
		ol_render_time.flats += ol_clock() - from;
	};
	surface(s.ceil, ceil, false);
	surface(s.floor, floor, true);

	for (size_t k = first_opening; k < openings.size(); k++)
	{
		const Opening o = openings[k];
		RWallSegmentFloat* seg = &s_rcfltState.wallSegListDst[o.segment];
		RWall* wall = seg->srcWall->wall;
		const int before = wall->drawFrame;
		wall->drawFrame = s_drawFrame;  // do not look back through it
		ol_render_stats.windows++;
		const size_t keep = openings.size();
		draw(o.next, o.win, depth_level + 1, o.z);
		openings.resize(keep);
		wall->drawFrame = before;
		set_light();
		if (depth_level + 1 < MAX_DEPTH)
		{
			for (int x = o.win.x0; x <= o.win.x1; x++)
			{
				if (o.win.top[x] < o.win.bot[x]) { depth[x] = std::max(depth[x], s_depth[depth_level + 1][x]); }
			}
		}
		if (!o.mid) { continue; }
		// The see-through picture in the opening.
		const OlWall& w = s.w[wall->id];
		const OlVertex &a = s.v[w.v1], &b = s.v[w.v2];
		const float length = hypotf(b.x - a.x, b.z - a.z);
		const OlTexture* pic = texture(w.mid.tex);
		if (!pic) { continue; }
		const OlImage& im = ol_images[pic->image];
		const Edge foot = edge(ol_level.s[o.next].floor, a, b), own = edge(s.floor, a, b);
		const float anchor = std::min(std::max(foot.a, own.a), std::max(foot.b, own.b));
		const float num = solveForZ_Numerator(seg);
		for (int x = o.win.x0; x <= o.win.x1; x++)
		{
			if (o.win.top[x] >= o.win.bot[x]) { continue; }
			float dx = 0;
			const float z = std::max(0.01f, solveForZ(seg, x, num, &dx));
			const float t = std::clamp(seg->uCoord0 + (seg->orient == WORIENT_DZ_DX ? dx : z - seg->z0) * seg->uScale, 0.f, 1.f);
			int u = int(floorf((t * length + w.mid.x) * 8 * im.su)) & ((1 << im.log_w) - 1);
			if (w.flags & WF_FLIP) { u = (1 << im.log_w) - 1 - u; }
			const float v = (s_camera.y + (mid_y - (o.win.top[x] + 0.5f)) * z / fy - anchor + w.mid.y) * 8;
			column(im, u, v, 8 * z / fy, x, o.win.top[x], o.win.bot[x], computeLighting(z, w.light), true);
		}
	}
	openings.resize(first_opening);

	const uint32_t sprites_from = ol_clock();
	sprites(s, view, win, depth);
	ol_render_time.sprites += ol_clock() - sprites_from;
	s_curWallSeg = first_out;
	s_arena_at = arena;
}

// The things of a sector that can be on the screen, the furthest first. The
// sector's light is set.
static void see_things(const OlSector& s, std::vector<Seen>& list)
{
	list.clear();
	const float cx = s_rcfltState.projOffsetX, cy = s_rcfltState.projOffsetY;
	for (const OlObject* p : s.objects)
	{
		const OlObject& o = *p;
		if (o.hidden || !o.item->sprite) { continue; }
		const float dx = o.x - s_camera.x, dz = o.z - s_camera.z, z = dx * s_sin + dz * s_cos;
		if (z < 1) { continue; }
		const OlSprite& sp = *o.item->sprite;
		if (o.chor < 0 || o.chor >= int(sp.chors.size())) { continue; }
		// Which side of it do we see? View 0 is the front, the next is from its left.
		const float to_camera = atan2f(-dx, -dz) * (180 / PI);
		const int dirs = sp.chors[o.chor].dirs;
		const int dir = ((int(lroundf((o.yaw - to_camera) / 360 * dirs)) % dirs) + dirs) % dirs;
		const int f = sp.frame(o.chor, dir, o.time, o.once);
		if (f < 0 || sp.frames[f].cell < 0) { continue; }
		const OlFrame& frame = sp.frames[f];
		const OlCell& cell = sp.cells[frame.cell];
		if (!cell.w || !cell.h) { continue; }
		Seen q;
		q.z = z;
		q.sx = s_rcfltState.focalLength / z / 16;
		q.sy = s_rcfltState.focalLenAspect / z / 16;
		q.left = cx + (dx * s_cos - dz * s_sin) * 16 * q.sx + frame.x * q.sx;
		const float right = q.left + cell.w * q.sx, up = cy - (o.y - s_camera.y) * 16 * q.sy + frame.y * q.sy;
		q.down = up + cell.h * q.sy;
		q.x0 = std::max(0, int(ceilf(q.left - 0.5f)));
		q.x1 = std::min(s_width - 1, int(ceilf(right - 0.5f)) - 1);
		if (q.x0 > q.x1 || q.down <= 0 || up >= s_height) { continue; }
		q.r0 = row_of(up);
		q.r1 = row_of(q.down);
		q.sprite = &sp;
		q.cell = &cell;
		q.light = computeLighting(z, 0);
		if (!q.light) { q.light = s_identity; }
		q.mirrored = frame.flags & 0x100;
		list.push_back(q);
	}
	std::stable_sort(list.begin(), list.end(), [](const Seen& a, const Seen& b) { return a.z > b.z; });
}

static void sprites(const OlSector& s, View& view, const Window& win, const float* depth)
{
	if (view.things_frame != s_drawFrame) { view.things_frame = s_drawFrame; see_things(s, view.things); }
	for (const Seen& q : view.things)
	{
		const int x0 = std::max(win.x0, q.x0), x1 = std::min(win.x1, q.x1);
		const OlCell& cell = *q.cell;
		static OL_FAST uint8_t pixels[1024];
		int have = -1;
		for (int x = x0; x <= x1; x++)
		{
			if (q.z >= depth[x]) { continue; }
			const int y0 = std::max(q.r0, int(win.top[x])), y1 = std::min(q.r1, int(win.bot[x]));
			if (y0 >= y1) { continue; }
			int c = std::clamp(int((x + 0.5f - q.left) / q.sx), 0, cell.w - 1);
			if (q.mirrored) { c = cell.w - 1 - c; }
			if (c != have) { q.sprite->column(cell, c, pixels); have = c; }
			const uint32_t step = uint32_t(65536 / q.sy);
			uint32_t at = uint32_t(std::max(0.f, (q.down - (y0 + 0.5f)) / q.sy) * 65536);
			uint8_t* out = s_display + y0 * s_width + x;
			for (int y = y0; y < y1; y++, out += s_width, at -= step)
			{
				const uint32_t v = at >> 16;
				if (v >= uint32_t(cell.h)) { continue; }
				const uint8_t p = pixels[v];
				if (p >= 16) { *out = q.light[p]; }
				else if (p) { *out = s_shades[p][*out]; }
			}
		}
		ol_render_stats.sprites += have >= 0;
	}
}

void ol_render(uint8_t* pixels, const OlCamera& camera)
{
	ol_render_stats = {};
	ol_render_time = {};
	const uint32_t from = ol_clock();
	if (camera.sector < 0) { return; }
	for (int i = 0; i < 256; i++) { s_identity[i] = i; }
	s_camera = camera;
	s_display = pixels;
	s_sin = sinf(camera.yaw * PI / 180);
	s_cos = cosf(camera.yaw * PI / 180);
	computeCameraTransform(nullptr, camera.pitch / 360 * 16384, camera.yaw / 360 * 16384, camera.x, camera.y, camera.z);
	const int palette = ol_level.s[camera.sector].palette;
	const int cmap = cmap_of(ol_level.s[camera.sector]);
	if (cmap != s_cmap_is) { memcpy(s_cmap, s_cmaps[cmap], sizeof(s_cmap)); s_cmap_is = cmap; }
	s_shades = s_shade[palette >= 0 && palette < 8 ? palette : 0];
	if (ol_render_clear >= 0) { memset(pixels, ol_render_clear, size_t(s_width) * s_height); }
	s_drawFrame++;
	s_nextWall = s_curWallSeg = 0;
	s_arena_at = 0;
	// Only the entries of the last picture are to be forgotten.
	for (int i : s_setup_used) { s_setup_of[i] = -1; }
	s_setup_used.clear();
	s_setups.clear();
	Window all = window_new(0, s_width - 1);
	for (int x = 0; x < s_width; x++) { all.top[x] = 0; all.bot[x] = s_height; }
	draw(camera.sector, all, 0, 0);
	ol_render_time.all = ol_clock() - from;
}
