/**************************************************************************/
/*  extra_import.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// The whole file -> engine-ready mesh pipeline, engine-free: pick the reader by file extension,
// make the normals, rotate Z-up data to Y-up, scale, and flip the winding to the engine's
// clockwise-outside convention. The editor importer only turns the result into engine resources.

#include "mesh_data.h"
#include "ply_parser.h"
#include "stl_parser.h"
#include "vox_mesher.h"
#include "vox_parser.h"

namespace ExtraFormats {

enum class FileKind {
	UNKNOWN,
	STL,
	PLY,
	VOX,
};

struct ImportSettings {
	float scale = 1.0f; // multiplies every coordinate (voxel files: size of one voxel)
	bool z_up = false; // STL / PLY: the file's Z axis is "up" (voxel files are always Z-up)
	bool smooth_shading = false; // STL / PLY without normals: average normals across shared vertices
	bool ground_origin = true; // voxel files: stand the model on y = 0, centred in x and z
};

struct ImportedMesh {
	bool ok = false;
	std::string error;
	FileKind kind = FileKind::UNKNOWN;
	MeshData mesh;
};

inline FileKind kind_from_extension(const std::string &p_extension) {
	std::string e = p_extension;
	for (char &c : e) {
		if (c >= 'A' && c <= 'Z') {
			c = (char)(c - 'A' + 'a');
		}
	}
	if (e == "stl") {
		return FileKind::STL;
	}
	if (e == "ply") {
		return FileKind::PLY;
	}
	if (e == "vox") {
		return FileKind::VOX;
	}
	return FileKind::UNKNOWN;
}

inline ImportedMesh load_mesh(FileKind p_kind, const uint8_t *p_data, size_t p_size, const ImportSettings &p_settings) {
	ImportedMesh out;
	out.kind = p_kind;
	if (!(p_settings.scale > 0.0f) || !std::isfinite(p_settings.scale)) {
		out.error = "The scale must be a positive number.";
		return out;
	}
	MeshData mesh;
	UpAxis up = p_settings.z_up ? UpAxis::Z : UpAxis::Y;
	switch (p_kind) {
		case FileKind::STL: {
			StlResult r = parse_stl(p_data, p_size);
			if (!r.ok) {
				out.error = r.error;
				return out;
			}
			mesh = std::move(r.mesh);
			if (p_settings.smooth_shading) {
				mesh = weld_vertices(mesh);
				compute_smooth_normals(mesh);
			} else {
				mesh = make_flat_shaded(mesh);
			}
		} break;
		case FileKind::PLY: {
			PlyResult r = parse_ply(p_data, p_size);
			if (!r.ok) {
				out.error = r.error;
				return out;
			}
			mesh = std::move(r.mesh);
			if (mesh.normals.empty()) {
				if (p_settings.smooth_shading) {
					compute_smooth_normals(mesh);
				} else {
					mesh = make_flat_shaded(mesh);
				}
			}
		} break;
		case FileKind::VOX: {
			VoxResult r = parse_vox(p_data, p_size);
			if (!r.ok) {
				out.error = r.error;
				return out;
			}
			VoxMeshResult vm = build_vox_mesh(r.file);
			if (!vm.ok) {
				out.error = vm.error;
				return out;
			}
			mesh = std::move(vm.mesh);
			up = UpAxis::Z;
		} break;
		case FileKind::UNKNOWN:
			out.error = "This file type is not handled by the extra formats importer.";
			return out;
	}
	apply_transform(mesh, p_settings.scale, up);
	flip_winding(mesh);
	if (p_kind == FileKind::VOX && p_settings.ground_origin) {
		recenter_on_ground(mesh);
	}
	std::string verr;
	if (!validate_mesh(mesh, verr)) {
		out.error = verr;
		return out;
	}
	out.mesh = std::move(mesh);
	out.ok = true;
	return out;
}

} // namespace ExtraFormats
