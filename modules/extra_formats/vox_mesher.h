/**************************************************************************/
/*  vox_mesher.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Turns a parsed MagicaVoxel file into a triangle mesh: every voxel face that touches an empty cell
// becomes a quad (hidden faces are not emitted), colored from the palette. The mesh is in the
// file's own space (right-handed, Z up, one unit per voxel, counter-clockwise outside faces), so it
// goes through the same flip_winding / apply_transform steps as the other formats.

#include "mesh_data.h"
#include "vox_parser.h"

#include <algorithm>
#include <unordered_map>

namespace ExtraFormats {

struct VoxMeshOptions {
	uint64_t max_voxels = 4000000;
};

struct VoxMeshResult {
	bool ok = false;
	std::string error;
	MeshData mesh;
	uint64_t voxel_count = 0;
};

struct VoxInstance {
	int32_t model = 0;
	int32_t rot[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	int32_t trans[3] = { 0, 0, 0 };
};

namespace VoxDetail {

struct Xform {
	int32_t r[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	int32_t t[3] = { 0, 0, 0 };
};

// parent applied after child: p' = Rp * (Rc * p + tc) + tp
inline Xform compose(const Xform &p_parent, const Xform &p_child) {
	Xform o;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			int32_t s = 0;
			for (int k = 0; k < 3; k++) {
				s += p_parent.r[i][k] * p_child.r[k][j];
			}
			o.r[i][j] = s;
		}
		int32_t s = p_parent.t[i];
		for (int k = 0; k < 3; k++) {
			s += p_parent.r[i][k] * p_child.t[k];
		}
		o.t[i] = s;
	}
	return o;
}

inline void walk(const VoxFile &p_file, int32_t p_id, const Xform &p_xf, std::vector<int32_t> &r_path, uint32_t &r_budget, std::vector<VoxInstance> &r_out, std::vector<std::string> &r_warn, bool &r_rotated) {
	if (r_path.size() > 64) {
		r_warn.push_back("The scene graph is nested too deeply; part of it was ignored.");
		return;
	}
	if (std::find(r_path.begin(), r_path.end(), p_id) != r_path.end()) {
		r_warn.push_back("The scene graph loops back on itself; the loop was cut.");
		return;
	}
	if (r_budget == 0) {
		return;
	}
	auto it = p_file.nodes.find(p_id);
	if (it == p_file.nodes.end()) {
		r_warn.push_back("The scene graph refers to node " + std::to_string(p_id) + ", which is missing.");
		return;
	}
	r_budget--;
	const VoxNode &n = it->second;
	if (n.hidden) {
		return;
	}
	r_path.push_back(p_id);
	if (n.kind == VoxNode::TRANSFORM) {
		Xform local;
		if (!decode_vox_rotation(n.rotation, local.r)) {
			r_warn.push_back("A transform has an unusable rotation; it was left unrotated.");
			local = Xform();
		} else if (n.rotation != 4) {
			r_rotated = true;
		}
		for (int k = 0; k < 3; k++) {
			local.t[k] = n.translation[k];
		}
		walk(p_file, n.child, compose(p_xf, local), r_path, r_budget, r_out, r_warn, r_rotated);
	} else if (n.kind == VoxNode::GROUP) {
		for (int32_t c : n.children) {
			walk(p_file, c, p_xf, r_path, r_budget, r_out, r_warn, r_rotated);
		}
	} else {
		for (int32_t m : n.models) {
			if (m < 0 || (size_t)m >= p_file.models.size()) {
				r_warn.push_back("The scene graph uses model " + std::to_string(m) + ", which does not exist.");
				continue;
			}
			VoxInstance inst;
			inst.model = m;
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 3; j++) {
					inst.rot[i][j] = p_xf.r[i][j];
				}
				inst.trans[i] = p_xf.t[i];
			}
			r_out.push_back(inst);
		}
	}
	r_path.pop_back();
}

} // namespace VoxDetail

// The models placed in the scene: one instance per shape reference. Without a scene graph, only the
// first model is used (older files have no placement information).
inline std::vector<VoxInstance> collect_vox_instances(const VoxFile &p_file, std::vector<std::string> &r_warnings) {
	using namespace VoxDetail;
	std::vector<VoxInstance> out;
	if (p_file.nodes.empty()) {
		VoxInstance inst;
		inst.model = 0;
		out.push_back(inst);
		if (p_file.models.size() > 1) {
			r_warnings.push_back("The file has " + std::to_string(p_file.models.size()) + " models but no scene graph to place them; only the first was imported.");
		}
		return out;
	}
	std::vector<int32_t> roots;
	{
		std::map<int32_t, bool> is_child;
		for (const auto &kv : p_file.nodes) {
			const VoxNode &n = kv.second;
			if (n.kind == VoxNode::TRANSFORM) {
				is_child[n.child] = true;
			}
			for (int32_t c : n.children) {
				is_child[c] = true;
			}
		}
		for (const auto &kv : p_file.nodes) {
			if (!is_child.count(kv.first)) {
				roots.push_back(kv.first);
			}
		}
	}
	bool rotated = false;
	uint32_t budget = 1000000;
	for (int32_t r : roots) {
		std::vector<int32_t> path;
		walk(p_file, r, Xform(), path, budget, out, r_warnings, rotated);
	}
	if (rotated) {
		r_warnings.push_back("Some models are rotated in the scene. The rotation is read from MagicaVoxel's rotation byte and has not been checked against MagicaVoxel itself; if a part looks turned the wrong way, that is the likely cause.");
	}
	return out;
}

inline VoxMeshResult build_vox_mesh(const VoxFile &p_file, const VoxMeshOptions &p_options = VoxMeshOptions()) {
	VoxMeshResult res;
	res.mesh.warnings = p_file.warnings;
	const std::vector<VoxInstance> instances = collect_vox_instances(p_file, res.mesh.warnings);
	if (instances.empty()) {
		res.error = "The scene contains no visible models.";
		return res;
	}

	// World cell -> palette index. Later instances overwrite earlier ones where they overlap.
	const int64_t OFF = (int64_t)1 << 20;
	auto pack = [OFF](int64_t x, int64_t y, int64_t z) -> uint64_t {
		return (uint64_t)(x + OFF) << 42 | (uint64_t)(y + OFF) << 21 | (uint64_t)(z + OFF);
	};
	std::unordered_map<uint64_t, uint8_t> cells;
	uint64_t seen = 0;
	size_t out_of_range = 0;
	for (const VoxInstance &inst : instances) {
		const VoxModel &mdl = p_file.models[(size_t)inst.model];
		seen += mdl.voxels.size();
		if (seen > p_options.max_voxels) {
			res.error = "The scene has more than " + std::to_string(p_options.max_voxels) + " voxels, which is more than can be imported.";
			return res;
		}
		const int32_t cx = mdl.sx / 2, cy = mdl.sy / 2, cz = mdl.sz / 2;
		for (const VoxVoxel &v : mdl.voxels) {
			const int32_t q[3] = { (int32_t)v.x - cx, (int32_t)v.y - cy, (int32_t)v.z - cz };
			int64_t w[3];
			for (int i = 0; i < 3; i++) {
				w[i] = (int64_t)inst.trans[i];
				for (int k = 0; k < 3; k++) {
					w[i] += (int64_t)inst.rot[i][k] * q[k];
				}
			}
			if (w[0] <= -OFF || w[0] >= OFF || w[1] <= -OFF || w[1] >= OFF || w[2] <= -OFF || w[2] >= OFF) {
				out_of_range++;
				continue;
			}
			cells[pack(w[0], w[1], w[2])] = v.i;
		}
	}
	if (out_of_range) {
		res.mesh.warnings.push_back(std::to_string(out_of_range) + " voxel(s) lie too far from the origin and were dropped.");
	}
	if (cells.empty()) {
		res.error = "The scene contains no voxels.";
		return res;
	}
	res.voxel_count = cells.size();

	std::vector<uint64_t> keys;
	keys.reserve(cells.size());
	for (const auto &kv : cells) {
		keys.push_back(kv.first);
	}
	std::sort(keys.begin(), keys.end());

	// Face table: normal, and the two edge directions u, v with u x v = normal.
	static const int N[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	static const int U[6][3] = { { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 1 }, { 1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
	static const int V[6][3] = { { 0, 0, 1 }, { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, { 1, 0, 0 } };
	MeshData &m = res.mesh;
	for (uint64_t key : keys) {
		const int64_t x = (int64_t)((key >> 42) & 0x1FFFFF) - OFF;
		const int64_t y = (int64_t)((key >> 21) & 0x1FFFFF) - OFF;
		const int64_t z = (int64_t)(key & 0x1FFFFF) - OFF;
		const uint32_t rgba = p_file.palette[cells[key]];
		const float color[4] = { (float)(rgba & 0xFF) / 255.0f, (float)((rgba >> 8) & 0xFF) / 255.0f, (float)((rgba >> 16) & 0xFF) / 255.0f, 1.0f };
		for (int f = 0; f < 6; f++) {
			const int64_t nx = x + N[f][0], ny = y + N[f][1], nz = z + N[f][2];
			if (nx > -OFF && nx < OFF && ny > -OFF && ny < OFF && nz > -OFF && nz < OFF && cells.count(pack(nx, ny, nz))) {
				continue;
			}
			int64_t base[3] = { x, y, z };
			for (int k = 0; k < 3; k++) {
				if (N[f][k] > 0) {
					base[k] += 1;
				}
			}
			const uint32_t first = (uint32_t)m.vertex_count();
			for (int c = 0; c < 4; c++) {
				const int a = (c == 1 || c == 2) ? 1 : 0; // step along u
				const int b = (c == 2 || c == 3) ? 1 : 0; // step along v
				for (int k = 0; k < 3; k++) {
					m.positions.push_back((float)(base[k] + a * U[f][k] + b * V[f][k]));
					m.normals.push_back((float)N[f][k]);
				}
				m.colors.insert(m.colors.end(), color, color + 4);
			}
			const uint32_t quad[6] = { 0, 1, 2, 0, 2, 3 };
			for (uint32_t q : quad) {
				m.indices.push_back(first + q);
			}
		}
	}
	res.ok = true;
	return res;
}

} // namespace ExtraFormats
