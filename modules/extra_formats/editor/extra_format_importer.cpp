/**************************************************************************/
/*  extra_format_importer.cpp                                             */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "extra_format_importer.h"

#include "../extra_import.h"

#include "core/io/file_access.h"
#include "scene/3d/importer_mesh_instance_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/3d/importer_mesh.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"

// Files larger than this are refused instead of being read into memory.
static const uint64_t MAX_FILE_BYTES = 512ULL * 1024 * 1024;

void EditorSceneFormatImporterExtraMesh::get_extensions(List<String> *r_extensions) const {
	r_extensions->push_back("stl");
	r_extensions->push_back("ply");
	r_extensions->push_back("vox");
}

void EditorSceneFormatImporterExtraMesh::get_import_options(const String &p_path, List<ResourceImporter::ImportOption> *r_options) {
	const String ext = p_path.get_extension().to_lower();
	// An empty path means "all options" (Project Settings).
	const bool any = p_path.is_empty();
	if (any || ext == "stl" || ext == "ply" || ext == "vox") {
		const bool voxel = ext == "vox";
		r_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::FLOAT, "extra_formats/scale", PROPERTY_HINT_RANGE, "0.0001,1000,0.0001,or_greater"), voxel ? 0.1 : 1.0));
	}
	if (any || ext == "stl" || ext == "ply") {
		r_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::BOOL, "extra_formats/z_up"), ext != "ply"));
		r_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::BOOL, "extra_formats/smooth_shading"), false));
	}
	if (any || ext == "vox") {
		r_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::BOOL, "extra_formats/ground_origin"), true));
	}
}

Node *EditorSceneFormatImporterExtraMesh::import_scene(const String &p_path, uint32_t p_flags, const HashMap<StringName, Variant> &p_options, List<String> *r_missing_deps, Error *r_err) {
	using namespace ExtraFormats;
	auto fail = [&](Error p_error, const String &p_message) -> Node * {
		ERR_PRINT(vformat("Could not import \"%s\": %s", p_path, p_message));
		if (r_err) {
			*r_err = p_error;
		}
		return nullptr;
	};

	const FileKind kind = kind_from_extension(p_path.get_extension().utf8().get_data());
	if (kind == FileKind::UNKNOWN) {
		return fail(ERR_FILE_UNRECOGNIZED, "unknown file type.");
	}
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null()) {
		return fail(ERR_FILE_CANT_OPEN, "the file cannot be opened.");
	}
	const uint64_t size = f->get_length();
	if (size > MAX_FILE_BYTES) {
		return fail(ERR_FILE_CORRUPT, "the file is larger than 512 MB.");
	}
	Vector<uint8_t> data;
	data.resize((int64_t)size);
	if (size > 0 && f->get_buffer(data.ptrw(), size) != size) {
		return fail(ERR_FILE_CANT_READ, "the file could not be read completely.");
	}

	ImportSettings settings;
	if (p_options.has("extra_formats/scale")) {
		settings.scale = (float)(double)p_options["extra_formats/scale"];
	} else if (kind == FileKind::VOX) {
		settings.scale = 0.1f;
	}
	if (p_options.has("extra_formats/z_up")) {
		settings.z_up = p_options["extra_formats/z_up"];
	} else {
		settings.z_up = kind == FileKind::STL;
	}
	if (p_options.has("extra_formats/smooth_shading")) {
		settings.smooth_shading = p_options["extra_formats/smooth_shading"];
	}
	if (p_options.has("extra_formats/ground_origin")) {
		settings.ground_origin = p_options["extra_formats/ground_origin"];
	}

	const ImportedMesh imported = load_mesh(kind, data.ptr(), (size_t)data.size(), settings);
	if (!imported.ok) {
		return fail(ERR_FILE_CORRUPT, String::utf8(imported.error.c_str(), (int)imported.error.size()));
	}
	for (const std::string &w : imported.mesh.warnings) {
		WARN_PRINT(vformat("%s: %s", p_path.get_file(), String::utf8(w.c_str(), (int)w.size())));
	}

	const MeshData &m = imported.mesh;
	const int vc = (int)m.vertex_count();
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedColorArray colors;
	PackedInt32Array indices;
	vertices.resize(vc);
	for (int i = 0; i < vc; i++) {
		vertices.write[i] = Vector3(m.positions[i * 3], m.positions[i * 3 + 1], m.positions[i * 3 + 2]);
	}
	if (!m.normals.empty()) {
		normals.resize(vc);
		for (int i = 0; i < vc; i++) {
			normals.write[i] = Vector3(m.normals[i * 3], m.normals[i * 3 + 1], m.normals[i * 3 + 2]);
		}
	}
	if (!m.colors.empty()) {
		colors.resize(vc);
		for (int i = 0; i < vc; i++) {
			colors.write[i] = Color(m.colors[i * 4], m.colors[i * 4 + 1], m.colors[i * 4 + 2], m.colors[i * 4 + 3]);
		}
	}
	indices.resize((int)m.indices.size());
	for (int i = 0; i < (int)m.indices.size(); i++) {
		indices.write[i] = (int32_t)m.indices[i];
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	if (!normals.is_empty()) {
		arrays[Mesh::ARRAY_NORMAL] = normals;
	}
	if (!colors.is_empty()) {
		arrays[Mesh::ARRAY_COLOR] = colors;
	}
	arrays[Mesh::ARRAY_INDEX] = indices;

	Ref<StandardMaterial3D> material;
	if (!colors.is_empty()) {
		// Colors in these files are sRGB values; the material converts them.
		material.instantiate();
		material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		material->set_flag(BaseMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
	}

	Ref<ImporterMesh> mesh;
	mesh.instantiate();
	const String name = p_path.get_file().get_basename();
	mesh->set_name(name);
	mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, arrays, TypedArray<Array>(), Dictionary(), material, name);

	Node3D *root = memnew(Node3D);
	ImporterMeshInstance3D *instance = memnew(ImporterMeshInstance3D);
	instance->set_mesh(mesh);
	instance->set_name(name);
	root->add_child(instance, true);
	instance->set_owner(root);

	if (r_err) {
		*r_err = OK;
	}
	return root;
}
