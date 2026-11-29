/**************************************************************************/
/*  texture_core.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent texture painting for the Texture Studio window: an RGBA8 layer stack with blend
// modes, soft and pixel-art brushes, flood fill, line/rect/ellipse, symmetry (mirror X/Y/both and
// N-way radial), seamless wrap-around painting, adjustments, canvas transforms and an undo/redo
// history. No engine headers on purpose, so everything here is tested standalone.
//
// Conventions:
// - Pixels are non-premultiplied RGBA8, row-major, (0,0) is the top-left pixel.
// - Continuous coordinates put the center of pixel (x, y) at (x + 0.5, y + 0.5).
// - Layer index 0 is the bottom of the stack.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace TextureCore {

// ---------------------------------------------------------------------------------------------
// Basic types.
// ---------------------------------------------------------------------------------------------

struct Rect {
	int x = 0;
	int y = 0;
	int w = 0;
	int h = 0;

	bool empty() const { return w <= 0 || h <= 0; }
	int right() const { return x + w; }
	int bottom() const { return y + h; }

	static Rect make(int p_x, int p_y, int p_w, int p_h) {
		Rect r;
		r.x = p_x;
		r.y = p_y;
		r.w = p_w;
		r.h = p_h;
		return r;
	}
	Rect united(const Rect &p_o) const {
		if (empty()) {
			return p_o;
		}
		if (p_o.empty()) {
			return *this;
		}
		const int nx = std::min(x, p_o.x), ny = std::min(y, p_o.y);
		return make(nx, ny, std::max(right(), p_o.right()) - nx, std::max(bottom(), p_o.bottom()) - ny);
	}
	Rect intersected(const Rect &p_o) const {
		const int nx = std::max(x, p_o.x), ny = std::max(y, p_o.y);
		const int nr = std::min(right(), p_o.right()), nb = std::min(bottom(), p_o.bottom());
		if (nr <= nx || nb <= ny) {
			return Rect();
		}
		return make(nx, ny, nr - nx, nb - ny);
	}
	bool operator==(const Rect &p_o) const { return x == p_o.x && y == p_o.y && w == p_o.w && h == p_o.h; }
};

struct Color {
	uint8_t r = 0;
	uint8_t g = 0;
	uint8_t b = 0;
	uint8_t a = 0;
};

enum BlendMode {
	BLEND_NORMAL,
	BLEND_MULTIPLY,
	BLEND_SCREEN,
	BLEND_OVERLAY,
	BLEND_ADD,
	BLEND_COUNT,
};

inline const char *blend_mode_name(BlendMode p_mode) {
	switch (p_mode) {
		case BLEND_NORMAL:
			return "Normal";
		case BLEND_MULTIPLY:
			return "Multiply";
		case BLEND_SCREEN:
			return "Screen";
		case BLEND_OVERLAY:
			return "Overlay";
		case BLEND_ADD:
			return "Add";
		default:
			return "Normal";
	}
}

struct LayerProps {
	std::string name;
	float opacity = 1.0f;
	bool visible = true;
	BlendMode blend = BLEND_NORMAL;
};

struct Layer {
	std::string name = "Layer";
	int width = 0;
	int height = 0;
	std::vector<uint8_t> rgba; // width * height * 4
	float opacity = 1.0f;
	bool visible = true;
	BlendMode blend = BLEND_NORMAL;

	void resize(int p_w, int p_h) {
		width = std::max(p_w, 0);
		height = std::max(p_h, 0);
		rgba.assign((size_t)width * height * 4, 0);
	}
	bool in_bounds(int p_x, int p_y) const { return p_x >= 0 && p_y >= 0 && p_x < width && p_y < height; }
	uint8_t *px(int p_x, int p_y) { return &rgba[((size_t)p_y * width + p_x) * 4]; }
	const uint8_t *px(int p_x, int p_y) const { return &rgba[((size_t)p_y * width + p_x) * 4]; }
	LayerProps props() const {
		LayerProps p;
		p.name = name;
		p.opacity = opacity;
		p.visible = visible;
		p.blend = blend;
		return p;
	}
	void set_props(const LayerProps &p_props) {
		name = p_props.name;
		opacity = p_props.opacity;
		visible = p_props.visible;
		blend = p_props.blend;
	}
};

inline float clamp01(float p_v) {
	return p_v < 0.0f ? 0.0f : (p_v > 1.0f ? 1.0f : p_v);
}

inline uint8_t to_u8(float p_v) {
	return (uint8_t)std::lround(clamp01(p_v) * 255.0f);
}

// ---------------------------------------------------------------------------------------------
// Blending and compositing.
// ---------------------------------------------------------------------------------------------

inline float blend_channel(BlendMode p_mode, float p_backdrop, float p_source) {
	switch (p_mode) {
		case BLEND_MULTIPLY:
			return p_backdrop * p_source;
		case BLEND_SCREEN:
			return p_backdrop + p_source - p_backdrop * p_source;
		case BLEND_OVERLAY:
			return p_backdrop <= 0.5f ? 2.0f * p_backdrop * p_source : 1.0f - 2.0f * (1.0f - p_backdrop) * (1.0f - p_source);
		case BLEND_ADD:
			return std::min(1.0f, p_backdrop + p_source);
		default:
			return p_source;
	}
}

// Draws one source pixel over one destination pixel (W3C compositing, non-premultiplied), in place.
inline void blend_pixel(uint8_t *r_dst, const uint8_t *p_src, BlendMode p_mode, float p_opacity) {
	const float as = (p_src[3] / 255.0f) * clamp01(p_opacity);
	if (as <= 0.0f) {
		return;
	}
	const float ab = r_dst[3] / 255.0f;
	const float ar = as + ab * (1.0f - as);
	for (int i = 0; i < 3; i++) {
		const float cb = r_dst[i] / 255.0f, cs = p_src[i] / 255.0f;
		const float b = blend_channel(p_mode, cb, cs);
		const float cr = ((1.0f - as) * ab * cb + as * ((1.0f - ab) * cs + ab * b)) / ar;
		r_dst[i] = to_u8(cr);
	}
	r_dst[3] = to_u8(ar);
}

// Composites p_layers (bottom first) for the pixels of p_region into p_out (width*height*4, whole
// canvas; only the region is written). Hidden layers are skipped.
inline void composite_region(const std::vector<Layer> &p_layers, int p_width, int p_height, const Rect &p_region, uint8_t *r_out) {
	const Rect r = p_region.intersected(Rect::make(0, 0, p_width, p_height));
	for (int y = r.y; y < r.bottom(); y++) {
		for (int x = r.x; x < r.right(); x++) {
			uint8_t *dst = &r_out[((size_t)y * p_width + x) * 4];
			dst[0] = dst[1] = dst[2] = dst[3] = 0;
			for (const Layer &l : p_layers) {
				if (!l.visible || l.width != p_width || l.height != p_height) {
					continue;
				}
				blend_pixel(dst, l.px(x, y), l.blend, l.opacity);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Symmetry.
// ---------------------------------------------------------------------------------------------

enum Symmetry {
	SYM_NONE,
	SYM_MIRROR_X, // mirrors left <-> right
	SYM_MIRROR_Y, // mirrors top <-> bottom
	SYM_MIRROR_BOTH,
	SYM_RADIAL, // N-way rotation around the canvas center
};

struct PaintOptions {
	Symmetry symmetry = SYM_NONE;
	int radial_count = 4;
	bool wrap = false; // strokes and shapes wrap around the edges (seamless tiling)
};

// A symmetry copy: optional mirror about the canvas center, then a rotation about the center.
struct Xform {
	bool mx = false;
	bool my = false;
	double angle = 0.0; // radians
};

inline std::vector<Xform> symmetry_transforms(const PaintOptions &p_opts) {
	std::vector<Xform> out;
	out.push_back(Xform());
	switch (p_opts.symmetry) {
		case SYM_MIRROR_X: {
			Xform t;
			t.mx = true;
			out.push_back(t);
		} break;
		case SYM_MIRROR_Y: {
			Xform t;
			t.my = true;
			out.push_back(t);
		} break;
		case SYM_MIRROR_BOTH: {
			Xform a, b, c;
			a.mx = true;
			b.my = true;
			c.mx = c.my = true;
			out.push_back(a);
			out.push_back(b);
			out.push_back(c);
		} break;
		case SYM_RADIAL: {
			const int n = std::max(p_opts.radial_count, 1);
			for (int k = 1; k < n; k++) {
				Xform t;
				t.angle = 2.0 * 3.14159265358979323846 * k / n;
				out.push_back(t);
			}
		} break;
		default:
			break;
	}
	return out;
}

// Forward transform of a continuous point.
inline void xform_point(const Xform &p_t, double p_x, double p_y, int p_w, int p_h, double &r_x, double &r_y) {
	const double cx = p_w * 0.5, cy = p_h * 0.5;
	double x = p_t.mx ? p_w - p_x : p_x;
	double y = p_t.my ? p_h - p_y : p_y;
	if (p_t.angle != 0.0) {
		const double c = std::cos(p_t.angle), s = std::sin(p_t.angle);
		const double dx = x - cx, dy = y - cy;
		x = cx + dx * c - dy * s;
		y = cy + dx * s + dy * c;
	}
	r_x = x;
	r_y = y;
}

// Inverse transform (rotate back, then un-mirror).
inline void xform_point_inverse(const Xform &p_t, double p_x, double p_y, int p_w, int p_h, double &r_x, double &r_y) {
	const double cx = p_w * 0.5, cy = p_h * 0.5;
	double x = p_x, y = p_y;
	if (p_t.angle != 0.0) {
		const double c = std::cos(-p_t.angle), s = std::sin(-p_t.angle);
		const double dx = x - cx, dy = y - cy;
		x = cx + dx * c - dy * s;
		y = cy + dx * s + dy * c;
	}
	if (p_t.mx) {
		x = p_w - x;
	}
	if (p_t.my) {
		y = p_h - y;
	}
	r_x = x;
	r_y = y;
}

// ---------------------------------------------------------------------------------------------
// Brushes.
// ---------------------------------------------------------------------------------------------

struct Brush {
	float radius = 8.0f; // pixels; for the pixel-art brush the square is max(1, round(2 * radius)) pixels wide
	float hardness = 0.5f; // soft brush: 0 = fully soft, 1 = hard edge
	float opacity = 1.0f; // 0..1, strength of one stamp
	uint8_t r = 255, g = 255, b = 255;
	bool erase = false; // reduces alpha instead of adding color
	bool pixel_art = false; // hard square, no antialiasing, always one-pixel steps
};

inline int pixel_brush_size(const Brush &p_brush) {
	return std::max(1, (int)std::lround(p_brush.radius * 2.0f));
}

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
		a = 1.0f - t * t * (3.0f - 2.0f * t);
	}
	return a * clamp01(p_brush.opacity);
}

// Mixes the brush (or an eraser) into one pixel with strength p_s (0..1).
inline void apply_to_pixel(uint8_t *r_p, uint8_t p_r, uint8_t p_g, uint8_t p_b, bool p_erase, float p_s) {
	const float da = r_p[3] / 255.0f;
	if (p_erase) {
		r_p[3] = (uint8_t)std::lround(da * (1.0f - p_s) * 255.0f);
		return;
	}
	const float oa = da + (1.0f - da) * p_s;
	if (oa > 0.0f) {
		const float k = da * (1.0f - p_s);
		r_p[0] = (uint8_t)std::lround((p_r * p_s + r_p[0] * k) / oa);
		r_p[1] = (uint8_t)std::lround((p_g * p_s + r_p[1] * k) / oa);
		r_p[2] = (uint8_t)std::lround((p_b * p_s + r_p[2] * k) / oa);
	}
	r_p[3] = (uint8_t)std::lround(oa * 255.0f);
}

// One stamp centered at (p_cx, p_cy), clipped to the layer. Returns the touched pixel box.
inline Rect stamp_clipped(Layer &r_layer, float p_cx, float p_cy, const Brush &p_brush) {
	if (r_layer.width == 0 || r_layer.height == 0) {
		return Rect();
	}
	if (p_brush.pixel_art) {
		const int size = pixel_brush_size(p_brush);
		const float half = size * 0.5f;
		// Pixel x is covered when cx - half <= x + 0.5 < cx + half.
		const int x0 = (int)std::ceil(p_cx - half - 0.5f), x1 = (int)std::ceil(p_cx + half - 0.5f) - 1;
		const int y0 = (int)std::ceil(p_cy - half - 0.5f), y1 = (int)std::ceil(p_cy + half - 0.5f) - 1;
		const Rect box = Rect::make(x0, y0, x1 - x0 + 1, y1 - y0 + 1).intersected(Rect::make(0, 0, r_layer.width, r_layer.height));
		const float s = clamp01(p_brush.opacity);
		for (int y = box.y; y < box.bottom(); y++) {
			for (int x = box.x; x < box.right(); x++) {
				apply_to_pixel(r_layer.px(x, y), p_brush.r, p_brush.g, p_brush.b, p_brush.erase, s);
			}
		}
		return box;
	}
	const int x0 = std::max(0, (int)std::floor(p_cx - p_brush.radius));
	const int x1 = std::min(r_layer.width - 1, (int)std::ceil(p_cx + p_brush.radius));
	const int y0 = std::max(0, (int)std::floor(p_cy - p_brush.radius));
	const int y1 = std::min(r_layer.height - 1, (int)std::ceil(p_cy + p_brush.radius));
	if (x1 < x0 || y1 < y0) {
		return Rect();
	}
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			const float dx = (x + 0.5f) - p_cx, dy = (y + 0.5f) - p_cy;
			const float s = brush_strength(p_brush, std::sqrt(dx * dx + dy * dy));
			if (s <= 0.0f) {
				continue;
			}
			apply_to_pixel(r_layer.px(x, y), p_brush.r, p_brush.g, p_brush.b, p_brush.erase, s);
		}
	}
	return Rect::make(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

inline int floor_div(int p_a, int p_b) {
	int q = p_a / p_b;
	if ((p_a % p_b != 0) && ((p_a < 0) != (p_b < 0))) {
		q--;
	}
	return q;
}

inline int wrap_coord(int p_v, int p_size) {
	int m = p_v % p_size;
	return m < 0 ? m + p_size : m;
}

// Stamp that also draws the copies that spill over the edges when wrapping is on, so painting near
// an edge continues on the opposite side (seamless tiles).
inline Rect stamp_wrapped(Layer &r_layer, float p_cx, float p_cy, const Brush &p_brush, bool p_wrap) {
	if (!p_wrap || r_layer.width == 0 || r_layer.height == 0) {
		return stamp_clipped(r_layer, p_cx, p_cy, p_brush);
	}
	const float reach = p_brush.pixel_art ? pixel_brush_size(p_brush) * 0.5f + 1.0f : p_brush.radius + 1.0f;
	const int w = r_layer.width, h = r_layer.height;
	int kx0 = floor_div((int)std::floor(p_cx - reach), w), kx1 = floor_div((int)std::floor(p_cx + reach), w);
	int ky0 = floor_div((int)std::floor(p_cy - reach), h), ky1 = floor_div((int)std::floor(p_cy + reach), h);
	// A brush much larger than the canvas would repeat thousands of times; the nearest cells are enough.
	if (kx1 - kx0 > 8) {
		const int kc = floor_div((int)std::floor(p_cx), w);
		kx0 = kc - 4;
		kx1 = kc + 4;
	}
	if (ky1 - ky0 > 8) {
		const int kc = floor_div((int)std::floor(p_cy), h);
		ky0 = kc - 4;
		ky1 = kc + 4;
	}
	Rect touched;
	for (int ky = ky0; ky <= ky1; ky++) {
		for (int kx = kx0; kx <= kx1; kx++) {
			touched = touched.united(stamp_clipped(r_layer, p_cx - (float)kx * w, p_cy - (float)ky * h, p_brush));
		}
	}
	return touched;
}

// Stamps along one segment. Soft brush: spacing = max(1, radius * p_spacing) pixels so strokes are
// smooth at any speed and low opacity builds up like an airbrush. Pixel-art brush: one stamp per
// pixel along a Bresenham line, so strokes have no gaps and no antialiasing.
inline Rect stroke_segment(Layer &r_layer, float p_x0, float p_y0, float p_x1, float p_y1, const Brush &p_brush, bool p_wrap, float p_spacing = 0.25f) {
	Rect touched;
	if (p_brush.pixel_art) {
		int x0 = (int)std::floor(p_x0), y0 = (int)std::floor(p_y0);
		const int x1 = (int)std::floor(p_x1), y1 = (int)std::floor(p_y1);
		const long long span = (long long)std::abs((long long)x1 - x0) + std::abs((long long)y1 - y0);
		if (span > 4000000) {
			touched = touched.united(stamp_wrapped(r_layer, x0 + 0.5f, y0 + 0.5f, p_brush, p_wrap));
			return touched.united(stamp_wrapped(r_layer, x1 + 0.5f, y1 + 0.5f, p_brush, p_wrap));
		}
		const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
		const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
		int err = dx + dy;
		while (true) {
			touched = touched.united(stamp_wrapped(r_layer, x0 + 0.5f, y0 + 0.5f, p_brush, p_wrap));
			if (x0 == x1 && y0 == y1) {
				break;
			}
			const int e2 = 2 * err;
			if (e2 >= dy) {
				err += dy;
				x0 += sx;
			}
			if (e2 <= dx) {
				err += dx;
				y0 += sy;
			}
		}
		return touched;
	}
	const float dx = p_x1 - p_x0, dy = p_y1 - p_y0;
	const float len = std::sqrt(dx * dx + dy * dy);
	const float step = std::max(1.0f, p_brush.radius * p_spacing);
	const int n = (int)std::min(std::floor(len / step), 4000000.0f);
	touched = touched.united(stamp_wrapped(r_layer, p_x0, p_y0, p_brush, p_wrap));
	for (int i = 1; i <= n; i++) {
		const float t = (i * step) / len;
		touched = touched.united(stamp_wrapped(r_layer, p_x0 + dx * t, p_y0 + dy * t, p_brush, p_wrap));
	}
	if (n == 0 && len > 0.0f) {
		touched = touched.united(stamp_wrapped(r_layer, p_x1, p_y1, p_brush, p_wrap));
	}
	return touched;
}

// A stroke with symmetry: every symmetry copy of the segment is stamped.
inline Rect paint_stroke(Layer &r_layer, float p_x0, float p_y0, float p_x1, float p_y1, const Brush &p_brush, const PaintOptions &p_opts) {
	Rect touched;
	for (const Xform &t : symmetry_transforms(p_opts)) {
		double ax, ay, bx, by;
		xform_point(t, p_x0, p_y0, r_layer.width, r_layer.height, ax, ay);
		xform_point(t, p_x1, p_y1, r_layer.width, r_layer.height, bx, by);
		touched = touched.united(stroke_segment(r_layer, (float)ax, (float)ay, (float)bx, (float)by, p_brush, p_opts.wrap));
	}
	return touched;
}

// ---------------------------------------------------------------------------------------------
// Masks: shapes and fills are rasterized into a coverage mask first, then symmetrized and applied
// once, so overlapping parts never get painted twice (matters for opacity < 1).
// ---------------------------------------------------------------------------------------------

struct Mask {
	int w = 0;
	int h = 0;
	bool wrap = false;
	std::vector<uint8_t> m;

	void init(int p_w, int p_h, bool p_wrap) {
		w = std::max(p_w, 0);
		h = std::max(p_h, 0);
		wrap = p_wrap;
		m.assign((size_t)w * h, 0);
	}
	void set(int p_x, int p_y) {
		if (w == 0 || h == 0) {
			return;
		}
		if (wrap) {
			p_x = wrap_coord(p_x, w);
			p_y = wrap_coord(p_y, h);
		} else if (p_x < 0 || p_y < 0 || p_x >= w || p_y >= h) {
			return;
		}
		m[(size_t)p_y * w + p_x] = 1;
	}
	bool get(int p_x, int p_y) const {
		if (p_x < 0 || p_y < 0 || p_x >= w || p_y >= h) {
			return false;
		}
		return m[(size_t)p_y * w + p_x] != 0;
	}
	Rect bounds() const {
		int x0 = w, y0 = h, x1 = -1, y1 = -1;
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				if (m[(size_t)y * w + x]) {
					x0 = std::min(x0, x);
					x1 = std::max(x1, x);
					y0 = std::min(y0, y);
					y1 = std::max(y1, y);
				}
			}
		}
		return x1 < 0 ? Rect() : Rect::make(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
	}
};

// Replaces the mask with the union of its symmetric copies. Uses inverse mapping (every destination
// pixel looks up its source), so rotated copies have no holes.
inline void symmetrize(Mask &r_mask, const PaintOptions &p_opts) {
	if (p_opts.symmetry == SYM_NONE || r_mask.w == 0 || r_mask.h == 0) {
		return;
	}
	const std::vector<Xform> xs = symmetry_transforms(p_opts);
	std::vector<uint8_t> out((size_t)r_mask.w * r_mask.h, 0);
	for (int y = 0; y < r_mask.h; y++) {
		for (int x = 0; x < r_mask.w; x++) {
			for (const Xform &t : xs) {
				double sx, sy;
				xform_point_inverse(t, x + 0.5, y + 0.5, r_mask.w, r_mask.h, sx, sy);
				int ix = (int)std::floor(sx + 1e-4), iy = (int)std::floor(sy + 1e-4);
				if (r_mask.wrap) {
					ix = wrap_coord(ix, r_mask.w);
					iy = wrap_coord(iy, r_mask.h);
				}
				if (r_mask.get(ix, iy)) {
					out[(size_t)y * r_mask.w + x] = 1;
					break;
				}
			}
		}
	}
	r_mask.m.swap(out);
}

// Square dot of p_thickness pixels whose "center" pixel is (p_x, p_y).
inline void mask_dot(Mask &r_mask, int p_x, int p_y, int p_thickness) {
	const int t = std::max(p_thickness, 1);
	const int lo = -((t - 1) / 2), hi = t / 2;
	for (int oy = lo; oy <= hi; oy++) {
		for (int ox = lo; ox <= hi; ox++) {
			r_mask.set(p_x + ox, p_y + oy);
		}
	}
}

inline void raster_line(Mask &r_mask, int p_x0, int p_y0, int p_x1, int p_y1, int p_thickness) {
	const long long span = (long long)std::abs((long long)p_x1 - p_x0) + std::abs((long long)p_y1 - p_y0);
	if (span > 4000000) {
		mask_dot(r_mask, p_x0, p_y0, p_thickness);
		mask_dot(r_mask, p_x1, p_y1, p_thickness);
		return;
	}
	int x0 = p_x0, y0 = p_y0;
	const int dx = std::abs(p_x1 - x0), dy = -std::abs(p_y1 - y0);
	const int sx = x0 < p_x1 ? 1 : -1, sy = y0 < p_y1 ? 1 : -1;
	int err = dx + dy;
	while (true) {
		mask_dot(r_mask, x0, y0, p_thickness);
		if (x0 == p_x1 && y0 == p_y1) {
			break;
		}
		const int e2 = 2 * err;
		if (e2 >= dy) {
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y0 += sy;
		}
	}
}

// Iteration box for area shapes: the whole shape, clipped to the canvas (or a few canvas-sizes
// around it when wrapping, so a huge shape stays cheap).
inline Rect shape_iteration_box(const Mask &p_mask, int p_x0, int p_y0, int p_x1, int p_y1) {
	Rect box = Rect::make(p_x0, p_y0, p_x1 - p_x0 + 1, p_y1 - p_y0 + 1);
	const Rect limit = p_mask.wrap ? Rect::make(-2 * p_mask.w, -2 * p_mask.h, 5 * p_mask.w, 5 * p_mask.h) : Rect::make(0, 0, p_mask.w, p_mask.h);
	return box.intersected(limit);
}

inline void raster_rect(Mask &r_mask, int p_xa, int p_ya, int p_xb, int p_yb, bool p_filled, int p_thickness) {
	const int x0 = std::min(p_xa, p_xb), x1 = std::max(p_xa, p_xb);
	const int y0 = std::min(p_ya, p_yb), y1 = std::max(p_ya, p_yb);
	const int t = std::max(p_thickness, 1);
	const Rect box = shape_iteration_box(r_mask, x0, y0, x1, y1);
	for (int y = box.y; y < box.bottom(); y++) {
		for (int x = box.x; x < box.right(); x++) {
			const bool inner = x >= x0 + t && x <= x1 - t && y >= y0 + t && y <= y1 - t;
			if (p_filled || !inner) {
				r_mask.set(x, y);
			}
		}
	}
}

inline bool inside_ellipse(int p_x, int p_y, double p_cx, double p_cy, double p_rx, double p_ry) {
	if (p_rx <= 0.0 || p_ry <= 0.0) {
		return false;
	}
	const double dx = (p_x + 0.5 - p_cx) / p_rx, dy = (p_y + 0.5 - p_cy) / p_ry;
	return dx * dx + dy * dy <= 1.0 + 1e-9;
}

// Ellipse inscribed in the box (p_xa,p_ya)-(p_xb,p_yb), both corners inclusive.
inline void raster_ellipse(Mask &r_mask, int p_xa, int p_ya, int p_xb, int p_yb, bool p_filled, int p_thickness) {
	const int x0 = std::min(p_xa, p_xb), x1 = std::max(p_xa, p_xb);
	const int y0 = std::min(p_ya, p_yb), y1 = std::max(p_ya, p_yb);
	const double cx = (x0 + x1 + 1) * 0.5, cy = (y0 + y1 + 1) * 0.5;
	const double rx = (x1 - x0 + 1) * 0.5, ry = (y1 - y0 + 1) * 0.5;
	const int t = std::max(p_thickness, 1);
	const Rect box = shape_iteration_box(r_mask, x0, y0, x1, y1);
	for (int y = box.y; y < box.bottom(); y++) {
		for (int x = box.x; x < box.right(); x++) {
			if (!inside_ellipse(x, y, cx, cy, rx, ry)) {
				continue;
			}
			if (p_filled || !inside_ellipse(x, y, cx, cy, rx - t, ry - t)) {
				r_mask.set(x, y);
			}
		}
	}
}

// Applies the mask with one color. Returns the bounding box of the covered pixels.
inline Rect apply_mask(Layer &r_layer, const Mask &p_mask, uint8_t p_r, uint8_t p_g, uint8_t p_b, float p_opacity, bool p_erase) {
	if (p_mask.w != r_layer.width || p_mask.h != r_layer.height) {
		return Rect();
	}
	const float s = clamp01(p_opacity);
	for (int y = 0; y < p_mask.h; y++) {
		for (int x = 0; x < p_mask.w; x++) {
			if (p_mask.m[(size_t)y * p_mask.w + x]) {
				apply_to_pixel(r_layer.px(x, y), p_r, p_g, p_b, p_erase, s);
			}
		}
	}
	return p_mask.bounds();
}

// ---------------------------------------------------------------------------------------------
// Flood fill.
// ---------------------------------------------------------------------------------------------

// Two pixels match when every channel differs by at most p_tolerance. Fully transparent pixels all
// match each other regardless of their (invisible) color.
inline bool pixels_match(const uint8_t *p_a, const uint8_t *p_b, int p_tolerance) {
	if (p_a[3] == 0 && p_b[3] == 0) {
		return true;
	}
	for (int i = 0; i < 4; i++) {
		if (std::abs((int)p_a[i] - (int)p_b[i]) > p_tolerance) {
			return false;
		}
	}
	return true;
}

// Adds the region around the seed pixel to r_mask. Contiguous: 4-connected (wrapping at the edges
// when the mask wraps). Global: every matching pixel of the layer.
inline void fill_region(const Layer &p_layer, Mask &r_mask, int p_sx, int p_sy, int p_tolerance, bool p_contiguous) {
	if (!p_layer.in_bounds(p_sx, p_sy) || r_mask.w != p_layer.width || r_mask.h != p_layer.height) {
		return;
	}
	uint8_t target[4];
	const uint8_t *seed = p_layer.px(p_sx, p_sy);
	for (int i = 0; i < 4; i++) {
		target[i] = seed[i];
	}
	const int tol = std::min(std::max(p_tolerance, 0), 255);
	if (!p_contiguous) {
		for (int y = 0; y < p_layer.height; y++) {
			for (int x = 0; x < p_layer.width; x++) {
				if (pixels_match(p_layer.px(x, y), target, tol)) {
					r_mask.m[(size_t)y * r_mask.w + x] = 1;
				}
			}
		}
		return;
	}
	std::vector<std::pair<int, int>> stack;
	stack.push_back({ p_sx, p_sy });
	r_mask.m[(size_t)p_sy * r_mask.w + p_sx] = 1;
	static const int DX[4] = { 1, -1, 0, 0 };
	static const int DY[4] = { 0, 0, 1, -1 };
	while (!stack.empty()) {
		const std::pair<int, int> p = stack.back();
		stack.pop_back();
		for (int d = 0; d < 4; d++) {
			int nx = p.first + DX[d], ny = p.second + DY[d];
			if (r_mask.wrap) {
				nx = wrap_coord(nx, p_layer.width);
				ny = wrap_coord(ny, p_layer.height);
			} else if (nx < 0 || ny < 0 || nx >= p_layer.width || ny >= p_layer.height) {
				continue;
			}
			uint8_t &seen = r_mask.m[(size_t)ny * r_mask.w + nx];
			if (seen || !pixels_match(p_layer.px(nx, ny), target, tol)) {
				continue;
			}
			seen = 1;
			stack.push_back({ nx, ny });
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Sampling (eyedropper).
// ---------------------------------------------------------------------------------------------

inline Color sample_layer(const Layer &p_layer, int p_x, int p_y) {
	Color c;
	if (!p_layer.in_bounds(p_x, p_y)) {
		return c;
	}
	const uint8_t *p = p_layer.px(p_x, p_y);
	c.r = p[0];
	c.g = p[1];
	c.b = p[2];
	c.a = p[3];
	return c;
}

inline Color sample_composite(const std::vector<Layer> &p_layers, int p_width, int p_height, int p_x, int p_y) {
	Color c;
	if (p_x < 0 || p_y < 0 || p_x >= p_width || p_y >= p_height) {
		return c;
	}
	uint8_t dst[4] = { 0, 0, 0, 0 };
	for (const Layer &l : p_layers) {
		if (l.visible && l.width == p_width && l.height == p_height) {
			blend_pixel(dst, l.px(p_x, p_y), l.blend, l.opacity);
		}
	}
	c.r = dst[0];
	c.g = dst[1];
	c.b = dst[2];
	c.a = dst[3];
	return c;
}

// ---------------------------------------------------------------------------------------------
// Adjustments (alpha is kept; fully transparent pixels are left alone).
// ---------------------------------------------------------------------------------------------

inline void adjust_invert(Layer &r_layer) {
	for (size_t i = 0; i < r_layer.rgba.size(); i += 4) {
		if (r_layer.rgba[i + 3] == 0) {
			continue;
		}
		r_layer.rgba[i] = 255 - r_layer.rgba[i];
		r_layer.rgba[i + 1] = 255 - r_layer.rgba[i + 1];
		r_layer.rgba[i + 2] = 255 - r_layer.rgba[i + 2];
	}
}

// p_brightness in -1..1 (added), p_contrast in -1..1 (scales the distance from mid gray by 1 + contrast).
inline void adjust_brightness_contrast(Layer &r_layer, float p_brightness, float p_contrast) {
	for (size_t i = 0; i < r_layer.rgba.size(); i += 4) {
		if (r_layer.rgba[i + 3] == 0) {
			continue;
		}
		for (int c = 0; c < 3; c++) {
			const float v = r_layer.rgba[i + c] / 255.0f;
			r_layer.rgba[i + c] = to_u8((v - 0.5f) * (1.0f + p_contrast) + 0.5f + p_brightness);
		}
	}
}

inline void rgb_to_hsv(float p_r, float p_g, float p_b, float &r_h, float &r_s, float &r_v) {
	const float mx = std::max(p_r, std::max(p_g, p_b)), mn = std::min(p_r, std::min(p_g, p_b));
	const float d = mx - mn;
	r_v = mx;
	r_s = mx > 0.0f ? d / mx : 0.0f;
	float h = 0.0f;
	if (d > 0.0f) {
		if (mx == p_r) {
			h = std::fmod((p_g - p_b) / d, 6.0f);
		} else if (mx == p_g) {
			h = (p_b - p_r) / d + 2.0f;
		} else {
			h = (p_r - p_g) / d + 4.0f;
		}
		h *= 60.0f;
		if (h < 0.0f) {
			h += 360.0f;
		}
	}
	r_h = h;
}

inline void hsv_to_rgb(float p_h, float p_s, float p_v, float &r_r, float &r_g, float &r_b) {
	const float c = p_v * p_s;
	const float hp = std::fmod(p_h, 360.0f) / 60.0f;
	const float x = c * (1.0f - std::fabs(std::fmod(hp, 2.0f) - 1.0f));
	float r = 0, g = 0, b = 0;
	if (hp < 1) {
		r = c;
		g = x;
	} else if (hp < 2) {
		r = x;
		g = c;
	} else if (hp < 3) {
		g = c;
		b = x;
	} else if (hp < 4) {
		g = x;
		b = c;
	} else if (hp < 5) {
		r = x;
		b = c;
	} else {
		r = c;
		b = x;
	}
	const float m = p_v - c;
	r_r = r + m;
	r_g = g + m;
	r_b = b + m;
}

// p_hue_degrees rotates the hue, p_saturation in -1..1 scales saturation by 1 + p_saturation.
inline void adjust_hue_saturation(Layer &r_layer, float p_hue_degrees, float p_saturation) {
	for (size_t i = 0; i < r_layer.rgba.size(); i += 4) {
		if (r_layer.rgba[i + 3] == 0) {
			continue;
		}
		float h, s, v;
		rgb_to_hsv(r_layer.rgba[i] / 255.0f, r_layer.rgba[i + 1] / 255.0f, r_layer.rgba[i + 2] / 255.0f, h, s, v);
		h = std::fmod(h + p_hue_degrees, 360.0f);
		if (h < 0.0f) {
			h += 360.0f;
		}
		s = clamp01(s * (1.0f + p_saturation));
		float r, g, b;
		hsv_to_rgb(h, s, v, r, g, b);
		r_layer.rgba[i] = to_u8(r);
		r_layer.rgba[i + 1] = to_u8(g);
		r_layer.rgba[i + 2] = to_u8(b);
	}
}

inline void adjust_grayscale(Layer &r_layer) {
	for (size_t i = 0; i < r_layer.rgba.size(); i += 4) {
		if (r_layer.rgba[i + 3] == 0) {
			continue;
		}
		const uint8_t g = (uint8_t)std::lround(0.299 * r_layer.rgba[i] + 0.587 * r_layer.rgba[i + 1] + 0.114 * r_layer.rgba[i + 2]);
		r_layer.rgba[i] = r_layer.rgba[i + 1] = r_layer.rgba[i + 2] = g;
	}
}

// ---------------------------------------------------------------------------------------------
// Layer transforms.
// ---------------------------------------------------------------------------------------------

inline void flip_layer(Layer &r_layer, bool p_horizontal) {
	for (int y = 0; y < r_layer.height; y++) {
		for (int x = 0; x < r_layer.width; x++) {
			const int ox = p_horizontal ? r_layer.width - 1 - x : x;
			const int oy = p_horizontal ? y : r_layer.height - 1 - y;
			if (ox < x || (ox == x && oy <= y)) {
				continue; // swap each pair once
			}
			uint8_t *a = r_layer.px(x, y);
			uint8_t *b = r_layer.px(ox, oy);
			for (int i = 0; i < 4; i++) {
				std::swap(a[i], b[i]);
			}
		}
	}
}

// Rotates by 90 degrees; the layer becomes height x width.
inline void rotate_layer(Layer &r_layer, bool p_clockwise) {
	Layer out = r_layer;
	out.resize(r_layer.height, r_layer.width);
	for (int y = 0; y < r_layer.height; y++) {
		for (int x = 0; x < r_layer.width; x++) {
			const int nx = p_clockwise ? r_layer.height - 1 - y : y;
			const int ny = p_clockwise ? x : r_layer.width - 1 - x;
			const uint8_t *s = r_layer.px(x, y);
			uint8_t *d = out.px(nx, ny);
			for (int i = 0; i < 4; i++) {
				d[i] = s[i];
			}
		}
	}
	r_layer = out;
}

// Nearest-neighbor resize (keeps pixel art crisp).
inline void resize_layer(Layer &r_layer, int p_w, int p_h) {
	p_w = std::max(p_w, 0);
	p_h = std::max(p_h, 0);
	Layer out = r_layer;
	out.resize(p_w, p_h);
	if (r_layer.width > 0 && r_layer.height > 0) {
		for (int y = 0; y < p_h; y++) {
			const int sy = std::min(r_layer.height - 1, (int)(((long long)(2 * y + 1) * r_layer.height) / (2LL * p_h)));
			for (int x = 0; x < p_w; x++) {
				const int sx = std::min(r_layer.width - 1, (int)(((long long)(2 * x + 1) * r_layer.width) / (2LL * p_w)));
				const uint8_t *s = r_layer.px(sx, sy);
				uint8_t *d = out.px(x, y);
				for (int i = 0; i < 4; i++) {
					d[i] = s[i];
				}
			}
		}
	}
	r_layer = out;
}

// ---------------------------------------------------------------------------------------------
// Presets.
// ---------------------------------------------------------------------------------------------

struct SizePreset {
	const char *name;
	int width;
	int height;
};

inline const std::vector<SizePreset> &size_presets() {
	static const std::vector<SizePreset> presets = {
		{ "Minecraft Skin 64x64", 64, 64 },
		{ "Minecraft Skin (legacy) 64x32", 64, 32 },
		{ "Block / Item 16x16", 16, 16 },
		{ "Block / Item 32x32", 32, 32 },
		{ "Square 8x8", 8, 8 },
		{ "Square 64x64", 64, 64 },
		{ "Square 128x128", 128, 128 },
		{ "Square 256x256", 256, 256 },
		{ "Square 512x512", 512, 512 },
		{ "Square 1024x1024", 1024, 1024 },
		{ "Square 2048x2048", 2048, 2048 },
	};
	return presets;
}

// ---------------------------------------------------------------------------------------------
// Document: layer stack + tools + history.
// ---------------------------------------------------------------------------------------------

struct Snapshot {
	int width = 0;
	int height = 0;
	int active = 0;
	std::vector<Layer> layers;

	size_t bytes() const {
		size_t n = 64;
		for (const Layer &l : layers) {
			n += l.rgba.size() + 64;
		}
		return n;
	}
};

// Each history entry stores the data of the *other* state: undo swaps it with the current data, and
// redo swaps again. So one entry costs one dirty rectangle (or one snapshot), not a before and an
// after copy, yet it still restores both directions exactly.
struct HistoryEntry {
	enum Kind {
		PIXELS, // pixels of `rect` on `layer`
		PROPS, // name/opacity/visibility/blend of `layer`
		STRUCTURE, // whole layer stack and canvas size
	};
	Kind kind = PIXELS;
	std::string label;
	int layer = 0;
	Rect rect;
	std::vector<uint8_t> data;
	LayerProps props;
	Snapshot snap;
	size_t cost = 0;

	size_t compute_cost() const { return data.size() + snap.bytes() + props.name.size() + label.size() + 96; }
};

struct UndoResult {
	bool applied = false;
	bool structure_changed = false; // layer list or canvas size changed: rebuild everything
	int layer = -1;
	Rect rect; // changed pixels (PIXELS entries)
	std::string label;
};

struct FillStyle {
	uint8_t r = 255, g = 255, b = 255;
	float opacity = 1.0f;
	int tolerance = 0;
	bool contiguous = true;
};

struct ShapeStyle {
	uint8_t r = 255, g = 255, b = 255;
	float opacity = 1.0f;
	bool filled = false;
	int thickness = 1;
	bool erase = false;
};

class Document {
public:
	int width = 0;
	int height = 0;
	std::vector<Layer> layers;
	int active = 0;

	// 0 = unlimited for either cap. The newest entry is always kept, even if it alone exceeds the cap.
	size_t max_steps = 200;
	size_t max_bytes = (size_t)256 * 1024 * 1024;

private:
	std::deque<HistoryEntry> undo_stack;
	std::deque<HistoryEntry> redo_stack;
	size_t undo_bytes = 0;

	bool editing = false;
	std::string edit_label;
	int edit_layer = -1;
	Layer edit_before; // copy of the layer when the edit began
	Rect edit_dirty;

	void _trim() {
		while (undo_stack.size() > 1 && ((max_steps && undo_stack.size() > max_steps) || (max_bytes && undo_bytes > max_bytes))) {
			undo_bytes -= undo_stack.front().cost;
			undo_stack.pop_front();
		}
	}
	void _push(HistoryEntry &&p_entry) {
		p_entry.cost = p_entry.compute_cost();
		undo_bytes += p_entry.cost;
		redo_stack.clear();
		undo_stack.push_back(std::move(p_entry));
		_trim();
	}
	Snapshot _snapshot() const {
		Snapshot s;
		s.width = width;
		s.height = height;
		s.active = active;
		s.layers = layers;
		return s;
	}
	void _restore(const Snapshot &p_snap) {
		width = p_snap.width;
		height = p_snap.height;
		active = p_snap.active;
		layers = p_snap.layers;
	}
	Layer *_active_layer() { return (active >= 0 && active < (int)layers.size()) ? &layers[active] : nullptr; }

	UndoResult _swap_entry(HistoryEntry &r_e) {
		UndoResult res;
		res.applied = true;
		res.label = r_e.label;
		switch (r_e.kind) {
			case HistoryEntry::PIXELS: {
				Layer &l = layers[r_e.layer];
				for (int y = 0; y < r_e.rect.h; y++) {
					uint8_t *a = &l.rgba[((size_t)(r_e.rect.y + y) * l.width + r_e.rect.x) * 4];
					uint8_t *b = &r_e.data[(size_t)y * r_e.rect.w * 4];
					std::swap_ranges(a, a + (size_t)r_e.rect.w * 4, b);
				}
				res.layer = r_e.layer;
				res.rect = r_e.rect;
			} break;
			case HistoryEntry::PROPS: {
				Layer &l = layers[r_e.layer];
				const LayerProps cur = l.props();
				l.set_props(r_e.props);
				r_e.props = cur;
				res.layer = r_e.layer;
			} break;
			case HistoryEntry::STRUCTURE: {
				Snapshot cur = _snapshot();
				_restore(r_e.snap);
				r_e.snap = std::move(cur);
				res.structure_changed = true;
			} break;
		}
		r_e.cost = r_e.compute_cost();
		return res;
	}

	// Runs a structural change (layer list or canvas size) as one undo step.
	template <class F>
	void _structure_edit(const char *p_label, F p_fn) {
		if (editing) {
			end_edit();
		}
		HistoryEntry e;
		e.kind = HistoryEntry::STRUCTURE;
		e.label = p_label;
		e.snap = _snapshot();
		p_fn();
		_push(std::move(e));
	}

	// Runs a whole-layer pixel change as one undo step.
	template <class F>
	Rect _whole_layer_edit(const char *p_label, F p_fn) {
		Layer *l = _active_layer();
		if (!l) {
			return Rect();
		}
		AutoEdit ae(this, p_label);
		p_fn(*l);
		mark_dirty(Rect::make(0, 0, l->width, l->height));
		return Rect::make(0, 0, l->width, l->height);
	}

	// Makes tool calls usable both inside an explicit begin_edit()/end_edit() session (a mouse drag)
	// and on their own (one call = one undo step).
	struct AutoEdit {
		Document *doc;
		bool owns;
		AutoEdit(Document *p_doc, const char *p_label) :
				doc(p_doc), owns(!p_doc->editing) {
			if (owns) {
				doc->begin_edit(p_label);
			}
		}
		~AutoEdit() {
			if (owns) {
				doc->end_edit();
			}
		}
	};

public:
	// ----- setup -----

	void init(int p_w, int p_h) {
		width = std::max(p_w, 1);
		height = std::max(p_h, 1);
		layers.clear();
		undo_stack.clear();
		redo_stack.clear();
		undo_bytes = 0;
		editing = false;
		edit_dirty = Rect();
		Layer l;
		l.name = "Layer 1";
		l.resize(width, height);
		layers.push_back(l);
		active = 0;
	}

	Rect canvas_rect() const { return Rect::make(0, 0, width, height); }

	// ----- edit sessions (one session = one undo step) -----

	bool in_edit() const { return editing; }
	const Rect &dirty() const { return edit_dirty; }

	bool begin_edit(const char *p_label = "Paint") {
		if (editing) {
			end_edit();
		}
		Layer *l = _active_layer();
		if (!l) {
			return false;
		}
		editing = true;
		edit_label = p_label;
		edit_layer = active;
		edit_before = *l;
		edit_dirty = Rect();
		return true;
	}

	void mark_dirty(const Rect &p_rect) {
		if (editing) {
			edit_dirty = edit_dirty.united(p_rect.intersected(canvas_rect()));
		}
	}

	// Commits the session as an undo step (nothing is recorded if no pixel actually changed).
	void end_edit() {
		if (!editing) {
			return;
		}
		editing = false;
		if (edit_layer < 0 || edit_layer >= (int)layers.size() || edit_dirty.empty()) {
			edit_before = Layer();
			return;
		}
		const Layer &now = layers[edit_layer];
		// Tight box of the pixels that really changed inside the dirty box.
		int x0 = width, y0 = height, x1 = -1, y1 = -1;
		for (int y = edit_dirty.y; y < edit_dirty.bottom(); y++) {
			for (int x = edit_dirty.x; x < edit_dirty.right(); x++) {
				const uint8_t *a = now.px(x, y);
				const uint8_t *b = edit_before.px(x, y);
				if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2] || a[3] != b[3]) {
					x0 = std::min(x0, x);
					x1 = std::max(x1, x);
					y0 = std::min(y0, y);
					y1 = std::max(y1, y);
				}
			}
		}
		if (x1 >= 0) {
			HistoryEntry e;
			e.kind = HistoryEntry::PIXELS;
			e.label = edit_label;
			e.layer = edit_layer;
			e.rect = Rect::make(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
			e.data.resize((size_t)e.rect.w * e.rect.h * 4);
			for (int y = 0; y < e.rect.h; y++) {
				const uint8_t *src = edit_before.px(e.rect.x, e.rect.y + y);
				std::copy(src, src + (size_t)e.rect.w * 4, &e.data[(size_t)y * e.rect.w * 4]);
			}
			_push(std::move(e));
		}
		edit_before = Layer();
	}

	// Puts the dirty area back to how it was when the session began and keeps the session open
	// (used to redraw a shape preview while the mouse moves). Returns the restored box.
	Rect revert_edit() {
		if (!editing || edit_layer < 0 || edit_layer >= (int)layers.size() || edit_dirty.empty()) {
			return Rect();
		}
		Layer &l = layers[edit_layer];
		for (int y = edit_dirty.y; y < edit_dirty.bottom(); y++) {
			const uint8_t *src = edit_before.px(edit_dirty.x, y);
			std::copy(src, src + (size_t)edit_dirty.w * 4, l.px(edit_dirty.x, y));
		}
		const Rect r = edit_dirty;
		edit_dirty = Rect();
		return r;
	}

	// Abandons the session: everything it painted is restored, no undo step is recorded.
	Rect cancel_edit() {
		const Rect r = revert_edit();
		editing = false;
		edit_before = Layer();
		return r;
	}

	// ----- painting tools (all act on the active layer, all return the changed pixel box) -----

	Rect paint_stroke_tool(float p_x0, float p_y0, float p_x1, float p_y1, const Brush &p_brush, const PaintOptions &p_opts) {
		Layer *l = _active_layer();
		if (!l) {
			return Rect();
		}
		AutoEdit ae(this, p_brush.erase ? "Erase" : "Paint");
		const Rect r = paint_stroke(*l, p_x0, p_y0, p_x1, p_y1, p_brush, p_opts);
		mark_dirty(r);
		return r;
	}

	Rect draw_line(int p_x0, int p_y0, int p_x1, int p_y1, const ShapeStyle &p_style, const PaintOptions &p_opts) {
		return _draw_shape(0, p_x0, p_y0, p_x1, p_y1, p_style, p_opts);
	}
	Rect draw_rect(int p_x0, int p_y0, int p_x1, int p_y1, const ShapeStyle &p_style, const PaintOptions &p_opts) {
		return _draw_shape(1, p_x0, p_y0, p_x1, p_y1, p_style, p_opts);
	}
	Rect draw_ellipse(int p_x0, int p_y0, int p_x1, int p_y1, const ShapeStyle &p_style, const PaintOptions &p_opts) {
		return _draw_shape(2, p_x0, p_y0, p_x1, p_y1, p_style, p_opts);
	}

	Rect flood_fill(int p_x, int p_y, const FillStyle &p_style, const PaintOptions &p_opts) {
		Layer *l = _active_layer();
		if (!l) {
			return Rect();
		}
		AutoEdit ae(this, "Fill");
		Mask mask;
		mask.init(l->width, l->height, p_opts.wrap);
		for (const Xform &t : symmetry_transforms(p_opts)) {
			double sx, sy;
			xform_point(t, p_x + 0.5, p_y + 0.5, l->width, l->height, sx, sy);
			fill_region(*l, mask, (int)std::floor(sx + 1e-4), (int)std::floor(sy + 1e-4), p_style.tolerance, p_style.contiguous);
		}
		const Rect r = apply_mask(*l, mask, p_style.r, p_style.g, p_style.b, p_style.opacity, false);
		mark_dirty(r);
		return r;
	}

	Color sample_active(int p_x, int p_y) const {
		if (active < 0 || active >= (int)layers.size()) {
			return Color();
		}
		return sample_layer(layers[active], p_x, p_y);
	}
	Color sample_all(int p_x, int p_y) const { return sample_composite(layers, width, height, p_x, p_y); }

	void composite(const Rect &p_region, uint8_t *r_out) const { composite_region(layers, width, height, p_region, r_out); }
	std::vector<uint8_t> composite_all() const {
		std::vector<uint8_t> out((size_t)width * height * 4, 0);
		composite(canvas_rect(), out.data());
		return out;
	}

	// ----- whole-layer pixel edits (one undo step each) -----

	Rect clear_active() {
		return _whole_layer_edit("Clear Layer", [](Layer &l) { std::fill(l.rgba.begin(), l.rgba.end(), (uint8_t)0); });
	}
	Rect invert_active() {
		return _whole_layer_edit("Invert", [](Layer &l) { adjust_invert(l); });
	}
	Rect brightness_contrast_active(float p_brightness, float p_contrast) {
		return _whole_layer_edit("Brightness / Contrast", [=](Layer &l) { adjust_brightness_contrast(l, p_brightness, p_contrast); });
	}
	Rect hue_saturation_active(float p_hue_degrees, float p_saturation) {
		return _whole_layer_edit("Hue / Saturation", [=](Layer &l) { adjust_hue_saturation(l, p_hue_degrees, p_saturation); });
	}
	Rect grayscale_active() {
		return _whole_layer_edit("Grayscale", [](Layer &l) { adjust_grayscale(l); });
	}
	Rect flip_active(bool p_horizontal) {
		return _whole_layer_edit(p_horizontal ? "Flip Layer Horizontally" : "Flip Layer Vertically", [=](Layer &l) { flip_layer(l, p_horizontal); });
	}

	// ----- layer stack (each one undo step) -----

	int add_layer(const std::string &p_name = "") {
		int result = -1;
		_structure_edit("Add Layer", [&]() {
			Layer l;
			l.name = p_name.empty() ? "Layer " + std::to_string(layers.size() + 1) : p_name;
			l.resize(width, height);
			const int at = std::min(std::max(active + 1, 0), (int)layers.size());
			layers.insert(layers.begin() + at, l);
			active = at;
			result = at;
		});
		return result;
	}

	// The last remaining layer cannot be deleted.
	bool delete_layer(int p_index) {
		if (layers.size() <= 1 || p_index < 0 || p_index >= (int)layers.size()) {
			return false;
		}
		_structure_edit("Delete Layer", [&]() {
			layers.erase(layers.begin() + p_index);
			active = std::min(std::max(p_index - 1, 0), (int)layers.size() - 1);
		});
		return true;
	}

	int duplicate_layer(int p_index) {
		if (p_index < 0 || p_index >= (int)layers.size()) {
			return -1;
		}
		int result = -1;
		_structure_edit("Duplicate Layer", [&]() {
			Layer copy = layers[p_index];
			copy.name += " copy";
			layers.insert(layers.begin() + p_index + 1, copy);
			active = p_index + 1;
			result = active;
		});
		return result;
	}

	// Draws the layer onto the one below it (using its blend mode and opacity) and removes it.
	bool merge_down(int p_index) {
		if (p_index < 1 || p_index >= (int)layers.size()) {
			return false;
		}
		_structure_edit("Merge Layer Down", [&]() {
			Layer &lower = layers[p_index - 1];
			const Layer &upper = layers[p_index];
			if (upper.visible) {
				for (int y = 0; y < height; y++) {
					for (int x = 0; x < width; x++) {
						blend_pixel(lower.px(x, y), upper.px(x, y), upper.blend, upper.opacity);
					}
				}
			}
			layers.erase(layers.begin() + p_index);
			active = p_index - 1;
		});
		return true;
	}

	// Moves a layer to a new stack position (clamped). Returns the final index, or -1 if nothing moved.
	int move_layer(int p_from, int p_to) {
		if (p_from < 0 || p_from >= (int)layers.size()) {
			return -1;
		}
		p_to = std::min(std::max(p_to, 0), (int)layers.size() - 1);
		if (p_to == p_from) {
			return -1;
		}
		_structure_edit("Move Layer", [&]() {
			Layer l = layers[p_from];
			layers.erase(layers.begin() + p_from);
			layers.insert(layers.begin() + p_to, l);
			active = p_to;
		});
		return p_to;
	}

	void set_active(int p_index) {
		if (p_index >= 0 && p_index < (int)layers.size()) {
			active = p_index;
		}
	}

	// Name / opacity / visibility / blend mode as one undo step (nothing recorded if unchanged).
	bool set_layer_props(int p_index, const LayerProps &p_props) {
		if (p_index < 0 || p_index >= (int)layers.size()) {
			return false;
		}
		if (editing) {
			end_edit();
		}
		Layer &l = layers[p_index];
		const LayerProps before = l.props();
		if (before.name == p_props.name && before.opacity == p_props.opacity && before.visible == p_props.visible && before.blend == p_props.blend) {
			return true;
		}
		HistoryEntry e;
		e.kind = HistoryEntry::PROPS;
		e.label = "Layer Properties";
		e.layer = p_index;
		e.props = before;
		l.set_props(p_props);
		_push(std::move(e));
		return true;
	}

	// ----- canvas transforms (all layers, one undo step each) -----

	void flip_canvas(bool p_horizontal) {
		_structure_edit(p_horizontal ? "Flip Canvas Horizontally" : "Flip Canvas Vertically", [&]() {
			for (Layer &l : layers) {
				flip_layer(l, p_horizontal);
			}
		});
	}
	void rotate_canvas(bool p_clockwise) {
		_structure_edit(p_clockwise ? "Rotate Canvas Clockwise" : "Rotate Canvas Counter-clockwise", [&]() {
			for (Layer &l : layers) {
				rotate_layer(l, p_clockwise);
			}
			std::swap(width, height);
		});
	}
	bool resize_canvas(int p_w, int p_h) {
		if (p_w < 1 || p_h < 1 || (p_w == width && p_h == height)) {
			return false;
		}
		_structure_edit("Resize Canvas", [&]() {
			for (Layer &l : layers) {
				resize_layer(l, p_w, p_h);
			}
			width = p_w;
			height = p_h;
		});
		return true;
	}

	// ----- history -----

	bool can_undo() const { return !undo_stack.empty(); }
	bool can_redo() const { return !redo_stack.empty(); }
	size_t undo_count() const { return undo_stack.size(); }
	size_t redo_count() const { return redo_stack.size(); }
	size_t history_bytes() const { return undo_bytes; }
	std::string undo_label() const { return undo_stack.empty() ? std::string() : undo_stack.back().label; }
	std::string redo_label() const { return redo_stack.empty() ? std::string() : redo_stack.back().label; }

	UndoResult undo() {
		if (editing) {
			end_edit();
		}
		if (undo_stack.empty()) {
			return UndoResult();
		}
		HistoryEntry e = std::move(undo_stack.back());
		undo_stack.pop_back();
		undo_bytes -= e.cost;
		const UndoResult r = _swap_entry(e);
		redo_stack.push_back(std::move(e));
		return r;
	}

	UndoResult redo() {
		if (editing) {
			end_edit();
		}
		if (redo_stack.empty()) {
			return UndoResult();
		}
		HistoryEntry e = std::move(redo_stack.back());
		redo_stack.pop_back();
		const UndoResult r = _swap_entry(e);
		undo_bytes += e.cost;
		undo_stack.push_back(std::move(e));
		_trim();
		return r;
	}

	void clear_history() {
		undo_stack.clear();
		redo_stack.clear();
		undo_bytes = 0;
	}

private:
	// kind: 0 line, 1 rect, 2 ellipse.
	Rect _draw_shape(int p_kind, int p_x0, int p_y0, int p_x1, int p_y1, const ShapeStyle &p_style, const PaintOptions &p_opts) {
		Layer *l = _active_layer();
		if (!l) {
			return Rect();
		}
		AutoEdit ae(this, p_kind == 0 ? "Line" : (p_kind == 1 ? "Rectangle" : "Ellipse"));
		Mask mask;
		mask.init(l->width, l->height, p_opts.wrap);
		if (p_kind == 0) {
			raster_line(mask, p_x0, p_y0, p_x1, p_y1, p_style.thickness);
		} else if (p_kind == 1) {
			raster_rect(mask, p_x0, p_y0, p_x1, p_y1, p_style.filled, p_style.thickness);
		} else {
			raster_ellipse(mask, p_x0, p_y0, p_x1, p_y1, p_style.filled, p_style.thickness);
		}
		symmetrize(mask, p_opts);
		const Rect r = apply_mask(*l, mask, p_style.r, p_style.g, p_style.b, p_style.opacity, p_style.erase);
		mark_dirty(r);
		return r;
	}
};

} // namespace TextureCore
