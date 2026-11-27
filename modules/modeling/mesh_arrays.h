/**************************************************************************/
/*  mesh_arrays.h                                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "paint_core.h"

#include "core/variant/typed_array.h"
#include "scene/resources/mesh.h"

#include <vector>

// Flattens every triangle surface of a Mesh into plain arrays for the engine-independent cores.
struct FlatMesh {
	std::vector<float> positions;
	std::vector<float> normals; // empty if the mesh has none
	std::vector<float> uvs; // empty if the mesh has none
	std::vector<uint32_t> indices;
};

static inline bool flatten_mesh(const Ref<Mesh> &p_mesh, FlatMesh &r_out, bool p_need_uvs) {
	if (p_mesh.is_null()) {
		return false;
	}
	bool all_normals = true, all_uvs = true;
	for (int s = 0; s < p_mesh->get_surface_count(); s++) {
		if (p_mesh->surface_get_primitive_type(s) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const Array arrays = p_mesh->surface_get_arrays(s);
		const PackedVector3Array verts = arrays[Mesh::ARRAY_VERTEX];
		const PackedVector3Array norms = arrays[Mesh::ARRAY_NORMAL];
		const PackedVector2Array uvs = arrays[Mesh::ARRAY_TEX_UV];
		const PackedInt32Array idx = arrays[Mesh::ARRAY_INDEX];
		const uint32_t base = (uint32_t)(r_out.positions.size() / 3);
		for (int i = 0; i < verts.size(); i++) {
			r_out.positions.push_back(verts[i].x);
			r_out.positions.push_back(verts[i].y);
			r_out.positions.push_back(verts[i].z);
		}
		if (norms.size() == verts.size()) {
			for (int i = 0; i < norms.size(); i++) {
				r_out.normals.push_back(norms[i].x);
				r_out.normals.push_back(norms[i].y);
				r_out.normals.push_back(norms[i].z);
			}
		} else {
			all_normals = false;
		}
		if (uvs.size() == verts.size()) {
			for (int i = 0; i < uvs.size(); i++) {
				r_out.uvs.push_back(uvs[i].x);
				r_out.uvs.push_back(uvs[i].y);
			}
		} else {
			all_uvs = false;
		}
		if (idx.is_empty()) {
			for (int i = 0; i + 2 < verts.size(); i += 3) {
				r_out.indices.push_back(base + i);
				r_out.indices.push_back(base + i + 1);
				r_out.indices.push_back(base + i + 2);
			}
		} else {
			for (int i = 0; i + 2 < idx.size(); i += 3) {
				if (idx[i] >= 0 && idx[i] < verts.size() && idx[i + 1] >= 0 && idx[i + 1] < verts.size() && idx[i + 2] >= 0 && idx[i + 2] < verts.size()) {
					r_out.indices.push_back(base + idx[i]);
					r_out.indices.push_back(base + idx[i + 1]);
					r_out.indices.push_back(base + idx[i + 2]);
				}
			}
		}
	}
	if (!all_normals) {
		r_out.normals.clear();
	}
	if (!all_uvs) {
		r_out.uvs.clear();
	}
	if (r_out.positions.empty() || r_out.indices.empty()) {
		return false;
	}
	return !p_need_uvs || !r_out.uvs.empty();
}
