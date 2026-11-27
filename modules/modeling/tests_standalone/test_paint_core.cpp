/**************************************************************************/
/*  test_paint_core.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "../mesh_core.h"
#include "../paint_core.h"

#include <cassert>
#include <cstdio>

using namespace PaintCore;

static bool near(double a, double b, double e = 1e-4) {
	return std::fabs(a - b) < e;
}

int main() {
	// Strength profile.
	Brush b;
	b.radius = 10;
	b.hardness = 0.5f;
	b.opacity = 1.0f;
	assert(near(brush_strength(b, 0), 1.0));
	assert(near(brush_strength(b, 5), 1.0));
	assert(near(brush_strength(b, 7.5f), 0.5));
	assert(near(brush_strength(b, 10), 0.0));
	assert(near(brush_strength(b, 11), 0.0));
	b.opacity = 0.4f;
	assert(near(brush_strength(b, 0), 0.4));

	// Paint, build-up, erase.
	Canvas c;
	c.resize(32, 32);
	Brush red;
	red.radius = 6;
	red.hardness = 1.0f;
	red.r = 255;
	red.g = 0;
	red.b = 0;
	assert(stamp(c, 16, 16, red) > 0);
	assert(c.px(16, 16)[0] == 255 && c.px(16, 16)[3] == 255);
	assert(c.px(0, 0)[3] == 0); // far corner untouched
	Brush blue = red;
	blue.r = 0;
	blue.b = 255;
	blue.opacity = 0.5f;
	stamp(c, 16, 16, blue);
	const uint8_t *p = c.px(16, 16);
	assert(near(p[0], 128, 1.5) && near(p[2], 128, 1.5) && p[3] == 255); // 50% mix, alpha stays full
	Brush er = red;
	er.erase = true;
	er.opacity = 1.0f;
	stamp(c, 16, 16, er);
	assert(c.px(16, 16)[3] == 0);

	// Soft first stamp on an empty pixel keeps the pure color (no darkening from transparent black).
	Canvas c2;
	c2.resize(16, 16);
	Brush soft = red;
	soft.hardness = 0.0f;
	soft.opacity = 0.5f;
	soft.g = 200;
	stamp(c2, 8.5f, 8.5f, soft); // exactly on the pixel center
	const uint8_t *q = c2.px(8, 8);
	assert(q[0] == 255 && q[1] == 200 && q[2] == 0 && near(q[3], 128, 1.5));

	// Edges: stamps partially or entirely outside are safe.
	Canvas c3;
	c3.resize(8, 8);
	stamp(c3, -50, -50, red);
	stamp(c3, 0, 0, red);
	stamp(c3, 100, 3, red);
	assert(c3.px(0, 0)[3] == 255);
	Canvas empty;
	assert(stamp(empty, 0, 0, red) == 0);

	// Stroke is continuous: every pixel along the line is covered.
	Canvas c4;
	c4.resize(64, 16);
	Brush line = red;
	line.radius = 2;
	stroke(c4, 4, 8, 60, 8, line);
	for (int x = 4; x <= 60; x++) {
		assert(c4.px(x, 8)[3] == 255);
	}
	assert(c4.px(30, 14)[3] == 0);
	Canvas c5;
	c5.resize(8, 8);
	stroke(c5, 4, 4, 4, 4, line); // zero length still dabs once
	assert(c5.px(4, 4)[3] == 255);

	// Dilate.
	Canvas d;
	d.resize(9, 9);
	d.px(4, 4)[0] = 10;
	d.px(4, 4)[1] = 20;
	d.px(4, 4)[2] = 30;
	d.px(4, 4)[3] = 255;
	dilate(d, 2);
	assert(d.px(5, 5)[3] == 255 && d.px(6, 6)[3] == 255 && d.px(2, 2)[3] == 255);
	assert(d.px(7, 7)[3] == 0 && d.px(6, 6)[1] == 20);

	// Ray -> UV on a quad (two triangles) at z = 0 spanning 0..2 with uv = xy / 2.
	std::vector<float> pos = { 0, 0, 0, 2, 0, 0, 2, 2, 0, 0, 2, 0 };
	std::vector<float> uv = { 0, 0, 1, 0, 1, 1, 0, 1 };
	std::vector<uint32_t> idx = { 0, 1, 2, 0, 2, 3 };
	const float o[3] = { 0.5f, 1.5f, 5.0f }, dir[3] = { 0, 0, -1 };
	Hit h = raycast_uv(pos, uv, idx, o, dir);
	assert(h.hit && near(h.t, 5.0) && near(h.u, 0.25) && near(h.v, 0.75) && h.triangle == 1);
	const float back_o[3] = { 1.0f, 1.0f, -3.0f }, back_d[3] = { 0, 0, 1 };
	h = raycast_uv(pos, uv, idx, back_o, back_d);
	assert(h.hit && near(h.t, 3.0) && near(h.u, 0.5)); // double sided
	const float miss_o[3] = { 3.0f, 1.0f, 5.0f };
	assert(!raycast_uv(pos, uv, idx, miss_o, dir).hit);
	const float away_d[3] = { 0, 0, 1 };
	assert(!raycast_uv(pos, uv, idx, o, away_d).hit); // behind the ray origin
	// Nearest of two stacked quads wins.
	std::vector<float> pos2 = pos;
	std::vector<float> uv2 = uv;
	std::vector<uint32_t> idx2 = idx;
	for (int i = 0; i < 4; i++) {
		pos2.push_back(pos[i * 3]);
		pos2.push_back(pos[i * 3 + 1]);
		pos2.push_back(1.0f);
		uv2.push_back(uv[i * 2] * 0.5f);
		uv2.push_back(uv[i * 2 + 1] * 0.5f);
	}
	for (int i : { 0, 1, 2, 0, 2, 3 }) {
		idx2.push_back(i + 4);
	}
	h = raycast_uv(pos2, uv2, idx2, o, dir);
	assert(h.hit && near(h.t, 4.0) && near(h.u, 0.125));
	// Bad indices are ignored rather than read out of bounds.
	std::vector<uint32_t> bad = { 0, 1, 99 };
	assert(!raycast_uv(pos, uv, bad, o, dir).hit);

	// End to end with the mesh toolkit: paint the +y face of a cube through a ray.
	ModelCore::Mesh cube = ModelCore::make_cube(ModelCore::V3(1, 1, 1));
	ModelCore::Buffers buf = ModelCore::to_buffers(cube, 0.0);
	const float ro[3] = { 0.1f, 3.0f, 0.2f }, rd[3] = { 0, -1, 0 };
	Hit ch = raycast_uv(buf.positions, buf.uvs, buf.indices, ro, rd);
	assert(ch.hit && near(ch.t, 2.5) && near(ch.py, 0.5));
	assert(ch.u > 0 && ch.u < 1 && ch.v > 0 && ch.v < 1);
	Canvas tex;
	tex.resize(96, 64);
	Brush bb = red;
	bb.radius = 3;
	stamp(tex, ch.u * tex.width, ch.v * tex.height, bb);
	assert(tex.px((int)(ch.u * 96), (int)(ch.v * 64))[3] == 255);
	// A ray at the opposite side hits the -y face, which has a different atlas cell.
	const float ro2[3] = { 0.1f, -3.0f, 0.2f }, rd2[3] = { 0, 1, 0 };
	Hit ch2 = raycast_uv(buf.positions, buf.uvs, buf.indices, ro2, rd2);
	assert(ch2.hit && (std::fabs(ch.u - ch2.u) > 0.1 || std::fabs(ch.v - ch2.v) > 0.1));

	printf("all paint_core tests passed\n");
	return 0;
}
