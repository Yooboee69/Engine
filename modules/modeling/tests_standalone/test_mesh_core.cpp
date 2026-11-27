/**************************************************************************/
/*  test_mesh_core.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "../mesh_core.h"

#include <cassert>
#include <cstdio>

using namespace ModelCore;

static bool near(double a, double b, double e = 1e-6) {
	return std::fabs(a - b) < e;
}

// Every directed edge must appear exactly once and be matched by exactly one opposite edge.
static bool closed_and_consistent(const Mesh &m) {
	std::map<std::pair<int, int>, int> directed;
	for (const Face &f : m.faces) {
		for (size_t i = 0; i < f.size(); i++) {
			directed[std::make_pair(f[i], f[(i + 1) % f.size()])]++;
		}
	}
	for (auto &kv : directed) {
		if (kv.second != 1) {
			return false;
		}
		if (!directed.count(std::make_pair(kv.first.second, kv.first.first))) {
			return false;
		}
	}
	return true;
}

static int count_edges(const Mesh &m) {
	std::set<std::pair<int, int>> e;
	for (const Face &f : m.faces) {
		for (size_t i = 0; i < f.size(); i++) {
			e.insert(edge_key(f[i], f[(i + 1) % f.size()]));
		}
	}
	return (int)e.size();
}

static bool all_outward(const Mesh &m) {
	for (const Face &f : m.faces) {
		if (dot(face_normal(m, f), face_center(m, f)) <= 0) {
			return false;
		}
	}
	return true;
}

static double max_radius(const Mesh &m) {
	double r = 0;
	for (const V3 &v : m.verts) {
		r = std::max(r, length(v));
	}
	return r;
}

int main() {
	// Primitives.
	Mesh cube = make_cube(V3(1, 1, 1));
	assert(cube.verts.size() == 8 && cube.faces.size() == 6);
	assert(closed_and_consistent(cube) && all_outward(cube));
	for (const Face &f : cube.faces) {
		assert(near(length(face_area_normal(cube, f)), 2.0)); // 2 * area of a unit square
	}
	Mesh cyl = make_cylinder(1, 2, 16, true);
	assert(cyl.faces.size() == 18 && closed_and_consistent(cyl) && all_outward(cyl));
	Mesh sph = make_sphere(1, 8, 12);
	assert(closed_and_consistent(sph) && all_outward(sph));
	assert(sph.verts.size() == 2 + 7 * 12 && sph.faces.size() == 12 + 6 * 12 + 12);
	Mesh plane = make_plane(2, 2, 4, 4);
	assert(plane.faces.size() == 16);
	for (const Face &f : plane.faces) {
		assert(near(face_normal(plane, f).y, 1.0));
	}

	// Catmull-Clark.
	Mesh c2 = make_cube(V3(2, 2, 2));
	Mesh s1 = subdivide_catmull_clark(c2);
	assert(s1.verts.size() == 26 && s1.faces.size() == 24);
	assert((int)s1.verts.size() - count_edges(s1) + (int)s1.faces.size() == 2);
	assert(closed_and_consistent(s1) && all_outward(s1));
	for (const Face &f : s1.faces) {
		assert(f.size() == 4);
	}
	// Known value: a cube corner moves to (5/9, 5/9, 5/9) after one step.
	bool found = false;
	for (const V3 &v : s1.verts) {
		if (near(v.x, 5.0 / 9) && near(v.y, 5.0 / 9) && near(v.z, 5.0 / 9)) {
			found = true;
		}
	}
	assert(found);
	Mesh s3 = subdivide_catmull_clark(subdivide_catmull_clark(s1));
	assert(s3.faces.size() == 24 * 16 && closed_and_consistent(s3) && all_outward(s3));
	// Rounded: the 1.732-radius corners are pulled in until the shape is nearly a sphere.
	double rmin = 1e9;
	for (const V3 &v : s3.verts) {
		rmin = std::min(rmin, length(v));
	}
	assert(max_radius(s3) < 0.9 && rmin > 0.8 && max_radius(s3) / rmin < 1.06);
	V3 centroid;
	for (const V3 &v : s3.verts) {
		centroid = centroid + v;
	}
	assert(length(centroid / (double)s3.verts.size()) < 1e-9);
	// Open mesh boundary rules.
	Mesh p1 = subdivide_catmull_clark(make_plane(1, 1, 1, 1));
	assert(p1.verts.size() == 9 && p1.faces.size() == 4);
	// Corner (-0.5,-0.5) with boundary neighbors (0.5,-0.5) and (-0.5,0.5) goes to (A + 6V + B) / 8.
	const V3 expect((0.5 + 6 * -0.5 + -0.5) / 8.0, 0, (-0.5 + 6 * -0.5 + 0.5) / 8.0);
	bool corner_ok = false;
	for (const V3 &v : p1.verts) {
		if (near(v.x, expect.x, 1e-9) && near(v.z, expect.z, 1e-9)) {
			corner_ok = true;
		}
	}
	assert(corner_ok);

	// Extrude.
	Mesh e = make_cube(V3(1, 1, 1));
	std::vector<int> top = select_faces_by_normal(e, V3(0, 1, 0), 5);
	assert(top.size() == 1);
	extrude_faces(e, top, 1.0);
	assert(e.verts.size() == 12 && e.faces.size() == 10);
	assert(closed_and_consistent(e) && all_outward(e));
	assert(near(face_center(e, e.faces[top[0]]).y, 1.5));
	Mesh e_in = make_cube(V3(1, 1, 1));
	extrude_faces(e_in, select_faces_by_normal(e_in, V3(0, 1, 0), 5), -0.25);
	assert(closed_and_consistent(e_in));
	V3 elo, ehi;
	bounds(e_in, elo, ehi);
	assert(near(ehi.y, 0.5) && near(elo.y, -0.5)); // Pushed in: the outer silhouette is unchanged.
	bool dented = false;
	for (const Face &f : e_in.faces) {
		if (f.size() == 4 && near(face_center(e_in, f).y, 0.25) && near(face_normal(e_in, f).y, 1.0)) {
			dented = true;
		}
	}
	assert(dented);
	Mesh e_all = make_cube(V3(1, 1, 1));
	std::vector<int> all_faces = { 0, 1, 2, 3, 4, 5 };
	extrude_faces(e_all, all_faces, 0.5);
	assert(e_all.verts.size() == 8 && e_all.faces.size() == 6 && closed_and_consistent(e_all));
	assert(near(max_radius(e_all), std::sqrt(3.0) * 0.5 + 0.5, 1e-6));

	// Inset.
	Mesh in = make_cube(V3(1, 1, 1));
	std::vector<int> topi = select_faces_by_normal(in, V3(0, 1, 0), 5);
	inset_faces(in, topi, 0.3);
	assert(in.verts.size() == 12 && in.faces.size() == 10 && closed_and_consistent(in) && all_outward(in));
	assert(near(face_normal(in, in.faces[topi[0]]).y, 1.0));
	assert(near(face_area_normal(in, in.faces[topi[0]]).y, 2.0 * 0.7 * 0.7)); // sides shrink to 70%

	// Delete.
	Mesh d = make_cube(V3(1, 1, 1));
	delete_faces(d, { 0 });
	assert(d.faces.size() == 5 && d.verts.size() == 8 && !closed_and_consistent(d));

	// Merge / mirror.
	Mesh w;
	w.verts = { V3(0, 0, 0), V3(1, 0, 0), V3(1, 1, 0), V3(0.0000001, 0, 0), V3(1, 0, 1) };
	w.faces = { { 0, 1, 2 }, { 3, 1, 4 } };
	assert(merge_by_distance(w, 1e-4) == 1 && w.verts.size() == 4);
	Mesh half = make_cube(V3(1, 1, 1));
	for (V3 &v : half.verts) {
		v.x += 0.5;
	}
	mirror(half, 0, 1e-6);
	assert(half.verts.size() == 12 && half.faces.size() == 12);
	V3 lo, hi;
	bounds(half, lo, hi);
	assert(near(lo.x, -1.0) && near(hi.x, 1.0));

	// Deformers.
	Mesh bm = make_plane(4, 1, 8, 1);
	bend(bm, 0, 1, M_PI / 2);
	const double R = 4.0 / (M_PI / 2);
	for (const V3 &v : bm.verts) {
		assert(near(std::sqrt(v.x * v.x + (v.y - R) * (v.y - R)), R, 1e-9)); // d = 0 points stay on the circle
	}
	Mesh bc = make_cube(V3(2, 2, 2));
	bend(bc, 0, 1, 1.0);
	// Every vertex keeps its offset d from the center of curvature: distance is R - d with d = +-1.
	const double Rc = 2.0 / 1.0;
	for (const V3 &v : bc.verts) {
		const double dist = std::sqrt(v.x * v.x + (v.y - Rc) * (v.y - Rc));
		assert(near(dist, Rc - 1.0, 1e-9) || near(dist, Rc + 1.0, 1e-9));
	}
	Mesh tw = make_cube(V3(2, 2, 2));
	twist(tw, 1, M_PI);
	for (const V3 &v : tw.verts) {
		assert(near(std::sqrt(v.x * v.x + v.z * v.z), std::sqrt(2.0))); // radius preserved
		assert(near(std::fabs(v.y), 1.0));
	}
	Mesh tp = make_cube(V3(2, 2, 2));
	taper(tp, 1, 1.0, 0.5);
	for (const V3 &v : tp.verts) {
		assert(near(std::fabs(v.x), v.y > 0 ? 0.5 : 1.0));
	}
	Mesh inf = make_sphere(1, 8, 12);
	inflate(inf, 0.1);
	for (const V3 &v : inf.verts) {
		assert(near(length(v), 1.1, 0.01)); // vertex normals of a faceted sphere are only nearly radial
	}
	Mesh sm = make_cube(V3(2, 2, 2));
	const double before = max_radius(sm);
	smooth(sm, 1, 0.5);
	assert(max_radius(sm) < before);

	// Render buffers.
	Buffers flat = to_buffers(cube, 0.0);
	assert(flat.positions.size() == 24 * 3 && flat.indices.size() == 36);
	for (size_t i = 0; i < flat.indices.size(); i += 3) {
		V3 p[3], n;
		for (int k = 0; k < 3; k++) {
			const uint32_t ix = flat.indices[i + k];
			p[k] = V3(flat.positions[ix * 3], flat.positions[ix * 3 + 1], flat.positions[ix * 3 + 2]);
			if (k == 0) {
				n = V3(flat.normals[ix * 3], flat.normals[ix * 3 + 1], flat.normals[ix * 3 + 2]);
			}
		}
		assert(near(length(n), 1.0, 1e-5));
		assert(dot(cross(p[1] - p[0], p[2] - p[0]), n) < 0); // clockwise = engine front face
	}
	std::set<int> cells;
	for (size_t i = 0; i < flat.uvs.size(); i += 2) {
		assert(flat.uvs[i] >= 0 && flat.uvs[i] <= 1 && flat.uvs[i + 1] >= 0 && flat.uvs[i + 1] <= 1);
	}
	for (size_t f = 0; f < 6; f++) {
		const float u = flat.uvs[f * 8], v = flat.uvs[f * 8 + 1];
		cells.insert((int)(u * 3) + 3 * (int)(v * 2));
	}
	assert(cells.size() == 6); // Each cube side has its own atlas cell.
	Buffers sm180 = to_buffers(cube, 180.0);
	for (size_t i = 0; i < sm180.normals.size(); i += 3) {
		assert(near(std::fabs(sm180.normals[i]), 0.57735, 1e-4));
	}
	Buffers autos = to_buffers(cube, 40.0);
	for (size_t i = 0; i < autos.normals.size(); i += 3) {
		const int axes = (std::fabs(autos.normals[i]) > 0.99) + (std::fabs(autos.normals[i + 1]) > 0.99) + (std::fabs(autos.normals[i + 2]) > 0.99);
		assert(axes == 1);
	}
	Buffers sb = to_buffers(sph, 180.0);
	for (size_t i = 0; i < sb.positions.size(); i += 3) {
		V3 p(sb.positions[i], sb.positions[i + 1], sb.positions[i + 2]);
		V3 n(sb.normals[i], sb.normals[i + 1], sb.normals[i + 2]);
		assert(dot(normalized(p), n) > 0.97);
	}

	printf("all mesh_core tests passed\n");
	return 0;
}
