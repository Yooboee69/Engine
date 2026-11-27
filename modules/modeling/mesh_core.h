/**************************************************************************/
/*  mesh_core.h                                                           */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent polygon mesh toolkit: primitives, Catmull-Clark subdivision, extrude, inset,
// bend / twist / taper deformers, mirror, weld and render-buffer generation (flat, smooth or
// angle-based shading plus a box-atlas UV layout). Faces are wound counter-clockwise seen from
// outside; to_buffers() flips them for the engine's clockwise front faces.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace ModelCore {

struct V3 {
	double x = 0, y = 0, z = 0;
	V3() {}
	V3(double p_x, double p_y, double p_z) :
			x(p_x), y(p_y), z(p_z) {}
	V3 operator+(const V3 &o) const { return V3(x + o.x, y + o.y, z + o.z); }
	V3 operator-(const V3 &o) const { return V3(x - o.x, y - o.y, z - o.z); }
	V3 operator*(double s) const { return V3(x * s, y * s, z * s); }
	V3 operator/(double s) const { return V3(x / s, y / s, z / s); }
	double &operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
	double operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};

inline double dot(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3 &a, const V3 &b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline double length(const V3 &a) { return std::sqrt(dot(a, a)); }
inline V3 normalized(const V3 &a) {
	const double l = length(a);
	return l > 1e-12 ? a / l : V3(0, 0, 0);
}

typedef std::vector<int> Face;

struct Mesh {
	std::vector<V3> verts;
	std::vector<Face> faces;
};

// ---------------------------------------------------------------------------------------------
// Face helpers
// ---------------------------------------------------------------------------------------------

inline V3 face_center(const Mesh &m, const Face &f) {
	V3 c;
	for (int i : f) {
		c = c + m.verts[i];
	}
	return f.empty() ? c : c / (double)f.size();
}

// Newell's method; the length equals twice the face area.
inline V3 face_area_normal(const Mesh &m, const Face &f) {
	V3 n;
	for (size_t i = 0; i < f.size(); i++) {
		const V3 &a = m.verts[f[i]];
		const V3 &b = m.verts[f[(i + 1) % f.size()]];
		n.x += (a.y - b.y) * (a.z + b.z);
		n.y += (a.z - b.z) * (a.x + b.x);
		n.z += (a.x - b.x) * (a.y + b.y);
	}
	return n;
}

inline V3 face_normal(const Mesh &m, const Face &f) {
	return normalized(face_area_normal(m, f));
}

inline void bounds(const Mesh &m, V3 &r_min, V3 &r_max) {
	if (m.verts.empty()) {
		r_min = r_max = V3();
		return;
	}
	r_min = r_max = m.verts[0];
	for (const V3 &v : m.verts) {
		for (int a = 0; a < 3; a++) {
			r_min[a] = std::min(r_min[a], v[a]);
			r_max[a] = std::max(r_max[a], v[a]);
		}
	}
}

inline std::pair<int, int> edge_key(int a, int b) {
	return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
}

// ---------------------------------------------------------------------------------------------
// Primitives
// ---------------------------------------------------------------------------------------------

inline Mesh make_cube(const V3 &p_size) {
	Mesh m;
	const double hx = p_size.x * 0.5, hy = p_size.y * 0.5, hz = p_size.z * 0.5;
	for (int i = 0; i < 8; i++) {
		m.verts.push_back(V3((i & 1) ? hx : -hx, (i & 2) ? hy : -hy, (i & 4) ? hz : -hz));
	}
	// Vertex index bits: x=1, y=2, z=4. Each quad is CCW seen from outside.
	const int f[6][4] = {
		{ 1, 3, 7, 5 }, // +x
		{ 0, 4, 6, 2 }, // -x
		{ 2, 6, 7, 3 }, // +y
		{ 0, 1, 5, 4 }, // -y
		{ 4, 5, 7, 6 }, // +z
		{ 0, 2, 3, 1 }, // -z
	};
	for (int i = 0; i < 6; i++) {
		m.faces.push_back(Face(f[i], f[i] + 4));
	}
	return m;
}

inline Mesh make_plane(double p_size_x, double p_size_z, int p_cells_x, int p_cells_z) {
	Mesh m;
	p_cells_x = std::max(1, p_cells_x);
	p_cells_z = std::max(1, p_cells_z);
	for (int z = 0; z <= p_cells_z; z++) {
		for (int x = 0; x <= p_cells_x; x++) {
			m.verts.push_back(V3((x / (double)p_cells_x - 0.5) * p_size_x, 0, (z / (double)p_cells_z - 0.5) * p_size_z));
		}
	}
	const int row = p_cells_x + 1;
	for (int z = 0; z < p_cells_z; z++) {
		for (int x = 0; x < p_cells_x; x++) {
			const int a = z * row + x;
			// Normal +y: (x, z) -> (x, z+1) -> (x+1, z+1) -> (x+1, z) is CCW seen from above.
			m.faces.push_back({ a, a + row, a + row + 1, a + 1 });
		}
	}
	return m;
}

inline Mesh make_cylinder(double p_radius, double p_height, int p_segments, bool p_caps) {
	Mesh m;
	p_segments = std::max(3, p_segments);
	for (int i = 0; i < p_segments; i++) {
		const double a = 2.0 * M_PI * i / p_segments;
		m.verts.push_back(V3(std::cos(a) * p_radius, -p_height * 0.5, std::sin(a) * p_radius));
	}
	for (int i = 0; i < p_segments; i++) {
		V3 v = m.verts[i];
		v.y = p_height * 0.5;
		m.verts.push_back(v);
	}
	for (int i = 0; i < p_segments; i++) {
		const int j = (i + 1) % p_segments;
		m.faces.push_back({ i, p_segments + i, p_segments + j, j });
	}
	if (p_caps) {
		Face bottom, top;
		for (int i = 0; i < p_segments; i++) {
			bottom.push_back(i);
			top.push_back(p_segments + (p_segments - 1 - i));
		}
		// Increasing angle winds toward -y, so the bottom keeps this order and the top is reversed.
		m.faces.push_back(bottom);
		m.faces.push_back(top);
	}
	return m;
}

inline Mesh make_sphere(double p_radius, int p_rings, int p_segments) {
	Mesh m;
	p_rings = std::max(2, p_rings);
	p_segments = std::max(3, p_segments);
	m.verts.push_back(V3(0, p_radius, 0)); // 0: north pole
	for (int r = 1; r < p_rings; r++) {
		const double phi = M_PI * r / p_rings;
		for (int s = 0; s < p_segments; s++) {
			const double th = 2.0 * M_PI * s / p_segments;
			m.verts.push_back(V3(std::sin(phi) * std::cos(th) * p_radius, std::cos(phi) * p_radius, std::sin(phi) * std::sin(th) * p_radius));
		}
	}
	const int south = (int)m.verts.size();
	m.verts.push_back(V3(0, -p_radius, 0));
	auto ring = [&](int r, int s) { return 1 + (r - 1) * p_segments + (s % p_segments); };
	for (int s = 0; s < p_segments; s++) {
		m.faces.push_back({ 0, ring(1, s + 1), ring(1, s) });
	}
	for (int r = 1; r < p_rings - 1; r++) {
		for (int s = 0; s < p_segments; s++) {
			m.faces.push_back({ ring(r, s), ring(r, s + 1), ring(r + 1, s + 1), ring(r + 1, s) });
		}
	}
	for (int s = 0; s < p_segments; s++) {
		m.faces.push_back({ south, ring(p_rings - 1, s), ring(p_rings - 1, s + 1) });
	}
	return m;
}

// ---------------------------------------------------------------------------------------------
// Topology helpers
// ---------------------------------------------------------------------------------------------

// Removes vertices no face references and renumbers the faces.
inline void remove_unused_vertices(Mesh &m) {
	std::vector<int> remap(m.verts.size(), -1);
	for (const Face &f : m.faces) {
		for (int i : f) {
			remap[i] = 0;
		}
	}
	std::vector<V3> nv;
	for (size_t i = 0; i < m.verts.size(); i++) {
		if (remap[i] == 0) {
			remap[i] = (int)nv.size();
			nv.push_back(m.verts[i]);
		}
	}
	for (Face &f : m.faces) {
		for (int &i : f) {
			i = remap[i];
		}
	}
	m.verts = nv;
}

inline void flip_normals(Mesh &m) {
	for (Face &f : m.faces) {
		std::reverse(f.begin(), f.end());
	}
}

// Welds vertices closer than p_distance and drops faces that collapse to fewer than 3 corners.
// Returns the number of vertices removed.
inline int merge_by_distance(Mesh &m, double p_distance) {
	const size_t before = m.verts.size();
	const double cell = std::max(p_distance, 1e-9);
	std::map<std::pair<long long, std::pair<long long, long long>>, std::vector<int>> grid;
	auto key = [&](const V3 &v, int dx, int dy, int dz) {
		return std::make_pair((long long)std::floor(v.x / cell) + dx, std::make_pair((long long)std::floor(v.y / cell) + dy, (long long)std::floor(v.z / cell) + dz));
	};
	std::vector<int> remap(m.verts.size(), -1);
	std::vector<V3> nv;
	for (size_t i = 0; i < m.verts.size(); i++) {
		int found = -1;
		for (int dx = -1; dx <= 1 && found < 0; dx++) {
			for (int dy = -1; dy <= 1 && found < 0; dy++) {
				for (int dz = -1; dz <= 1 && found < 0; dz++) {
					auto it = grid.find(key(m.verts[i], dx, dy, dz));
					if (it == grid.end()) {
						continue;
					}
					for (int cand : it->second) {
						if (length(nv[cand] - m.verts[i]) <= p_distance) {
							found = cand;
							break;
						}
					}
				}
			}
		}
		if (found < 0) {
			found = (int)nv.size();
			nv.push_back(m.verts[i]);
			grid[key(m.verts[i], 0, 0, 0)].push_back(found);
		}
		remap[i] = found;
	}
	std::vector<Face> nf;
	for (const Face &f : m.faces) {
		Face g;
		for (int i : f) {
			const int r = remap[i];
			if (g.empty() || g.back() != r) {
				g.push_back(r);
			}
		}
		while (g.size() > 1 && g.front() == g.back()) {
			g.pop_back();
		}
		std::set<int> unique(g.begin(), g.end());
		if (g.size() >= 3 && unique.size() == g.size()) {
			nf.push_back(g);
		}
	}
	m.verts = nv;
	m.faces = nf;
	remove_unused_vertices(m);
	return (int)(before - m.verts.size());
}

// ---------------------------------------------------------------------------------------------
// Catmull-Clark subdivision (handles open meshes with the boundary rules). Every result face is a
// quad. This is what turns a straight-edged cube into a smooth, rounded shape.
// ---------------------------------------------------------------------------------------------

inline Mesh subdivide_catmull_clark(const Mesh &m) {
	const int nv = (int)m.verts.size();
	const int nf = (int)m.faces.size();
	std::vector<V3> face_pts(nf);
	for (int f = 0; f < nf; f++) {
		face_pts[f] = face_center(m, m.faces[f]);
	}
	// Edge -> adjacent faces.
	std::map<std::pair<int, int>, std::vector<int>> edge_faces;
	for (int f = 0; f < nf; f++) {
		const Face &face = m.faces[f];
		for (size_t i = 0; i < face.size(); i++) {
			edge_faces[edge_key(face[i], face[(i + 1) % face.size()])].push_back(f);
		}
	}
	std::map<std::pair<int, int>, int> edge_point_index;
	Mesh out;
	out.verts.resize(nv);
	// Edge points are appended after the (updated) original vertices and the face points.
	std::vector<int> face_point_index(nf);
	for (int f = 0; f < nf; f++) {
		face_point_index[f] = (int)out.verts.size();
		out.verts.push_back(face_pts[f]);
	}
	for (auto &kv : edge_faces) {
		const V3 &a = m.verts[kv.first.first];
		const V3 &b = m.verts[kv.first.second];
		V3 p = (a + b) * 0.5;
		if (kv.second.size() == 2) {
			p = (a + b + face_pts[kv.second[0]] + face_pts[kv.second[1]]) * 0.25;
		}
		edge_point_index[kv.first] = (int)out.verts.size();
		out.verts.push_back(p);
	}
	// Updated original vertices.
	std::vector<std::vector<int>> vert_faces(nv);
	std::vector<std::vector<int>> vert_edge_other(nv);
	std::vector<std::vector<int>> vert_boundary_other(nv);
	for (int f = 0; f < nf; f++) {
		for (int i : m.faces[f]) {
			vert_faces[i].push_back(f);
		}
	}
	for (auto &kv : edge_faces) {
		vert_edge_other[kv.first.first].push_back(kv.first.second);
		vert_edge_other[kv.first.second].push_back(kv.first.first);
		if (kv.second.size() != 2) {
			vert_boundary_other[kv.first.first].push_back(kv.first.second);
			vert_boundary_other[kv.first.second].push_back(kv.first.first);
		}
	}
	for (int v = 0; v < nv; v++) {
		const V3 &p = m.verts[v];
		const int n = (int)vert_faces[v].size();
		if (n == 0) {
			out.verts[v] = p;
		} else if (vert_boundary_other[v].empty()) {
			V3 q, r;
			for (int f : vert_faces[v]) {
				q = q + face_pts[f];
			}
			q = q / (double)n;
			for (int o : vert_edge_other[v]) {
				r = r + (p + m.verts[o]) * 0.5;
			}
			r = r / (double)vert_edge_other[v].size();
			out.verts[v] = (q + r * 2.0 + p * (double)(n - 3)) / (double)n;
		} else if (vert_boundary_other[v].size() == 2) {
			out.verts[v] = (m.verts[vert_boundary_other[v][0]] + p * 6.0 + m.verts[vert_boundary_other[v][1]]) / 8.0;
		} else {
			out.verts[v] = p; // Corner of a non-manifold fan: keep in place.
		}
	}
	for (int f = 0; f < nf; f++) {
		const Face &face = m.faces[f];
		const size_t n = face.size();
		for (size_t i = 0; i < n; i++) {
			const int prev = face[(i + n - 1) % n];
			const int cur = face[i];
			const int next = face[(i + 1) % n];
			out.faces.push_back({ cur, edge_point_index[edge_key(cur, next)], face_point_index[f], edge_point_index[edge_key(prev, cur)] });
		}
	}
	return out;
}

// ---------------------------------------------------------------------------------------------
// Face operations
// ---------------------------------------------------------------------------------------------

// Pushes the selected faces out along their (smoothed per-vertex) normals and joins them to the
// rest of the mesh with side walls. A negative distance extrudes inward.
inline void extrude_faces(Mesh &m, const std::vector<int> &p_faces, double p_distance) {
	std::set<int> selected;
	for (int f : p_faces) {
		if (f >= 0 && f < (int)m.faces.size()) {
			selected.insert(f);
		}
	}
	if (selected.empty()) {
		return;
	}
	std::map<int, V3> vertex_normal;
	std::map<std::pair<int, int>, int> edge_count;
	for (int f : selected) {
		const Face &face = m.faces[f];
		const V3 n = face_area_normal(m, face);
		for (size_t i = 0; i < face.size(); i++) {
			vertex_normal[face[i]] = vertex_normal[face[i]] + n;
			edge_count[edge_key(face[i], face[(i + 1) % face.size()])]++;
		}
	}
	std::map<int, int> clone;
	for (auto &kv : vertex_normal) {
		clone[kv.first] = (int)m.verts.size();
		m.verts.push_back(m.verts[kv.first] + normalized(kv.second) * p_distance);
	}
	std::vector<Face> walls;
	for (int f : selected) {
		Face &face = m.faces[f];
		const Face old = face;
		for (size_t i = 0; i < old.size(); i++) {
			const int a = old[i], b = old[(i + 1) % old.size()];
			if (edge_count[edge_key(a, b)] == 1) {
				walls.push_back({ a, b, clone[b], clone[a] });
			}
		}
		for (int &i : face) {
			i = clone[i];
		}
	}
	for (const Face &w : walls) {
		m.faces.push_back(w);
	}
	remove_unused_vertices(m);
}

// Shrinks each selected face toward its center by p_amount (0..1) and fills the gap with a ring
// of quads. Selected faces keep their index (they become the inner faces).
inline void inset_faces(Mesh &m, const std::vector<int> &p_faces, double p_amount) {
	p_amount = std::min(std::max(p_amount, 0.0), 0.95);
	std::set<int> done;
	std::vector<Face> ring;
	for (int f : p_faces) {
		if (f < 0 || f >= (int)m.faces.size() || !done.insert(f).second) {
			continue;
		}
		const Face old = m.faces[f];
		const V3 c = face_center(m, old);
		std::vector<int> inner;
		for (int v : old) {
			inner.push_back((int)m.verts.size());
			m.verts.push_back(m.verts[v] + (c - m.verts[v]) * p_amount);
		}
		for (size_t i = 0; i < old.size(); i++) {
			const size_t j = (i + 1) % old.size();
			ring.push_back({ old[i], old[j], inner[j], inner[i] });
		}
		m.faces[f] = inner;
	}
	for (const Face &r : ring) {
		m.faces.push_back(r);
	}
}

inline void delete_faces(Mesh &m, const std::vector<int> &p_faces) {
	std::set<int> del(p_faces.begin(), p_faces.end());
	std::vector<Face> kept;
	for (int f = 0; f < (int)m.faces.size(); f++) {
		if (!del.count(f)) {
			kept.push_back(m.faces[f]);
		}
	}
	m.faces = kept;
	remove_unused_vertices(m);
}

// Faces whose normal is within p_tolerance_degrees of p_direction.
inline std::vector<int> select_faces_by_normal(const Mesh &m, const V3 &p_direction, double p_tolerance_degrees) {
	std::vector<int> out;
	const V3 d = normalized(p_direction);
	const double cos_tol = std::cos(p_tolerance_degrees * M_PI / 180.0);
	for (int f = 0; f < (int)m.faces.size(); f++) {
		if (dot(face_normal(m, m.faces[f]), d) >= cos_tol - 1e-9) {
			out.push_back(f);
		}
	}
	return out;
}

// ---------------------------------------------------------------------------------------------
// Deformers. p_axis is 0 (x), 1 (y) or 2 (z).
// ---------------------------------------------------------------------------------------------

// Bends the mesh along p_axis. p_angle (radians) is the total angle across the mesh length; the
// bend happens toward p_bend_axis. Arc length along the axis is preserved.
inline void bend(Mesh &m, int p_axis, int p_bend_axis, double p_angle) {
	if (std::fabs(p_angle) < 1e-9 || p_axis == p_bend_axis || m.verts.empty()) {
		return;
	}
	V3 lo, hi;
	bounds(m, lo, hi);
	const double len = hi[p_axis] - lo[p_axis];
	if (len < 1e-12) {
		return;
	}
	const double mid = (hi[p_axis] + lo[p_axis]) * 0.5;
	const double k = p_angle / len;
	const double R = 1.0 / k;
	for (V3 &v : m.verts) {
		const double theta = k * (v[p_axis] - mid);
		const double d = v[p_bend_axis];
		v[p_axis] = mid + (R - d) * std::sin(theta);
		v[p_bend_axis] = R - (R - d) * std::cos(theta);
	}
}

// Rotates slices around p_axis; the total twist (radians) is spread over the mesh length.
inline void twist(Mesh &m, int p_axis, double p_angle) {
	if (m.verts.empty()) {
		return;
	}
	V3 lo, hi;
	bounds(m, lo, hi);
	const double len = hi[p_axis] - lo[p_axis];
	if (len < 1e-12) {
		return;
	}
	const double mid = (hi[p_axis] + lo[p_axis]) * 0.5;
	const int a = (p_axis + 1) % 3, b = (p_axis + 2) % 3;
	for (V3 &v : m.verts) {
		const double th = p_angle * (v[p_axis] - mid) / len;
		const double c = std::cos(th), s = std::sin(th);
		const double x = v[a], y = v[b];
		v[a] = x * c - y * s;
		v[b] = x * s + y * c;
	}
}

// Scales the cross-section by p_scale_min at the low end of p_axis and p_scale_max at the high end.
inline void taper(Mesh &m, int p_axis, double p_scale_min, double p_scale_max) {
	if (m.verts.empty()) {
		return;
	}
	V3 lo, hi;
	bounds(m, lo, hi);
	const double len = hi[p_axis] - lo[p_axis];
	if (len < 1e-12) {
		return;
	}
	const int a = (p_axis + 1) % 3, b = (p_axis + 2) % 3;
	for (V3 &v : m.verts) {
		const double t = (v[p_axis] - lo[p_axis]) / len;
		const double s = p_scale_min + (p_scale_max - p_scale_min) * t;
		v[a] *= s;
		v[b] *= s;
	}
}

inline std::vector<V3> vertex_normals(const Mesh &m) {
	std::vector<V3> n(m.verts.size());
	for (const Face &f : m.faces) {
		const V3 fn = face_area_normal(m, f);
		for (int i : f) {
			n[i] = n[i] + fn;
		}
	}
	for (V3 &v : n) {
		v = normalized(v);
	}
	return n;
}

// Moves every vertex along its normal (like Blender's "Shrink/Fatten").
inline void inflate(Mesh &m, double p_amount) {
	const std::vector<V3> n = vertex_normals(m);
	for (size_t i = 0; i < m.verts.size(); i++) {
		m.verts[i] = m.verts[i] + n[i] * p_amount;
	}
}

// Laplacian smoothing: p_factor (0..1) of the way toward the neighbor average, p_iterations times.
inline void smooth(Mesh &m, int p_iterations, double p_factor) {
	std::vector<std::set<int>> nb(m.verts.size());
	for (const Face &f : m.faces) {
		for (size_t i = 0; i < f.size(); i++) {
			const int a = f[i], b = f[(i + 1) % f.size()];
			nb[a].insert(b);
			nb[b].insert(a);
		}
	}
	for (int it = 0; it < p_iterations; it++) {
		std::vector<V3> next = m.verts;
		for (size_t i = 0; i < m.verts.size(); i++) {
			if (nb[i].empty()) {
				continue;
			}
			V3 avg;
			for (int o : nb[i]) {
				avg = avg + m.verts[o];
			}
			avg = avg / (double)nb[i].size();
			next[i] = m.verts[i] + (avg - m.verts[i]) * p_factor;
		}
		m.verts = next;
	}
}

// Appends a mirrored copy across the plane through the origin perpendicular to p_axis and welds
// vertices lying on the plane. The mirrored faces are flipped to keep outward normals.
inline void mirror(Mesh &m, int p_axis, double p_weld_distance) {
	const int base = (int)m.verts.size();
	const size_t face_count = m.faces.size();
	for (int i = 0; i < base; i++) {
		V3 v = m.verts[i];
		v[p_axis] = -v[p_axis];
		m.verts.push_back(v);
	}
	for (size_t f = 0; f < face_count; f++) {
		Face g;
		for (int i : m.faces[f]) {
			g.push_back(i + base);
		}
		std::reverse(g.begin(), g.end());
		m.faces.push_back(g);
	}
	merge_by_distance(m, p_weld_distance);
}

// ---------------------------------------------------------------------------------------------
// Render buffers
// ---------------------------------------------------------------------------------------------

struct Buffers {
	std::vector<float> positions; // xyz
	std::vector<float> normals; // xyz
	std::vector<float> uvs; // uv
	std::vector<uint32_t> indices; // clockwise front faces (engine convention)
};

// p_smooth_angle_degrees: 0 = flat shading, 180 = fully smooth, in between = auto-smooth where
// faces whose normals differ by less than the angle share a smoothed normal.
// UVs use a box atlas: each face is projected along its dominant axis into one of six cells of a
// 3x2 grid, so no two differently oriented faces ever share texels and the result is paintable.
inline Buffers to_buffers(const Mesh &m, double p_smooth_angle_degrees) {
	Buffers b;
	V3 lo, hi;
	bounds(m, lo, hi);
	const double cos_limit = std::cos(std::min(std::max(p_smooth_angle_degrees, 0.0), 180.0) * M_PI / 180.0);
	std::vector<std::vector<int>> vert_faces(m.verts.size());
	std::vector<V3> fnorm(m.faces.size()), farea(m.faces.size());
	for (size_t f = 0; f < m.faces.size(); f++) {
		farea[f] = face_area_normal(m, m.faces[f]);
		fnorm[f] = normalized(farea[f]);
		for (int i : m.faces[f]) {
			vert_faces[i].push_back((int)f);
		}
	}
	const double pad = 0.01;
	for (size_t f = 0; f < m.faces.size(); f++) {
		const Face &face = m.faces[f];
		if (face.size() < 3) {
			continue;
		}
		const V3 n = fnorm[f];
		const double ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
		const int axis = (ax >= ay && ax >= az) ? 0 : (ay >= az ? 1 : 2);
		const int sign = n[axis] >= 0 ? 0 : 1;
		const int cell = axis * 2 + sign; // 0..5
		const int cu = (axis + 1) % 3, cv = (axis + 2) % 3;
		const double su = std::max(hi[cu] - lo[cu], 1e-9), sv = std::max(hi[cv] - lo[cv], 1e-9);
		const uint32_t first = (uint32_t)(b.positions.size() / 3);
		for (int vi : face) {
			// Smoothed normal.
			V3 sn;
			for (int of : vert_faces[vi]) {
				if (dot(fnorm[of], n) >= cos_limit - 1e-9) {
					sn = sn + farea[of];
				}
			}
			sn = normalized(sn);
			if (length(sn) < 0.5) {
				sn = n;
			}
			const V3 &p = m.verts[vi];
			b.positions.push_back((float)p.x);
			b.positions.push_back((float)p.y);
			b.positions.push_back((float)p.z);
			b.normals.push_back((float)sn.x);
			b.normals.push_back((float)sn.y);
			b.normals.push_back((float)sn.z);
			double u = (p[cu] - lo[cu]) / su, v = (p[cv] - lo[cv]) / sv;
			if (sign == 1) {
				u = 1.0 - u; // Mirror the back side so text reads correctly when viewed from behind.
			}
			u = pad + u * (1.0 - 2 * pad);
			v = pad + v * (1.0 - 2 * pad);
			const int col = cell % 3, row = cell / 3;
			b.uvs.push_back((float)((col + u) / 3.0));
			b.uvs.push_back((float)((row + (1.0 - v)) / 2.0));
		}
		for (size_t i = 1; i + 1 < face.size(); i++) {
			// Engine front faces are clockwise: reverse our CCW fan.
			b.indices.push_back(first);
			b.indices.push_back(first + (uint32_t)i + 1);
			b.indices.push_back(first + (uint32_t)i);
		}
	}
	return b;
}

} // namespace ModelCore
