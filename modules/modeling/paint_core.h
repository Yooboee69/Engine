/**************************************************************************/
/*  paint_core.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent texture painting: soft round brush stamps and strokes on an RGBA8 canvas,
// ray -> triangle -> UV lookup, and seam padding (dilation). No engine headers on purpose.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PaintCore {

struct Canvas {
	int width = 0;
	int height = 0;
	std::vector<uint8_t> rgba; // width * height * 4, non-premultiplied

	void resize(int p_w, int p_h) {
		width = std::max(p_w, 0);
		height = std::max(p_h, 0);
		rgba.assign((size_t)width * height * 4, 0);
	}
	uint8_t *px(int x, int y) { return &rgba[((size_t)y * width + x) * 4]; }
	const uint8_t *px(int x, int y) const { return &rgba[((size_t)y * width + x) * 4]; }
};

struct Brush {
	float radius = 8.0f; // pixels
	float hardness = 0.5f; // 0 = fully soft, 1 = hard edge
	float opacity = 1.0f; // 0..1, peak strength of one stamp
	uint8_t r = 255, g = 255, b = 255;
	bool erase = false; // reduces alpha instead of adding color
};

inline float brush_strength(const Brush &p_brush, float p_distance) {
	if (p_brush.radius <= 0.0f) {
		return 0.0f;
	}
	const float d = p_distance / p_brush.radius;
	if (d > 1.0f) {
		return 0.0f;
	}
	const float h = std::min(std::max(p_brush.hardness, 0.0f), 0.999f);
	float a = 1.0f;
	if (d > h) {
		const float t = (d - h) / (1.0f - h);
		a = 1.0f - t * t * (3.0f - 2.0f * t); // smoothstep falloff
	}
	return a * std::min(std::max(p_brush.opacity, 0.0f), 1.0f);
}

// One stamp centered at pixel coordinates (p_cx, p_cy). Returns the number of pixels touched.
inline int stamp(Canvas &c, float p_cx, float p_cy, const Brush &p_brush) {
	if (c.width == 0 || c.height == 0) {
		return 0;
	}
	const int x0 = std::max(0, (int)std::floor(p_cx - p_brush.radius));
	const int x1 = std::min(c.width - 1, (int)std::ceil(p_cx + p_brush.radius));
	const int y0 = std::max(0, (int)std::floor(p_cy - p_brush.radius));
	const int y1 = std::min(c.height - 1, (int)std::ceil(p_cy + p_brush.radius));
	int touched = 0;
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			const float dx = (x + 0.5f) - p_cx, dy = (y + 0.5f) - p_cy;
			const float s = brush_strength(p_brush, std::sqrt(dx * dx + dy * dy));
			if (s <= 0.0f) {
				continue;
			}
			uint8_t *p = c.px(x, y);
			const float da = p[3] / 255.0f;
			if (p_brush.erase) {
				p[3] = (uint8_t)std::lround(da * (1.0f - s) * 255.0f);
			} else {
				const float oa = da + (1.0f - da) * s;
				if (oa > 0.0f) {
					const float k = da * (1.0f - s);
					p[0] = (uint8_t)std::lround((p_brush.r * s + p[0] * k) / oa);
					p[1] = (uint8_t)std::lround((p_brush.g * s + p[1] * k) / oa);
					p[2] = (uint8_t)std::lround((p_brush.b * s + p[2] * k) / oa);
				}
				p[3] = (uint8_t)std::lround(oa * 255.0f);
			}
			touched++;
		}
	}
	return touched;
}

// Stamps along the segment with spacing = max(1, radius * p_spacing) pixels so strokes are smooth
// at any speed. Opacity is applied per stamp, so a low opacity builds up like a real airbrush.
inline int stroke(Canvas &c, float p_x0, float p_y0, float p_x1, float p_y1, const Brush &p_brush, float p_spacing = 0.25f) {
	const float dx = p_x1 - p_x0, dy = p_y1 - p_y0;
	const float len = std::sqrt(dx * dx + dy * dy);
	const float step = std::max(1.0f, p_brush.radius * p_spacing);
	const int n = (int)std::floor(len / step);
	int touched = stamp(c, p_x0, p_y0, p_brush);
	for (int i = 1; i <= n; i++) {
		const float t = (i * step) / len;
		touched += stamp(c, p_x0 + dx * t, p_y0 + dy * t, p_brush);
	}
	if (n == 0 && len > 0.0f) {
		touched += stamp(c, p_x1, p_y1, p_brush);
	}
	return touched;
}

inline void fill(Canvas &c, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
	for (size_t i = 0; i < c.rgba.size(); i += 4) {
		c.rgba[i] = r;
		c.rgba[i + 1] = g;
		c.rgba[i + 2] = b;
		c.rgba[i + 3] = a;
	}
}

// Copies colors from painted pixels into fully transparent neighbors, p_passes pixels deep.
// Prevents dark seams where UV islands meet when the texture is filtered.
inline void dilate(Canvas &c, int p_passes) {
	for (int pass = 0; pass < p_passes; pass++) {
		std::vector<uint8_t> next = c.rgba;
		for (int y = 0; y < c.height; y++) {
			for (int x = 0; x < c.width; x++) {
				if (c.px(x, y)[3] != 0) {
					continue;
				}
				int best = -1, bx = 0, by = 0;
				for (int oy = -1; oy <= 1; oy++) {
					for (int ox = -1; ox <= 1; ox++) {
						const int nx = x + ox, ny = y + oy;
						if ((ox == 0 && oy == 0) || nx < 0 || ny < 0 || nx >= c.width || ny >= c.height) {
							continue;
						}
						const int a = c.px(nx, ny)[3];
						if (a > best) {
							best = a;
							bx = nx;
							by = ny;
						}
					}
				}
				if (best > 0) {
					const uint8_t *s = c.px(bx, by);
					uint8_t *d = &next[((size_t)y * c.width + x) * 4];
					d[0] = s[0];
					d[1] = s[1];
					d[2] = s[2];
					d[3] = s[3];
				}
			}
		}
		c.rgba.swap(next);
	}
}

// ---------------------------------------------------------------------------------------------
// Picking: find the UV under a ray.
// ---------------------------------------------------------------------------------------------

struct Hit {
	bool hit = false;
	float t = 0.0f;
	int triangle = -1;
	float u = 0.0f, v = 0.0f; // interpolated texture coordinates
	float px = 0.0f, py = 0.0f, pz = 0.0f; // hit position
};

// p_positions: xyz triples, p_uvs: uv pairs, p_indices: triangle list. Double sided. Moller-Trumbore.
inline Hit raycast_uv(const std::vector<float> &p_positions, const std::vector<float> &p_uvs, const std::vector<uint32_t> &p_indices,
		const float p_origin[3], const float p_dir[3]) {
	Hit best;
	best.t = 1e30f;
	const size_t vertex_count = p_positions.size() / 3;
	for (size_t i = 0; i + 2 < p_indices.size(); i += 3) {
		const uint32_t ia = p_indices[i], ib = p_indices[i + 1], ic = p_indices[i + 2];
		if (ia >= vertex_count || ib >= vertex_count || ic >= vertex_count || ia * 2 + 1 >= p_uvs.size() || ib * 2 + 1 >= p_uvs.size() || ic * 2 + 1 >= p_uvs.size()) {
			continue;
		}
		const float *a = &p_positions[ia * 3], *b = &p_positions[ib * 3], *c = &p_positions[ic * 3];
		const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		const float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
		const float pv[3] = { p_dir[1] * e2[2] - p_dir[2] * e2[1], p_dir[2] * e2[0] - p_dir[0] * e2[2], p_dir[0] * e2[1] - p_dir[1] * e2[0] };
		const float det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
		if (std::fabs(det) < 1e-12f) {
			continue;
		}
		const float inv = 1.0f / det;
		const float tv[3] = { p_origin[0] - a[0], p_origin[1] - a[1], p_origin[2] - a[2] };
		const float u = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) * inv;
		if (u < 0.0f || u > 1.0f) {
			continue;
		}
		const float qv[3] = { tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0] };
		const float v = (p_dir[0] * qv[0] + p_dir[1] * qv[1] + p_dir[2] * qv[2]) * inv;
		if (v < 0.0f || u + v > 1.0f) {
			continue;
		}
		const float t = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) * inv;
		if (t < 0.0f || t >= best.t) {
			continue;
		}
		const float w = 1.0f - u - v;
		best.hit = true;
		best.t = t;
		best.triangle = (int)(i / 3);
		best.u = w * p_uvs[ia * 2] + u * p_uvs[ib * 2] + v * p_uvs[ic * 2];
		best.v = w * p_uvs[ia * 2 + 1] + u * p_uvs[ib * 2 + 1] + v * p_uvs[ic * 2 + 1];
		best.px = p_origin[0] + p_dir[0] * t;
		best.py = p_origin[1] + p_dir[1] * t;
		best.pz = p_origin[2] + p_dir[2] * t;
	}
	return best;
}

} // namespace PaintCore
