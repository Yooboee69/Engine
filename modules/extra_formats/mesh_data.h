/**************************************************************************/
/*  mesh_data.h                                                           */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-free triangle mesh container and the small mesh operations the STL / PLY / MagicaVoxel
// importers share. Nothing here includes engine headers, so it is tested on its own.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace ExtraFormats {

struct MeshData {
	std::vector<float> positions; // x, y, z per vertex
	std::vector<float> normals; // x, y, z per vertex, or empty
	std::vector<float> colors; // r, g, b, a per vertex (0..1, sRGB as stored in the file), or empty
	std::vector<uint32_t> indices; // three per triangle
	std::vector<std::string> warnings;

	size_t vertex_count() const { return positions.size() / 3; }
	size_t triangle_count() const { return indices.size() / 3; }
};

enum class UpAxis {
	Y, // keep coordinates
	Z, // the file is Z-up: rotate so that Z becomes Y
};

// Checks sizes, index ranges and that every number is finite. Returns false and fills r_error otherwise.
inline bool validate_mesh(const MeshData &p_mesh, std::string &r_error) {
	const size_t vc = p_mesh.vertex_count();
	if (p_mesh.positions.size() % 3 != 0) {
		r_error = "Position array size is not a multiple of 3.";
		return false;
	}
	if (!p_mesh.normals.empty() && p_mesh.normals.size() != vc * 3) {
		r_error = "Normal array size does not match the vertex count.";
		return false;
	}
	if (!p_mesh.colors.empty() && p_mesh.colors.size() != vc * 4) {
		r_error = "Color array size does not match the vertex count.";
		return false;
	}
	if (p_mesh.indices.size() % 3 != 0) {
		r_error = "Index count is not a multiple of 3.";
		return false;
	}
	for (uint32_t i : p_mesh.indices) {
		if (i >= vc) {
			r_error = "A triangle refers to a vertex that does not exist.";
			return false;
		}
	}
	for (float f : p_mesh.positions) {
		if (!std::isfinite(f)) {
			r_error = "A vertex position is not a finite number.";
			return false;
		}
	}
	for (float f : p_mesh.normals) {
		if (!std::isfinite(f)) {
			r_error = "A normal is not a finite number.";
			return false;
		}
	}
	return true;
}

// Files store triangles counter-clockwise; the engine's front faces are clockwise. Swaps two
// indices of every triangle so the visible side stays the outside.
inline void flip_winding(MeshData &r_mesh) {
	for (size_t i = 0; i + 2 < r_mesh.indices.size(); i += 3) {
		const uint32_t t = r_mesh.indices[i + 1];
		r_mesh.indices[i + 1] = r_mesh.indices[i + 2];
		r_mesh.indices[i + 2] = t;
	}
}

// Multiplies positions by p_scale and, for Z-up files, rotates by -90 degrees about X
// ((x, y, z) -> (x, z, -y)), which keeps handedness and winding. Normals are rotated too.
inline void apply_transform(MeshData &r_mesh, float p_scale, UpAxis p_up) {
	for (size_t i = 0; i + 2 < r_mesh.positions.size(); i += 3) {
		float x = r_mesh.positions[i] * p_scale;
		float y = r_mesh.positions[i + 1] * p_scale;
		float z = r_mesh.positions[i + 2] * p_scale;
		if (p_up == UpAxis::Z) {
			const float ny = z;
			const float nz = -y;
			y = ny;
			z = nz;
		}
		r_mesh.positions[i] = x;
		r_mesh.positions[i + 1] = y;
		r_mesh.positions[i + 2] = z;
	}
	if (p_up == UpAxis::Z) {
		for (size_t i = 0; i + 2 < r_mesh.normals.size(); i += 3) {
			const float y = r_mesh.normals[i + 1];
			const float z = r_mesh.normals[i + 2];
			r_mesh.normals[i + 1] = z;
			r_mesh.normals[i + 2] = -y;
		}
	}
}

// Moves the mesh so it stands on y = 0 and is centred in x and z (bounding-box centre).
inline void recenter_on_ground(MeshData &r_mesh) {
	if (r_mesh.positions.size() < 3) {
		return;
	}
	float lo[3] = { r_mesh.positions[0], r_mesh.positions[1], r_mesh.positions[2] };
	float hi[3] = { lo[0], lo[1], lo[2] };
	for (size_t i = 0; i + 2 < r_mesh.positions.size(); i += 3) {
		for (int k = 0; k < 3; k++) {
			const float v = r_mesh.positions[i + k];
			if (v < lo[k]) {
				lo[k] = v;
			}
			if (v > hi[k]) {
				hi[k] = v;
			}
		}
	}
	const float dx = (lo[0] + hi[0]) * 0.5f;
	const float dz = (lo[2] + hi[2]) * 0.5f;
	for (size_t i = 0; i + 2 < r_mesh.positions.size(); i += 3) {
		r_mesh.positions[i] -= dx;
		r_mesh.positions[i + 1] -= lo[1];
		r_mesh.positions[i + 2] -= dz;
	}
}

namespace Detail {

inline void cross_of(const float *p_a, const float *p_b, const float *p_c, double r_n[3]) {
	const double ux = (double)p_b[0] - p_a[0], uy = (double)p_b[1] - p_a[1], uz = (double)p_b[2] - p_a[2];
	const double vx = (double)p_c[0] - p_a[0], vy = (double)p_c[1] - p_a[1], vz = (double)p_c[2] - p_a[2];
	r_n[0] = uy * vz - uz * vy;
	r_n[1] = uz * vx - ux * vz;
	r_n[2] = ux * vy - uy * vx;
}

inline void store_unit(const double p_n[3], float *r_out) {
	const double len = std::sqrt(p_n[0] * p_n[0] + p_n[1] * p_n[1] + p_n[2] * p_n[2]);
	if (len > 1e-30) {
		r_out[0] = (float)(p_n[0] / len);
		r_out[1] = (float)(p_n[1] / len);
		r_out[2] = (float)(p_n[2] / len);
	} else {
		r_out[0] = 0.0f;
		r_out[1] = 1.0f;
		r_out[2] = 0.0f;
	}
}

} // namespace Detail

// Gives every triangle its own three vertices with the triangle's flat normal (computed from the
// counter-clockwise winding, so call this BEFORE flip_winding). Colors are copied along.
inline MeshData make_flat_shaded(const MeshData &p_in) {
	MeshData out;
	out.warnings = p_in.warnings;
	const size_t tris = p_in.triangle_count();
	out.positions.reserve(tris * 9);
	out.normals.reserve(tris * 9);
	out.indices.reserve(tris * 3);
	const bool has_colors = !p_in.colors.empty();
	if (has_colors) {
		out.colors.reserve(tris * 12);
	}
	for (size_t t = 0; t < tris; t++) {
		const float *v[3];
		for (int k = 0; k < 3; k++) {
			v[k] = &p_in.positions[(size_t)p_in.indices[t * 3 + k] * 3];
		}
		double n[3];
		Detail::cross_of(v[0], v[1], v[2], n);
		float unit[3];
		Detail::store_unit(n, unit);
		for (int k = 0; k < 3; k++) {
			out.positions.insert(out.positions.end(), v[k], v[k] + 3);
			out.normals.insert(out.normals.end(), unit, unit + 3);
			if (has_colors) {
				const float *c = &p_in.colors[(size_t)p_in.indices[t * 3 + k] * 4];
				out.colors.insert(out.colors.end(), c, c + 4);
			}
			out.indices.push_back((uint32_t)(t * 3 + k));
		}
	}
	return out;
}

// Merges vertices with identical position (and color, when present) so neighbouring triangles
// share them. Normals are dropped; call compute_smooth_normals afterwards.
inline MeshData weld_vertices(const MeshData &p_in) {
	MeshData out;
	out.warnings = p_in.warnings;
	const bool has_colors = !p_in.colors.empty();
	const size_t vc = p_in.vertex_count();
	std::vector<uint32_t> remap(vc);
	// Key = the raw bits of position (+ color), compared exactly. -0.0 is folded into +0.0 first.
	struct KeyHash {
		size_t operator()(const std::vector<uint32_t> &k) const {
			uint64_t h = 1469598103934665603ULL;
			for (uint32_t w : k) {
				h = (h ^ w) * 1099511628211ULL;
			}
			return (size_t)h;
		}
	};
	std::unordered_map<std::vector<uint32_t>, uint32_t, KeyHash> seen;
	seen.reserve(vc);
	for (size_t i = 0; i < vc; i++) {
		std::vector<uint32_t> key(has_colors ? 7 : 3);
		for (int k = 0; k < 3; k++) {
			float f = p_in.positions[i * 3 + k];
			if (f == 0.0f) {
				f = 0.0f;
			}
			std::memcpy(&key[k], &f, 4);
		}
		if (has_colors) {
			for (int k = 0; k < 4; k++) {
				std::memcpy(&key[3 + k], &p_in.colors[i * 4 + k], 4);
			}
		}
		auto it = seen.find(key);
		if (it == seen.end()) {
			const uint32_t id = (uint32_t)(out.positions.size() / 3);
			seen.emplace(std::move(key), id);
			out.positions.insert(out.positions.end(), p_in.positions.begin() + i * 3, p_in.positions.begin() + i * 3 + 3);
			if (has_colors) {
				out.colors.insert(out.colors.end(), p_in.colors.begin() + i * 4, p_in.colors.begin() + i * 4 + 4);
			}
			remap[i] = id;
		} else {
			remap[i] = it->second;
		}
	}
	out.indices.reserve(p_in.indices.size());
	for (uint32_t idx : p_in.indices) {
		out.indices.push_back(remap[idx]);
	}
	return out;
}

// Area-weighted vertex normals from the counter-clockwise winding (call BEFORE flip_winding).
inline void compute_smooth_normals(MeshData &r_mesh) {
	const size_t vc = r_mesh.vertex_count();
	std::vector<double> acc(vc * 3, 0.0);
	for (size_t t = 0; t < r_mesh.triangle_count(); t++) {
		const uint32_t a = r_mesh.indices[t * 3], b = r_mesh.indices[t * 3 + 1], c = r_mesh.indices[t * 3 + 2];
		double n[3];
		Detail::cross_of(&r_mesh.positions[(size_t)a * 3], &r_mesh.positions[(size_t)b * 3], &r_mesh.positions[(size_t)c * 3], n);
		const uint32_t ids[3] = { a, b, c };
		for (int k = 0; k < 3; k++) {
			for (int j = 0; j < 3; j++) {
				acc[(size_t)ids[k] * 3 + j] += n[j];
			}
		}
	}
	r_mesh.normals.assign(vc * 3, 0.0f);
	for (size_t i = 0; i < vc; i++) {
		Detail::store_unit(&acc[i * 3], &r_mesh.normals[i * 3]);
	}
}

} // namespace ExtraFormats
