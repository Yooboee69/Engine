/**************************************************************************/
/*  test_texture_core.cpp                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone test (no engine needed):
//   g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I.. test_texture_core.cpp -o t && ./t

#include "texture_core.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace TextureCore;

static int checks = 0, failures = 0;

#define CHECK(cond)                                                     \
	do {                                                                \
		checks++;                                                       \
		if (!(cond)) {                                                  \
			failures++;                                                 \
			std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
		}                                                               \
	} while (0)

static void set_px(Layer &l, int x, int y, int r, int g, int b, int a) {
	uint8_t *p = l.px(x, y);
	p[0] = (uint8_t)r;
	p[1] = (uint8_t)g;
	p[2] = (uint8_t)b;
	p[3] = (uint8_t)a;
}

static bool is_px(const Layer &l, int x, int y, int r, int g, int b, int a) {
	const uint8_t *p = l.px(x, y);
	return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

static int count_alpha(const Layer &l) {
	int n = 0;
	for (int y = 0; y < l.height; y++) {
		for (int x = 0; x < l.width; x++) {
			if (l.px(x, y)[3] != 0) {
				n++;
			}
		}
	}
	return n;
}

static bool painted(const Layer &l, int x, int y) {
	return l.in_bounds(x, y) && l.px(x, y)[3] != 0;
}

static Brush hard_brush(float radius, int r, int g, int b) {
	Brush br;
	br.radius = radius;
	br.hardness = 1.0f;
	br.opacity = 1.0f;
	br.r = (uint8_t)r;
	br.g = (uint8_t)g;
	br.b = (uint8_t)b;
	return br;
}

static Brush pixel_brush(float radius, int r, int g, int b) {
	Brush br = hard_brush(radius, r, g, b);
	br.pixel_art = true;
	return br;
}

// ---------------------------------------------------------------------------------------------

static void test_rect() {
	Rect a = Rect::make(0, 0, 4, 4), b = Rect::make(2, 2, 4, 4);
	CHECK(a.united(b) == Rect::make(0, 0, 6, 6));
	CHECK(a.intersected(b) == Rect::make(2, 2, 2, 2));
	CHECK(a.intersected(Rect::make(10, 10, 2, 2)).empty());
	CHECK(Rect().united(b) == b);
	CHECK(a.united(Rect()) == a);
	CHECK(Rect::make(0, 0, 0, 5).empty());
}

static void test_blend() {
	uint8_t dst[4] = { 0, 0, 0, 0 };
	const uint8_t red[4] = { 255, 0, 0, 255 };
	blend_pixel(dst, red, BLEND_NORMAL, 1.0f);
	CHECK(dst[0] == 255 && dst[1] == 0 && dst[2] == 0 && dst[3] == 255);

	// Opacity 0 and fully transparent sources leave the destination alone.
	uint8_t d2[4] = { 10, 20, 30, 255 };
	blend_pixel(d2, red, BLEND_NORMAL, 0.0f);
	CHECK(d2[0] == 10 && d2[1] == 20 && d2[2] == 30 && d2[3] == 255);
	const uint8_t clear[4] = { 255, 255, 255, 0 };
	blend_pixel(d2, clear, BLEND_NORMAL, 1.0f);
	CHECK(d2[0] == 10 && d2[3] == 255);

	// Half-transparent red over opaque blue (normal): 50/50 mix.
	uint8_t d3[4] = { 0, 0, 255, 255 };
	const uint8_t half_red[4] = { 255, 0, 0, 128 };
	blend_pixel(d3, half_red, BLEND_NORMAL, 1.0f);
	CHECK(d3[3] == 255);
	CHECK(std::abs(d3[0] - 128) <= 1 && std::abs(d3[2] - 127) <= 1);

	// Multiply, screen, add, overlay on opaque gray backdrops.
	uint8_t m[4] = { 128, 128, 128, 255 };
	blend_pixel(m, red, BLEND_MULTIPLY, 1.0f);
	CHECK(m[0] == 128 && m[1] == 0 && m[2] == 0);
	uint8_t s[4] = { 128, 128, 128, 255 };
	blend_pixel(s, red, BLEND_SCREEN, 1.0f);
	CHECK(s[0] == 255 && s[1] == 128 && s[2] == 128);
	uint8_t ad[4] = { 200, 100, 0, 255 };
	const uint8_t add_src[4] = { 100, 100, 100, 255 };
	blend_pixel(ad, add_src, BLEND_ADD, 1.0f);
	CHECK(ad[0] == 255 && ad[1] == 200 && ad[2] == 100); // clamped at 255
	CHECK(blend_channel(BLEND_OVERLAY, 0.25f, 0.5f) == 0.25f); // dark backdrop: 2*b*s
	CHECK(std::fabs(blend_channel(BLEND_OVERLAY, 0.75f, 0.5f) - 0.75f) < 1e-6f); // light backdrop
	CHECK(blend_channel(BLEND_NORMAL, 0.3f, 0.9f) == 0.9f);
	// Mid-value sources: red (255) and 0 hide the product terms, so check these too.
	uint8_t s2[4] = { 128, 128, 128, 255 };
	const uint8_t mid[4] = { 128, 128, 128, 255 };
	blend_pixel(s2, mid, BLEND_SCREEN, 1.0f); // 0.502 + 0.502 - 0.252 = 0.752
	CHECK(s2[0] == 192 && s2[1] == 192 && s2[2] == 192);
	CHECK(std::fabs(blend_channel(BLEND_SCREEN, 0.5f, 0.5f) - 0.75f) < 1e-6f);
	CHECK(std::fabs(blend_channel(BLEND_MULTIPLY, 0.5f, 0.5f) - 0.25f) < 1e-6f);
	// Overlay chooses its branch by the BACKDROP: backdrop 0.75, source 0.25 -> 1 - 2*0.25*0.75.
	CHECK(std::fabs(blend_channel(BLEND_OVERLAY, 0.75f, 0.25f) - 0.625f) < 1e-6f);
	CHECK(std::fabs(blend_channel(BLEND_OVERLAY, 0.25f, 0.75f) - 0.375f) < 1e-6f);

	// Layer opacity scales the source alpha.
	uint8_t o[4] = { 0, 0, 0, 0 };
	blend_pixel(o, red, BLEND_NORMAL, 0.5f);
	CHECK(o[3] == 128 && o[0] == 255);
}

static void test_composite() {
	std::vector<Layer> ls(2);
	ls[0].resize(4, 4);
	ls[1].resize(4, 4);
	set_px(ls[0], 1, 1, 0, 0, 255, 255);
	set_px(ls[1], 1, 1, 255, 0, 0, 255);
	set_px(ls[1], 2, 2, 0, 255, 0, 255);
	std::vector<uint8_t> out(4 * 4 * 4, 0xAB);

	composite_region(ls, 4, 4, Rect::make(1, 1, 2, 2), out.data());
	const uint8_t *p = &out[(1 * 4 + 1) * 4];
	CHECK(p[0] == 255 && p[1] == 0 && p[2] == 0 && p[3] == 255); // top layer wins
	const uint8_t *q = &out[(2 * 4 + 2) * 4];
	CHECK(q[0] == 0 && q[1] == 255 && q[3] == 255);
	CHECK(out[0] == 0xAB); // outside the region is untouched

	ls[1].visible = false;
	composite_region(ls, 4, 4, Rect::make(0, 0, 4, 4), out.data());
	CHECK(out[(1 * 4 + 1) * 4 + 2] == 255 && out[(1 * 4 + 1) * 4] == 0); // only the bottom layer now
	CHECK(out[(2 * 4 + 2) * 4 + 3] == 0);

	composite_region(ls, 4, 4, Rect::make(-5, -5, 100, 100), out.data()); // oversized region is clipped
	CHECK(out[3] == 0);
}

static void test_brush() {
	Layer l;
	l.resize(16, 16);
	Brush br = hard_brush(3.0f, 200, 100, 50);
	Rect r = stamp_clipped(l, 8.0f, 8.0f, br);
	CHECK(!r.empty());
	CHECK(is_px(l, 8, 8, 200, 100, 50, 255));
	CHECK(is_px(l, 7, 7, 200, 100, 50, 255));
	CHECK(!painted(l, 8, 13)); // outside the radius
	CHECK(!painted(l, 0, 0));

	// Opacity builds alpha; the eraser takes it away again.
	Layer o;
	o.resize(8, 8);
	Brush half = hard_brush(2.0f, 255, 255, 255);
	half.opacity = 0.5f;
	stamp_clipped(o, 4.0f, 4.0f, half);
	CHECK(o.px(4, 4)[3] == 128);
	stamp_clipped(o, 4.0f, 4.0f, half);
	CHECK(o.px(4, 4)[3] == 192); // alpha 128/255 first, then 0.5 + 0.50196*0.5 = 0.75098 -> 191.5 rounds to 192
	Brush eraser = hard_brush(2.0f, 0, 0, 0);
	eraser.erase = true;
	stamp_clipped(o, 4.0f, 4.0f, eraser);
	CHECK(o.px(4, 4)[3] == 0);

	// Soft edge: strength never increases with distance.
	Brush soft;
	soft.radius = 10.0f;
	soft.hardness = 0.2f;
	float prev = 2.0f;
	for (float d = 0.0f; d <= 11.0f; d += 0.25f) {
		const float s = brush_strength(soft, d);
		CHECK(s <= prev + 1e-6f);
		prev = s;
	}
	CHECK(brush_strength(soft, 0.0f) == 1.0f);
	CHECK(brush_strength(soft, 10.5f) == 0.0f);
	Brush zero;
	zero.radius = 0.0f;
	CHECK(brush_strength(zero, 0.0f) == 0.0f);

	// Off-canvas and degenerate canvases do not crash.
	Layer small;
	small.resize(1, 1);
	CHECK(!stamp_clipped(small, 0.5f, 0.5f, hard_brush(3.0f, 1, 2, 3)).empty());
	CHECK(small.px(0, 0)[3] == 255);
	Layer empty;
	CHECK(stamp_clipped(empty, 0.0f, 0.0f, br).empty());
	Layer far;
	far.resize(8, 8);
	CHECK(stamp_clipped(far, 500.0f, 500.0f, br).empty());
	CHECK(stamp_clipped(far, -500.0f, -500.0f, br).empty());
	CHECK(count_alpha(far) == 0);
}

static void test_pixel_brush() {
	Layer l;
	l.resize(16, 16);
	// radius 1.5 -> a 3x3 square centred on the pixel under the cursor.
	stamp_clipped(l, 5.5f, 5.5f, pixel_brush(1.5f, 9, 8, 7));
	CHECK(count_alpha(l) == 9);
	for (int y = 4; y <= 6; y++) {
		for (int x = 4; x <= 6; x++) {
			CHECK(is_px(l, x, y, 9, 8, 7, 255)); // hard: no antialiasing
		}
	}
	// Even size: 2x2.
	Layer e;
	e.resize(16, 16);
	stamp_clipped(e, 8.0f, 8.0f, pixel_brush(1.0f, 1, 1, 1));
	CHECK(count_alpha(e) == 4);
	CHECK(painted(e, 7, 7) && painted(e, 8, 8) && !painted(e, 9, 9));

	// A pixel-art stroke has no gaps: one pixel per step along the dominant axis.
	Layer s;
	s.resize(16, 16);
	stroke_segment(s, 0.5f, 0.5f, 7.5f, 3.5f, pixel_brush(0.5f, 255, 255, 255), false);
	CHECK(count_alpha(s) == 8);
	for (int x = 0; x <= 7; x++) {
		int col = 0;
		for (int y = 0; y < 16; y++) {
			col += painted(s, x, y) ? 1 : 0;
		}
		CHECK(col == 1);
	}
	CHECK(painted(s, 0, 0) && painted(s, 7, 3));

	// Exact pixels of a few lines (golden values; each is a valid Bresenham line: 8-connected, one pixel
	// per major-axis step, both end points hit). The tie-break on exact half-pixel positions is pinned.
	struct Golden {
		int x0, y0, x1, y1;
		std::vector<std::pair<int, int>> px;
	};
	const Golden goldens[] = {
		{ 0, 0, 4, 2, { { 0, 0 }, { 1, 1 }, { 2, 1 }, { 3, 2 }, { 4, 2 } } },
		{ 0, 0, 2, 4, { { 0, 0 }, { 1, 1 }, { 1, 2 }, { 2, 3 }, { 2, 4 } } },
		{ 0, 0, 6, 2, { { 0, 0 }, { 1, 0 }, { 2, 1 }, { 3, 1 }, { 4, 1 }, { 5, 2 }, { 6, 2 } } },
		{ 0, 6, 6, 0, { { 0, 6 }, { 1, 5 }, { 2, 4 }, { 3, 3 }, { 4, 2 }, { 5, 1 }, { 6, 0 } } },
	};
	for (const Golden &g : goldens) {
		Layer gl;
		gl.resize(12, 12);
		stroke_segment(gl, g.x0 + 0.5f, g.y0 + 0.5f, g.x1 + 0.5f, g.y1 + 0.5f, pixel_brush(0.5f, 255, 255, 255), false);
		CHECK(count_alpha(gl) == (int)g.px.size());
		for (const std::pair<int, int> &q : g.px) {
			CHECK(painted(gl, q.first, q.second));
		}
	}

	// A single click (no movement) still paints.
	Layer c;
	c.resize(8, 8);
	stroke_segment(c, 3.5f, 3.5f, 3.5f, 3.5f, pixel_brush(0.5f, 1, 1, 1), false);
	CHECK(count_alpha(c) == 1 && painted(c, 3, 3));
}

static void test_symmetry() {
	const int W = 16;
	Layer l;
	l.resize(W, W);
	PaintOptions o;
	Brush b = pixel_brush(0.5f, 255, 0, 0);

	o.symmetry = SYM_MIRROR_X;
	paint_stroke(l, 2.5f, 3.5f, 2.5f, 3.5f, b, o);
	CHECK(count_alpha(l) == 2 && painted(l, 2, 3) && painted(l, W - 1 - 2, 3));

	Layer ly;
	ly.resize(W, W);
	o.symmetry = SYM_MIRROR_Y;
	paint_stroke(ly, 2.5f, 3.5f, 2.5f, 3.5f, b, o);
	CHECK(count_alpha(ly) == 2 && painted(ly, 2, 3) && painted(ly, 2, W - 1 - 3));

	Layer lb;
	lb.resize(W, W);
	o.symmetry = SYM_MIRROR_BOTH;
	paint_stroke(lb, 2.5f, 3.5f, 2.5f, 3.5f, b, o);
	CHECK(count_alpha(lb) == 4);
	CHECK(painted(lb, 2, 3) && painted(lb, 13, 3) && painted(lb, 2, 12) && painted(lb, 13, 12));

	// A longer stroke stays mirror-symmetric pixel for pixel.
	Layer ls;
	ls.resize(W, W);
	o.symmetry = SYM_MIRROR_X;
	paint_stroke(ls, 1.5f, 1.5f, 6.5f, 11.5f, b, o);
	for (int y = 0; y < W; y++) {
		for (int x = 0; x < W; x++) {
			CHECK(painted(ls, x, y) == painted(ls, W - 1 - x, y));
		}
	}

	// 4-way radial: the painted set is invariant under a quarter turn (x, y) -> (W-1-y, x).
	Layer lr;
	lr.resize(W, W);
	o.symmetry = SYM_RADIAL;
	o.radial_count = 4;
	paint_stroke(lr, 2.5f, 3.5f, 2.5f, 3.5f, b, o);
	CHECK(count_alpha(lr) == 4);
	CHECK(painted(lr, 12, 2));
	for (int y = 0; y < W; y++) {
		for (int x = 0; x < W; x++) {
			if (painted(lr, x, y)) {
				CHECK(painted(lr, W - 1 - y, x));
			}
		}
	}
	CHECK(symmetry_transforms(o).size() == 4);
	o.radial_count = 1;
	CHECK(symmetry_transforms(o).size() == 1);
	o.symmetry = SYM_NONE;
	CHECK(symmetry_transforms(o).size() == 1);

	// Forward and inverse transforms are inverses.
	Xform t;
	t.mx = true;
	t.angle = 1.234;
	double x, y, bx, by;
	xform_point(t, 3.3, 5.7, 16, 16, x, y);
	xform_point_inverse(t, x, y, 16, 16, bx, by);
	CHECK(std::fabs(bx - 3.3) < 1e-9 && std::fabs(by - 5.7) < 1e-9);
}

static void test_wrap() {
	Layer w;
	w.resize(16, 16);
	Brush b = hard_brush(2.0f, 255, 255, 255);
	stamp_wrapped(w, 0.5f, 5.5f, b, true);
	CHECK(painted(w, 0, 5) && painted(w, 15, 5)); // spilled over to the right edge
	Layer n;
	n.resize(16, 16);
	stamp_wrapped(n, 0.5f, 5.5f, b, false);
	CHECK(painted(n, 0, 5) && !painted(n, 15, 5));

	// Corner: the paint appears in all four corners.
	Layer c;
	c.resize(16, 16);
	stamp_wrapped(c, 0.0f, 0.0f, b, true);
	CHECK(painted(c, 0, 0) && painted(c, 15, 0) && painted(c, 0, 15) && painted(c, 15, 15));

	// A stroke across the seam stays seamless: left and right edge columns match in coverage.
	Layer s;
	s.resize(16, 16);
	paint_stroke(s, 14.5f, 8.5f, 17.5f, 8.5f, pixel_brush(0.5f, 255, 255, 255), PaintOptions());
	CHECK(count_alpha(s) == 2); // without wrap it is cut off at the edge: x=14,15 only
	PaintOptions wo;
	wo.wrap = true;
	Layer s2;
	s2.resize(16, 16);
	paint_stroke(s2, 14.5f, 8.5f, 17.5f, 8.5f, pixel_brush(0.5f, 255, 255, 255), wo);
	CHECK(count_alpha(s2) == 4 && painted(s2, 0, 8) && painted(s2, 1, 8));

	CHECK(wrap_coord(-1, 16) == 15 && wrap_coord(16, 16) == 0 && wrap_coord(33, 16) == 1 && wrap_coord(-17, 16) == 15);
	CHECK(floor_div(-1, 16) == -1 && floor_div(15, 16) == 0 && floor_div(16, 16) == 1 && floor_div(-16, 16) == -1 && floor_div(-17, 16) == -2);

	// A brush far bigger than the canvas does not hang or overflow.
	Layer big;
	big.resize(8, 8);
	stamp_wrapped(big, 4.0f, 4.0f, hard_brush(500.0f, 1, 2, 3), true);
	CHECK(count_alpha(big) == 64);
}

static void test_fill() {
	Document d;
	d.init(8, 8);
	Layer &l = d.layers[0];
	for (int y = 0; y < 8; y++) {
		set_px(l, 4, y, 255, 255, 255, 255); // vertical wall
	}
	FillStyle fs;
	fs.r = 255;
	fs.g = 0;
	fs.b = 0;
	PaintOptions po;
	Rect r = d.flood_fill(0, 0, fs, po);
	CHECK(!r.empty());
	for (int y = 0; y < 8; y++) {
		for (int x = 0; x < 4; x++) {
			CHECK(is_px(l, x, y, 255, 0, 0, 255));
		}
		CHECK(is_px(l, 4, y, 255, 255, 255, 255)); // wall untouched
		for (int x = 5; x < 8; x++) {
			CHECK(l.px(x, y)[3] == 0); // other side untouched (contiguous)
		}
	}

	// Global mode fills both sides.
	d.undo();
	fs.contiguous = false;
	d.flood_fill(0, 0, fs, po);
	CHECK(is_px(l, 6, 3, 255, 0, 0, 255) && is_px(l, 1, 1, 255, 0, 0, 255) && is_px(l, 4, 0, 255, 255, 255, 255));

	// Tolerance.
	Document t;
	t.init(4, 1);
	set_px(t.layers[0], 0, 0, 10, 10, 10, 255);
	set_px(t.layers[0], 1, 0, 12, 12, 12, 255);
	set_px(t.layers[0], 2, 0, 20, 20, 20, 255);
	set_px(t.layers[0], 3, 0, 10, 10, 10, 255);
	FillStyle f2;
	f2.r = 0;
	f2.g = 255;
	f2.b = 0;
	f2.tolerance = 1;
	t.flood_fill(0, 0, f2, po);
	CHECK(is_px(t.layers[0], 0, 0, 0, 255, 0, 255) && is_px(t.layers[0], 1, 0, 12, 12, 12, 255));
	t.undo();
	f2.tolerance = 2;
	t.flood_fill(0, 0, f2, po);
	CHECK(is_px(t.layers[0], 1, 0, 0, 255, 0, 255) && is_px(t.layers[0], 2, 0, 20, 20, 20, 255) && is_px(t.layers[0], 3, 0, 10, 10, 10, 255));

	// Wrap-around: walls at x=3 and x=6 split an 8-wide row into [4,5] and [7,0,1,2].
	Document w;
	w.init(8, 2);
	for (int y = 0; y < 2; y++) {
		set_px(w.layers[0], 3, y, 255, 255, 255, 255);
		set_px(w.layers[0], 6, y, 255, 255, 255, 255);
	}
	FillStyle f3;
	f3.r = 9;
	f3.g = 9;
	f3.b = 9;
	PaintOptions nowrap;
	w.flood_fill(0, 0, f3, nowrap);
	CHECK(painted(w.layers[0], 0, 0) && painted(w.layers[0], 2, 0) && w.layers[0].px(7, 0)[3] == 0);
	w.undo();
	PaintOptions wrap;
	wrap.wrap = true;
	w.flood_fill(0, 0, f3, wrap);
	CHECK(is_px(w.layers[0], 7, 0, 9, 9, 9, 255) && is_px(w.layers[0], 0, 0, 9, 9, 9, 255) && w.layers[0].px(4, 0)[3] == 0);

	// Fully transparent pixels match each other even when their invisible colours differ.
	Document tr;
	tr.init(4, 1);
	set_px(tr.layers[0], 1, 0, 9, 9, 9, 0);
	set_px(tr.layers[0], 2, 0, 200, 100, 50, 0);
	FillStyle f4;
	f4.r = 1;
	f4.g = 2;
	f4.b = 3;
	f4.tolerance = 0;
	tr.flood_fill(0, 0, f4, po);
	for (int x = 0; x < 4; x++) {
		CHECK(is_px(tr.layers[0], x, 0, 1, 2, 3, 255));
	}
	// ...but a transparent seed does not leak into opaque pixels.
	Document tr2;
	tr2.init(3, 1);
	set_px(tr2.layers[0], 1, 0, 9, 9, 9, 255);
	tr2.flood_fill(0, 0, f4, po);
	CHECK(is_px(tr2.layers[0], 0, 0, 1, 2, 3, 255) && is_px(tr2.layers[0], 1, 0, 9, 9, 9, 255) && tr2.layers[0].px(2, 0)[3] == 0);

	// Seed outside the canvas does nothing.
	Document e;
	e.init(4, 4);
	CHECK(e.flood_fill(-1, 0, FillStyle(), po).empty());
	CHECK(e.flood_fill(99, 99, FillStyle(), po).empty());
	CHECK(!e.can_undo());

	// Mirror symmetry fills the mirrored region too.
	Document m;
	m.init(8, 8);
	for (int y = 0; y < 8; y++) {
		set_px(m.layers[0], 2, y, 255, 255, 255, 255);
		set_px(m.layers[0], 5, y, 255, 255, 255, 255);
	}
	PaintOptions mo;
	mo.symmetry = SYM_MIRROR_X;
	m.flood_fill(0, 0, f3, mo);
	CHECK(painted(m.layers[0], 0, 0) && painted(m.layers[0], 7, 0) && m.layers[0].px(3, 0)[3] == 0);
}

static void test_shapes() {
	PaintOptions po;
	ShapeStyle st;
	st.r = 255;
	st.g = 255;
	st.b = 255;

	Document d;
	d.init(10, 10);
	st.filled = true;
	d.draw_rect(2, 2, 5, 4, st, po);
	CHECK(count_alpha(d.layers[0]) == 12);
	CHECK(painted(d.layers[0], 2, 2) && painted(d.layers[0], 5, 4) && !painted(d.layers[0], 6, 4));
	d.undo();
	st.filled = false;
	st.thickness = 1;
	d.draw_rect(2, 2, 5, 4, st, po);
	CHECK(count_alpha(d.layers[0]) == 10); // 12 minus the 2 inner pixels
	CHECK(!painted(d.layers[0], 3, 3) && !painted(d.layers[0], 4, 3) && painted(d.layers[0], 3, 2));
	d.undo();
	d.draw_rect(5, 4, 2, 2, st, po); // corners in any order
	CHECK(count_alpha(d.layers[0]) == 10);
	d.undo();

	d.draw_line(1, 1, 6, 1, st, po);
	CHECK(count_alpha(d.layers[0]) == 6);
	d.undo();
	d.draw_line(0, 0, 5, 5, st, po);
	CHECK(count_alpha(d.layers[0]) == 6);
	for (int i = 0; i <= 5; i++) {
		CHECK(painted(d.layers[0], i, i));
	}
	d.undo();
	st.thickness = 3;
	d.draw_line(1, 5, 8, 5, st, po);
	CHECK(count_alpha(d.layers[0]) == 10 * 3); // brush size 3 centred on both end points: x 0..9, y 4..6
	d.undo();
	st.thickness = 1;

	// Ellipse: symmetric in x and y, and the outline is a subset of the filled shape.
	Document e;
	e.init(16, 16);
	st.filled = true;
	e.draw_ellipse(0, 0, 7, 7, st, po);
	const Layer filled = e.layers[0];
	const int n = count_alpha(filled);
	CHECK(n > 40 && n < 56);
	for (int y = 0; y < 8; y++) {
		for (int x = 0; x < 8; x++) {
			CHECK(painted(filled, x, y) == painted(filled, 7 - x, y));
			CHECK(painted(filled, x, y) == painted(filled, x, 7 - y));
		}
	}
	e.undo();
	st.filled = false;
	e.draw_ellipse(0, 0, 7, 7, st, po);
	const int outline = count_alpha(e.layers[0]);
	CHECK(outline > 0 && outline < n);
	for (int y = 0; y < 16; y++) {
		for (int x = 0; x < 16; x++) {
			if (painted(e.layers[0], x, y)) {
				CHECK(painted(filled, x, y));
			}
		}
	}
	CHECK(!painted(e.layers[0], 3, 3)); // hollow centre

	// Eraser style removes pixels.
	Document er;
	er.init(4, 4);
	st.filled = true;
	er.draw_rect(0, 0, 3, 3, st, po);
	CHECK(count_alpha(er.layers[0]) == 16);
	ShapeStyle es = st;
	es.erase = true;
	er.draw_rect(1, 1, 2, 2, es, po);
	CHECK(count_alpha(er.layers[0]) == 12);

	// Shapes may reach outside the canvas without crashing; wrap puts them on the other side.
	Document o;
	o.init(8, 8);
	o.draw_rect(-3, 2, 1, 3, st, po);
	CHECK(count_alpha(o.layers[0]) == 2 * 2);
	o.undo();
	PaintOptions wo;
	wo.wrap = true;
	o.draw_rect(-3, 2, 1, 3, st, wo);
	CHECK(count_alpha(o.layers[0]) == 5 * 2 && painted(o.layers[0], 6, 2));

	// Symmetric rectangle.
	Document sy;
	sy.init(10, 10);
	PaintOptions so;
	so.symmetry = SYM_MIRROR_BOTH;
	sy.draw_rect(0, 0, 1, 1, st, so);
	CHECK(count_alpha(sy.layers[0]) == 16);
}

static void test_sampling() {
	Document d;
	d.init(4, 4);
	set_px(d.layers[0], 1, 1, 10, 20, 30, 255);
	d.add_layer("top");
	set_px(d.layers[1], 1, 1, 200, 0, 0, 255);
	Color a = d.sample_active(1, 1);
	CHECK(a.r == 200 && a.g == 0 && a.a == 255);
	d.set_active(0);
	a = d.sample_active(1, 1);
	CHECK(a.r == 10 && a.g == 20 && a.b == 30);
	Color all = d.sample_all(1, 1);
	CHECK(all.r == 200 && all.a == 255); // top layer wins in the composite
	CHECK(d.sample_active(-1, 0).a == 0 && d.sample_all(9, 9).a == 0);
}

static void test_adjustments() {
	Layer l;
	l.resize(2, 1);
	set_px(l, 0, 0, 255, 0, 0, 255);
	set_px(l, 1, 0, 77, 88, 99, 0); // fully transparent: must be left alone
	Layer orig = l;

	adjust_invert(l);
	CHECK(is_px(l, 0, 0, 0, 255, 255, 255) && is_px(l, 1, 0, 77, 88, 99, 0));
	adjust_invert(l);
	CHECK(l.rgba == orig.rgba);

	Layer g = orig;
	adjust_grayscale(g);
	CHECK(g.px(0, 0)[0] == g.px(0, 0)[1] && g.px(0, 0)[1] == g.px(0, 0)[2]);
	CHECK(g.px(0, 0)[0] == 76); // 0.299 * 255
	CHECK(is_px(g, 1, 0, 77, 88, 99, 0));

	Layer b;
	b.resize(1, 1);
	set_px(b, 0, 0, 100, 100, 100, 255);
	adjust_brightness_contrast(b, 0.2f, 0.0f);
	CHECK(is_px(b, 0, 0, 151, 151, 151, 255));
	Layer id;
	id.resize(1, 1);
	set_px(id, 0, 0, 37, 99, 200, 255);
	const std::vector<uint8_t> before = id.rgba;
	adjust_brightness_contrast(id, 0.0f, 0.0f);
	CHECK(id.rgba == before); // no change = exact identity
	set_px(id, 0, 0, 128, 128, 128, 255);
	adjust_brightness_contrast(id, 0.0f, 1.0f); // contrast doubles the distance from mid gray
	CHECK(std::abs(id.px(0, 0)[0] - 128) <= 1);
	set_px(id, 0, 0, 200, 55, 128, 255);
	adjust_brightness_contrast(id, 0.0f, 1.0f);
	CHECK(id.px(0, 0)[0] == 255 && id.px(0, 0)[1] == 0); // pushed apart and clamped
	set_px(id, 0, 0, 192, 64, 128, 255);
	adjust_brightness_contrast(id, 0.0f, 1.0f);
	CHECK(id.px(0, 0)[0] == 255 && id.px(0, 0)[1] == 1 && id.px(0, 0)[2] == 129); // exact values

	Layer h;
	h.resize(1, 1);
	set_px(h, 0, 0, 255, 0, 0, 255);
	adjust_hue_saturation(h, 120.0f, 0.0f);
	CHECK(is_px(h, 0, 0, 0, 255, 0, 255));
	adjust_hue_saturation(h, 120.0f, 0.0f);
	CHECK(is_px(h, 0, 0, 0, 0, 255, 255));
	adjust_hue_saturation(h, 360.0f, 0.0f);
	CHECK(is_px(h, 0, 0, 0, 0, 255, 255));
	adjust_hue_saturation(h, -120.0f, 0.0f);
	CHECK(is_px(h, 0, 0, 0, 255, 0, 255));
	adjust_hue_saturation(h, 0.0f, -1.0f); // no saturation: gray of the same value
	CHECK(is_px(h, 0, 0, 255, 255, 255, 255));

	// HSV round trip.
	for (int i = 0; i < 200; i++) {
		const float r = (i * 37 % 256) / 255.0f, gg = (i * 91 % 256) / 255.0f, bb = (i * 53 % 256) / 255.0f;
		float hh, ss, vv, r2, g2, b2;
		rgb_to_hsv(r, gg, bb, hh, ss, vv);
		hsv_to_rgb(hh, ss, vv, r2, g2, b2);
		CHECK(std::fabs(r - r2) < 1e-4f && std::fabs(gg - g2) < 1e-4f && std::fabs(bb - b2) < 1e-4f);
	}
}

static void test_transforms() {
	Layer l;
	l.resize(3, 2);
	for (int i = 0; i < 6; i++) {
		set_px(l, i % 3, i / 3, i + 1, 0, 0, 255);
	}
	// Layout:  1 2 3
	//          4 5 6
	Layer f = l;
	flip_layer(f, true);
	CHECK(f.px(0, 0)[0] == 3 && f.px(2, 0)[0] == 1 && f.px(1, 1)[0] == 5 && f.px(0, 1)[0] == 6);
	flip_layer(f, true);
	CHECK(f.rgba == l.rgba);
	Layer v = l;
	flip_layer(v, false);
	CHECK(v.px(0, 0)[0] == 4 && v.px(2, 1)[0] == 3);
	flip_layer(v, false);
	CHECK(v.rgba == l.rgba);

	// Clockwise quarter turn: 4 1 / 5 2 / 6 3
	Layer c = l;
	rotate_layer(c, true);
	CHECK(c.width == 2 && c.height == 3);
	CHECK(c.px(0, 0)[0] == 4 && c.px(1, 0)[0] == 1 && c.px(0, 1)[0] == 5 && c.px(1, 1)[0] == 2 && c.px(0, 2)[0] == 6 && c.px(1, 2)[0] == 3);
	// Counter-clockwise: 3 6 / 2 5 / 1 4
	Layer cc = l;
	rotate_layer(cc, false);
	CHECK(cc.px(0, 0)[0] == 3 && cc.px(1, 0)[0] == 6 && cc.px(0, 2)[0] == 1 && cc.px(1, 2)[0] == 4);
	rotate_layer(c, false);
	CHECK(c.rgba == l.rgba && c.width == 3);
	Layer four = l;
	for (int i = 0; i < 4; i++) {
		rotate_layer(four, true);
	}
	CHECK(four.rgba == l.rgba && four.width == 3 && four.height == 2);

	// Nearest-neighbor resize.
	Layer p;
	p.resize(2, 2);
	set_px(p, 0, 0, 1, 0, 0, 255);
	set_px(p, 1, 0, 2, 0, 0, 255);
	set_px(p, 0, 1, 3, 0, 0, 255);
	set_px(p, 1, 1, 4, 0, 0, 255);
	Layer up = p;
	resize_layer(up, 4, 4);
	CHECK(up.px(0, 0)[0] == 1 && up.px(1, 1)[0] == 1 && up.px(2, 0)[0] == 2 && up.px(3, 1)[0] == 2);
	CHECK(up.px(0, 2)[0] == 3 && up.px(3, 3)[0] == 4);
	resize_layer(up, 2, 2);
	CHECK(up.rgba == p.rgba); // scaling up by 2 then down by 2 is lossless
	// Downscale of distinct pixels samples the pixel under the centre of each destination pixel:
	// 4 -> 2 picks source pixels 1 and 3 ((2x+1)*4/4).
	Layer row;
	row.resize(4, 1);
	for (int i = 0; i < 4; i++) {
		set_px(row, i, 0, i + 1, 0, 0, 255);
	}
	Layer row2 = row;
	resize_layer(row2, 2, 1);
	CHECK(row2.width == 2 && row2.px(0, 0)[0] == 2 && row2.px(1, 0)[0] == 4);
	Layer col;
	col.resize(1, 4);
	for (int i = 0; i < 4; i++) {
		set_px(col, 0, i, i + 1, 0, 0, 255);
	}
	resize_layer(col, 1, 2);
	CHECK(col.height == 2 && col.px(0, 0)[0] == 2 && col.px(0, 1)[0] == 4);
	Layer wide = p;
	resize_layer(wide, 6, 1);
	CHECK(wide.width == 6 && wide.height == 1);
	Layer zero = p;
	resize_layer(zero, 0, 0);
	CHECK(zero.rgba.empty());
	Layer nothing;
	resize_layer(nothing, 3, 3); // resizing an empty layer must not crash
	CHECK(nothing.width == 3 && nothing.height == 3);
}

// ---------------------------------------------------------------------------------------------
// History
// ---------------------------------------------------------------------------------------------

static bool same_doc(const Document &a, const Document &b) {
	if (a.width != b.width || a.height != b.height || a.layers.size() != b.layers.size()) {
		return false;
	}
	for (size_t i = 0; i < a.layers.size(); i++) {
		const Layer &x = a.layers[i], &y = b.layers[i];
		if (x.rgba != y.rgba || x.width != y.width || x.height != y.height || x.name != y.name || x.opacity != y.opacity || x.visible != y.visible || x.blend != y.blend) {
			return false;
		}
	}
	return true;
}

static void test_history_pixels() {
	Document d;
	d.init(16, 16);
	const Document start = d;
	CHECK(!d.can_undo() && !d.can_redo());
	CHECK(!d.undo().applied && !d.redo().applied);

	PaintOptions po;
	Brush b = hard_brush(3.0f, 255, 0, 0);
	d.begin_edit("Paint");
	d.paint_stroke_tool(2.0f, 2.0f, 12.0f, 9.0f, b, po);
	d.paint_stroke_tool(12.0f, 9.0f, 3.0f, 13.0f, b, po);
	d.end_edit();
	CHECK(d.undo_count() == 1); // the whole drag is one step
	const Document painted_doc = d;
	CHECK(!same_doc(painted_doc, start));

	UndoResult u = d.undo();
	CHECK(u.applied && !u.structure_changed && u.layer == 0 && !u.rect.empty());
	CHECK(same_doc(d, start)); // byte-exact
	CHECK(d.can_redo() && !d.can_undo());
	u = d.redo();
	CHECK(u.applied);
	CHECK(same_doc(d, painted_doc));

	// A new edit clears the redo stack.
	d.undo();
	d.paint_stroke_tool(1.0f, 1.0f, 2.0f, 2.0f, b, po);
	CHECK(!d.can_redo());

	// Painting nothing records nothing.
	Document n;
	n.init(8, 8);
	Brush off = hard_brush(2.0f, 1, 1, 1);
	n.paint_stroke_tool(-100.0f, -100.0f, -90.0f, -90.0f, off, po);
	CHECK(!n.can_undo());
	n.begin_edit("x");
	n.end_edit();
	CHECK(!n.can_undo());

	// A call outside an explicit session is its own undo step.
	Document s;
	s.init(8, 8);
	s.paint_stroke_tool(1.0f, 1.0f, 1.0f, 1.0f, off, po);
	s.paint_stroke_tool(5.0f, 5.0f, 5.0f, 5.0f, off, po);
	CHECK(s.undo_count() == 2);
	CHECK(s.undo_label() == "Paint");

	// Cancel restores everything and records nothing; revert keeps the session open.
	Document c;
	c.init(8, 8);
	const Document cstart = c;
	c.begin_edit("Preview");
	c.draw_rect(1, 1, 5, 5, ShapeStyle(), po);
	CHECK(!same_doc(c, cstart));
	Rect rr = c.revert_edit();
	CHECK(!rr.empty() && same_doc(c, cstart) && c.in_edit());
	c.draw_ellipse(0, 0, 7, 7, ShapeStyle(), po);
	c.cancel_edit();
	CHECK(same_doc(c, cstart) && !c.in_edit() && !c.can_undo());
}

static void test_history_whole_layer_and_props() {
	Document d;
	d.init(8, 8);
	PaintOptions po;
	ShapeStyle st;
	st.filled = true;
	st.r = 100;
	st.g = 150;
	st.b = 200;
	d.draw_rect(0, 0, 4, 6, st, po); // off-centre, so flips really change pixels
	const Document base = d;

	d.invert_active();
	d.hue_saturation_active(90.0f, 0.5f);
	d.brightness_contrast_active(0.1f, 0.2f);
	d.grayscale_active();
	d.flip_active(true);
	d.flip_active(false);
	CHECK(d.undo_count() == 7);
	const Document end = d;
	CHECK(!same_doc(end, base));
	for (int i = 0; i < 6; i++) {
		CHECK(d.undo().applied);
	}
	CHECK(same_doc(d, base));
	for (int i = 0; i < 6; i++) {
		CHECK(d.redo().applied);
	}
	CHECK(same_doc(d, end));
	d.clear_active();
	CHECK(count_alpha(d.layers[0]) == 0);
	d.undo();
	CHECK(same_doc(d, end));

	// Layer properties.
	LayerProps p = d.layers[0].props();
	p.opacity = 0.25f;
	p.visible = false;
	p.blend = BLEND_MULTIPLY;
	p.name = "Shadow";
	const Document before_props = d;
	CHECK(d.set_layer_props(0, p));
	CHECK(d.layers[0].name == "Shadow" && d.layers[0].blend == BLEND_MULTIPLY && !d.layers[0].visible);
	const size_t steps = d.undo_count();
	d.set_layer_props(0, p); // unchanged: no new step
	CHECK(d.undo_count() == steps);
	const Document after_props = d;
	d.undo();
	CHECK(same_doc(d, before_props));
	d.redo();
	CHECK(same_doc(d, after_props));
	CHECK(!d.set_layer_props(9, p) && !d.set_layer_props(-1, p));
}

static void test_history_structure() {
	Document d;
	d.init(8, 6);
	PaintOptions po;
	ShapeStyle st;
	st.filled = true;
	st.r = 255;
	d.draw_rect(0, 0, 3, 3, st, po);
	const Document s0 = d;

	CHECK(d.add_layer("Paint") == 1);
	d.draw_rect(2, 2, 6, 5, st, po);
	const Document s1 = d;
	CHECK(d.duplicate_layer(1) == 2);
	const Document s2 = d;
	CHECK(d.move_layer(2, 0) == 0);
	const Document s3 = d;
	CHECK(d.resize_canvas(16, 12));
	const Document s4 = d;
	CHECK(d.width == 16 && d.height == 12 && d.layers[0].width == 16);
	d.rotate_canvas(true);
	const Document s5 = d;
	CHECK(d.width == 12 && d.height == 16);
	d.flip_canvas(true);
	const Document s6 = d;
	CHECK(d.merge_down(1));
	const Document s7 = d;
	CHECK(d.delete_layer(0));
	const Document s8 = d;
	CHECK(d.layers.size() == 1);
	CHECK(!d.delete_layer(0)); // the last layer stays

	const Document *states[] = { &s7, &s6, &s5, &s4, &s3, &s2, &s1 };
	CHECK(d.undo().structure_changed);
	CHECK(same_doc(d, s7));
	for (const Document *s : states) {
		if (s == &s7) {
			continue;
		}
		UndoResult u = d.undo();
		CHECK(u.applied && u.structure_changed);
		CHECK(same_doc(d, *s));
	}
	d.undo(); // the draw_rect on layer 1
	CHECK(d.undo().applied); // the add_layer
	CHECK(same_doc(d, s0));
	while (d.can_undo()) {
		d.undo();
	}
	// Now redo everything and arrive at the final state again.
	while (d.can_redo()) {
		CHECK(d.redo().applied);
	}
	CHECK(same_doc(d, s8));

	// Merge down keeps what you see (opaque normal blend).
	Document m;
	m.init(4, 4);
	set_px(m.layers[0], 1, 1, 0, 0, 255, 255);
	m.add_layer("Top");
	set_px(m.layers[1], 1, 1, 255, 0, 0, 255);
	set_px(m.layers[1], 2, 2, 0, 255, 0, 255);
	const std::vector<uint8_t> shown = m.composite_all();
	m.merge_down(1);
	CHECK(m.layers.size() == 1);
	CHECK(m.composite_all() == shown);
	CHECK(!m.merge_down(0) && !m.merge_down(5));

	// Invalid structure requests.
	CHECK(!d.resize_canvas(0, 4) && !d.resize_canvas(4, -1) && !d.resize_canvas(d.width, d.height));
	CHECK(d.move_layer(0, 0) == -1 && d.move_layer(7, 0) == -1);
	CHECK(d.duplicate_layer(9) == -1);
}

static void test_history_caps() {
	Document d;
	d.init(8, 8);
	d.max_steps = 3;
	PaintOptions po;
	Brush b = hard_brush(1.0f, 255, 255, 255);
	for (int i = 0; i < 10; i++) {
		d.paint_stroke_tool(0.5f + (i % 8), 0.5f + (i / 8), 0.5f + (i % 8), 0.5f + (i / 8), b, po);
	}
	CHECK(d.undo_count() == 3);
	int undone = 0;
	while (d.can_undo()) {
		d.undo();
		undone++;
	}
	CHECK(undone == 3);

	// Byte cap: the newest step is always kept even if it alone is over the limit.
	Document c;
	c.init(32, 32);
	c.max_steps = 0;
	c.max_bytes = 100;
	for (int i = 0; i < 5; i++) {
		c.paint_stroke_tool(2.0f + i, 2.0f, 20.0f, 20.0f, b, po);
	}
	CHECK(c.undo_count() >= 1 && c.undo_count() < 5);
	CHECK(c.history_bytes() > 0);

	// Unlimited.
	Document u;
	u.init(8, 8);
	u.max_steps = 0;
	u.max_bytes = 0;
	for (int i = 0; i < 300; i++) {
		u.paint_stroke_tool(0.5f + (i % 8), 0.5f + ((i / 8) % 8), 0.5f + (i % 8), 0.5f + ((i / 8) % 8), hard_brush(0.5f, i % 256, 1, 1), po);
	}
	CHECK(u.undo_count() > 3);
}

static void test_history_random_roundtrip() {
	// A long random mix of every kind of edit, undone completely, must give back the empty document,
	// and redone completely the final one.
	std::srand(12345);
	Document d;
	d.init(24, 20);
	d.max_steps = 0;
	d.max_bytes = 0;
	const Document start = d;
	PaintOptions po;
	for (int i = 0; i < 400; i++) {
		const int op = std::rand() % 16;
		const int x = std::rand() % 24, y = std::rand() % 20, x2 = std::rand() % 24, y2 = std::rand() % 20;
		Brush b = hard_brush(1.0f + std::rand() % 5, std::rand() % 256, std::rand() % 256, std::rand() % 256);
		b.opacity = 0.3f + (std::rand() % 8) / 10.0f;
		ShapeStyle st;
		st.r = (uint8_t)(std::rand() % 256);
		st.g = (uint8_t)(std::rand() % 256);
		st.filled = std::rand() % 2;
		st.thickness = 1 + std::rand() % 3;
		po.symmetry = (Symmetry)(std::rand() % 5);
		po.wrap = std::rand() % 2;
		switch (op) {
			case 0:
			case 1:
			case 2:
				d.paint_stroke_tool((float)x, (float)y, (float)x2, (float)y2, b, po);
				break;
			case 3:
				d.draw_line(x, y, x2, y2, st, po);
				break;
			case 4:
				d.draw_rect(x, y, x2, y2, st, po);
				break;
			case 5:
				d.draw_ellipse(x, y, x2, y2, st, po);
				break;
			case 6: {
				FillStyle fs;
				fs.r = (uint8_t)(std::rand() % 256);
				fs.tolerance = std::rand() % 60;
				fs.contiguous = std::rand() % 2;
				d.flood_fill(x, y, fs, po);
			} break;
			case 7:
				d.add_layer();
				break;
			case 8:
				if (d.layers.size() > 1) {
					d.delete_layer(std::rand() % d.layers.size());
				}
				break;
			case 9:
				d.duplicate_layer(std::rand() % d.layers.size());
				break;
			case 10:
				d.merge_down(std::rand() % d.layers.size());
				break;
			case 11:
				d.move_layer(std::rand() % d.layers.size(), std::rand() % d.layers.size());
				break;
			case 12: {
				LayerProps p = d.layers[d.active].props();
				p.opacity = (std::rand() % 11) / 10.0f;
				p.blend = (BlendMode)(std::rand() % BLEND_COUNT);
				p.visible = std::rand() % 4 != 0;
				d.set_layer_props(d.active, p);
			} break;
			case 13:
				d.invert_active();
				break;
			case 14:
				if (std::rand() % 3 == 0) {
					d.rotate_canvas(std::rand() % 2);
				} else if (std::rand() % 2) {
					d.flip_canvas(std::rand() % 2);
				} else {
					d.resize_canvas(8 + std::rand() % 24, 8 + std::rand() % 24);
				}
				break;
			default:
				d.hue_saturation_active((float)(std::rand() % 360), 0.2f);
				break;
		}
	}
	const Document final_doc = d;
	const size_t steps = d.undo_count();
	CHECK(steps > 100);
	size_t undone = 0;
	while (d.can_undo()) {
		CHECK(d.undo().applied);
		undone++;
	}
	CHECK(undone == steps);
	CHECK(same_doc(d, start));
	while (d.can_redo()) {
		CHECK(d.redo().applied);
	}
	CHECK(same_doc(d, final_doc));
}


// ---------------------------------------------------------------------------------------------
// The exact call sequences the Texture Studio window uses (see editor/texture_studio_window.cpp).
// ---------------------------------------------------------------------------------------------

static void test_ui_flow_shape_drag() {
	// Mouse down: begin_edit; every mouse move: revert_edit + draw; mouse up: end_edit.
	for (int kind = 0; kind < 3; kind++) {
		Document d;
		d.init(16, 16);
		PaintOptions po;
		ShapeStyle st;
		st.r = 200;
		st.g = 50;
		st.b = 10;
		st.filled = (kind != 0);
		const Document blank = d;
		d.begin_edit("Shape");
		const int path[][2] = { { 3, 3 }, { 9, 4 }, { 12, 12 }, { 1, 14 }, { 8, 9 } };
		for (const auto &p : path) {
			d.revert_edit();
			if (kind == 0) {
				d.draw_line(3, 3, p[0], p[1], st, po);
			} else if (kind == 1) {
				d.draw_rect(3, 3, p[0], p[1], st, po);
			} else {
				d.draw_ellipse(3, 3, p[0], p[1], st, po);
			}
		}
		d.end_edit();
		CHECK(d.undo_count() == 1);

		Document direct; // the same final shape drawn in one go
		direct.init(16, 16);
		if (kind == 0) {
			direct.draw_line(3, 3, 8, 9, st, po);
		} else if (kind == 1) {
			direct.draw_rect(3, 3, 8, 9, st, po);
		} else {
			direct.draw_ellipse(3, 3, 8, 9, st, po);
		}
		CHECK(d.layers[0].rgba == direct.layers[0].rgba); // no leftovers from the intermediate previews
		d.undo();
		CHECK(same_doc(d, blank));
		d.redo();
		CHECK(d.layers[0].rgba == direct.layers[0].rgba);
	}

	// Cancelling (Escape) mid-drag leaves nothing behind and no history.
	Document c;
	c.init(8, 8);
	const Document cblank = c;
	c.begin_edit("Rectangle");
	c.draw_rect(1, 1, 6, 6, ShapeStyle(), PaintOptions());
	c.revert_edit();
	c.draw_rect(2, 2, 5, 5, ShapeStyle(), PaintOptions());
	// After a revert the session has nothing dirty left; a second revert restores nothing.
	const Rect first = c.revert_edit();
	CHECK(!first.empty() && c.dirty().empty() && c.in_edit());
	CHECK(c.revert_edit().empty());
	c.draw_rect(2, 2, 5, 5, ShapeStyle(), PaintOptions());
	CHECK(c.dirty() == Rect::make(2, 2, 4, 4)); // only the new preview, not the earlier ones
	const Rect restored = c.cancel_edit();
	CHECK(!restored.empty() && same_doc(c, cblank) && !c.can_undo() && !c.in_edit());
}

static void test_ui_flow_adjust_preview() {
	Document d;
	d.init(8, 8);
	PaintOptions po;
	ShapeStyle st;
	st.filled = true;
	st.r = 90;
	st.g = 120;
	st.b = 200;
	d.draw_rect(1, 1, 5, 6, st, po);
	const Document before = d;

	Document expect = before; // what a direct call gives
	adjust_brightness_contrast(expect.layers[0], 0.3f, -0.2f);

	// Dialog opens: begin_edit; each slider move: revert_edit + adjust + mark_dirty; OK: end_edit.
	d.begin_edit("Brightness / Contrast");
	const float values[][2] = { { 0.5f, 0.5f }, { -0.4f, 0.9f }, { 0.1f, 0.0f }, { 0.3f, -0.2f } };
	for (const auto &v : values) {
		d.revert_edit();
		adjust_brightness_contrast(d.layers[0], v[0], v[1]);
		d.mark_dirty(d.canvas_rect());
	}
	d.end_edit();
	CHECK(d.undo_count() == 2); // the rectangle + one adjustment
	CHECK(d.layers[0].rgba == expect.layers[0].rgba); // previews do not accumulate
	d.undo();
	CHECK(same_doc(d, before));
	d.redo();
	CHECK(d.layers[0].rgba == expect.layers[0].rgba);

	// Cancel: everything back, no new step.
	Document c = before;
	c.begin_edit("Hue / Saturation");
	for (float h : { 30.0f, 90.0f, 200.0f }) {
		c.revert_edit();
		adjust_hue_saturation(c.layers[0], h, 0.3f);
		c.mark_dirty(c.canvas_rect());
	}
	CHECK(!same_doc(c, before));
	c.cancel_edit();
	CHECK(same_doc(c, before) && c.undo_count() == before.undo_count()); // the copy keeps the rectangle's step only

	// Opening the dialog and applying "no change" records nothing.
	Document z = before;
	z.begin_edit("Brightness / Contrast");
	adjust_brightness_contrast(z.layers[0], 0.0f, 0.0f);
	z.mark_dirty(z.canvas_rect());
	z.end_edit();
	CHECK(z.undo_count() == before.undo_count());
}

static void test_ui_flow_layer_opacity_drag() {
	Document d;
	d.init(4, 4);
	d.add_layer();
	d.layers[1].opacity = 1.0f;
	const Document before = d;
	const size_t steps = d.undo_count();

	// Drag: remember the original, change the value live without history, restore, commit once.
	const float original = d.layers[1].opacity;
	for (float v : { 0.9f, 0.6f, 0.37f }) {
		d.layers[1].opacity = v;
	}
	d.layers[1].opacity = original;
	LayerProps p = d.layers[1].props();
	p.opacity = 0.37f;
	d.set_layer_props(1, p);
	CHECK(d.undo_count() == steps + 1);
	CHECK(d.layers[1].opacity == 0.37f);
	d.undo();
	CHECK(same_doc(d, before)); // goes back to 1.0, not to an intermediate value
	d.redo();
	CHECK(d.layers[1].opacity == 0.37f);

	// A drag that ends where it began records nothing.
	Document e = before;
	const size_t e_steps = e.undo_count();
	e.layers[1].opacity = 0.5f;
	e.layers[1].opacity = 1.0f;
	e.set_layer_props(1, e.layers[1].props());
	CHECK(e.undo_count() == e_steps);
}

static void test_ui_flow_brush_stroke() {
	// Mouse down paints a dab, each move paints a segment from the previous position, mouse up ends.
	Document d;
	d.init(16, 16);
	PaintOptions po;
	Brush b = pixel_brush(1.0f, 255, 0, 0); // 2x2 pixel brush
	const Document blank = d;
	d.begin_edit("Paint");
	d.paint_stroke_tool(2.5f, 2.5f, 2.5f, 2.5f, b, po);
	d.paint_stroke_tool(2.5f, 2.5f, 7.5f, 4.5f, b, po);
	d.paint_stroke_tool(7.5f, 4.5f, 7.5f, 12.5f, b, po);
	d.end_edit();
	CHECK(d.undo_count() == 1);
	CHECK(painted(d.layers[0], 2, 2) && painted(d.layers[0], 7, 4) && painted(d.layers[0], 7, 12));
	d.undo();
	CHECK(same_doc(d, blank));

	// Escape during the stroke.
	d.begin_edit("Paint");
	d.paint_stroke_tool(2.5f, 2.5f, 9.5f, 9.5f, b, po);
	d.cancel_edit();
	CHECK(same_doc(d, blank) && !d.can_undo());

	// Right button = erase on the same layer.
	d.begin_edit("Paint");
	d.paint_stroke_tool(4.5f, 4.5f, 4.5f, 4.5f, b, po);
	d.end_edit();
	Brush er = b;
	er.erase = true;
	d.begin_edit("Erase");
	d.paint_stroke_tool(4.5f, 4.5f, 4.5f, 4.5f, er, po);
	d.end_edit();
	CHECK(count_alpha(d.layers[0]) == 0 && d.undo_count() == 2);
}

static void test_presets() {
	const std::vector<SizePreset> &p = size_presets();
	CHECK(p.size() >= 8);
	CHECK(p[0].width == 64 && p[0].height == 64);
	bool has16 = false, has_legacy = false;
	for (const SizePreset &s : p) {
		CHECK(s.width > 0 && s.height > 0 && s.name != nullptr && std::strlen(s.name) > 0);
		has16 = has16 || (s.width == 16 && s.height == 16);
		has_legacy = has_legacy || (s.width == 64 && s.height == 32);
	}
	CHECK(has16 && has_legacy);
	CHECK(std::strcmp(blend_mode_name(BLEND_MULTIPLY), "Multiply") == 0);
	CHECK(std::strcmp(blend_mode_name((BlendMode)99), "Normal") == 0);

	Document d;
	d.init(0, -5); // clamped to 1x1
	CHECK(d.width == 1 && d.height == 1 && d.layers.size() == 1);
	CHECK(d.composite_all().size() == 4);
}

int main() {
	test_rect();
	test_blend();
	test_composite();
	test_brush();
	test_pixel_brush();
	test_symmetry();
	test_wrap();
	test_fill();
	test_shapes();
	test_sampling();
	test_adjustments();
	test_transforms();
	test_history_pixels();
	test_history_whole_layer_and_props();
	test_history_structure();
	test_history_caps();
	test_history_random_roundtrip();
	test_ui_flow_shape_drag();
	test_ui_flow_adjust_preview();
	test_ui_flow_layer_opacity_drag();
	test_ui_flow_brush_stroke();
	test_presets();
	std::printf("test_texture_core: %d checks, %d failures\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
