/**************************************************************************/
/*  editable_mesh.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "editable_mesh.h"

#include "core/math/transform_3d.h"

static const int MAX_RESULT_FACES = 4000000;

PackedInt32Array EditableMesh::_to_ints(const std::vector<int> &p_in) const {
	PackedInt32Array out;
	out.resize((int)p_in.size());
	for (size_t i = 0; i < p_in.size(); i++) {
		out.write[(int)i] = p_in[i];
	}
	return out;
}

std::vector<int> EditableMesh::_from_ints(const PackedInt32Array &p_in) {
	std::vector<int> out;
	out.reserve(p_in.size());
	for (int i = 0; i < p_in.size(); i++) {
		out.push_back(p_in[i]);
	}
	return out;
}

void EditableMesh::set_vertices(const PackedVector3Array &p_vertices) {
	mesh.verts.clear();
	for (const Vector3 &v : p_vertices) {
		mesh.verts.push_back(ModelCore::V3(v.x, v.y, v.z));
	}
	emit_changed();
}

PackedVector3Array EditableMesh::get_vertices() const {
	PackedVector3Array out;
	out.resize((int)mesh.verts.size());
	for (size_t i = 0; i < mesh.verts.size(); i++) {
		out.write[(int)i] = Vector3((real_t)mesh.verts[i].x, (real_t)mesh.verts[i].y, (real_t)mesh.verts[i].z);
	}
	return out;
}

// Faces are stored as two flat arrays (sizes + indices) so the resource serializes compactly.
// set_face_sizes() and set_face_indices() are applied together: faces are rebuilt once both agree.
void EditableMesh::set_face_sizes(const PackedInt32Array &p_sizes) {
	mesh.faces.clear();
	for (int s : p_sizes) {
		ERR_CONTINUE(s < 3);
		mesh.faces.push_back(ModelCore::Face(s, -1));
	}
	emit_changed();
}

PackedInt32Array EditableMesh::get_face_sizes() const {
	PackedInt32Array out;
	for (const ModelCore::Face &f : mesh.faces) {
		out.push_back((int)f.size());
	}
	return out;
}

void EditableMesh::set_face_indices(const PackedInt32Array &p_indices) {
	// Fill the placeholder faces created by set_face_sizes() (they are loaded first).
	int cursor = 0;
	const int vcount = (int)mesh.verts.size();
	for (ModelCore::Face &f : mesh.faces) {
		for (int &i : f) {
			ERR_FAIL_COND_MSG(cursor >= p_indices.size(), "EditableMesh: face_indices is shorter than face_sizes require.");
			const int v = p_indices[cursor++];
			ERR_FAIL_COND_MSG(v < 0 || v >= vcount, "EditableMesh: face index out of range.");
			i = v;
		}
	}
	emit_changed();
}

PackedInt32Array EditableMesh::get_face_indices() const {
	PackedInt32Array out;
	for (const ModelCore::Face &f : mesh.faces) {
		for (int i : f) {
			out.push_back(i);
		}
	}
	return out;
}

Ref<EditableMesh> EditableMesh::create_cube(const Vector3 &p_size) {
	Ref<EditableMesh> m;
	m.instantiate();
	m->mesh = ModelCore::make_cube(ModelCore::V3(p_size.x, p_size.y, p_size.z));
	return m;
}

Ref<EditableMesh> EditableMesh::create_plane(const Vector2 &p_size, const Vector2i &p_cells) {
	Ref<EditableMesh> m;
	m.instantiate();
	m->mesh = ModelCore::make_plane(p_size.x, p_size.y, CLAMP(p_cells.x, 1, 512), CLAMP(p_cells.y, 1, 512));
	return m;
}

Ref<EditableMesh> EditableMesh::create_cylinder(float p_radius, float p_height, int p_segments, bool p_caps) {
	Ref<EditableMesh> m;
	m.instantiate();
	m->mesh = ModelCore::make_cylinder(p_radius, p_height, CLAMP(p_segments, 3, 512), p_caps);
	return m;
}

Ref<EditableMesh> EditableMesh::create_sphere(float p_radius, int p_rings, int p_segments) {
	Ref<EditableMesh> m;
	m.instantiate();
	m->mesh = ModelCore::make_sphere(p_radius, CLAMP(p_rings, 2, 256), CLAMP(p_segments, 3, 512));
	return m;
}

Vector3 EditableMesh::get_face_center(int p_face) const {
	ERR_FAIL_INDEX_V(p_face, (int)mesh.faces.size(), Vector3());
	const ModelCore::V3 c = ModelCore::face_center(mesh, mesh.faces[p_face]);
	return Vector3((real_t)c.x, (real_t)c.y, (real_t)c.z);
}

Vector3 EditableMesh::get_face_normal(int p_face) const {
	ERR_FAIL_INDEX_V(p_face, (int)mesh.faces.size(), Vector3());
	const ModelCore::V3 n = ModelCore::face_normal(mesh, mesh.faces[p_face]);
	return Vector3((real_t)n.x, (real_t)n.y, (real_t)n.z);
}

PackedInt32Array EditableMesh::select_faces_by_normal(const Vector3 &p_direction, float p_tolerance_degrees) const {
	return _to_ints(ModelCore::select_faces_by_normal(mesh, ModelCore::V3(p_direction.x, p_direction.y, p_direction.z), p_tolerance_degrees));
}

PackedInt32Array EditableMesh::select_all_faces() const {
	PackedInt32Array out;
	for (int i = 0; i < (int)mesh.faces.size(); i++) {
		out.push_back(i);
	}
	return out;
}

void EditableMesh::subdivide(int p_levels) {
	ERR_FAIL_COND_MSG(p_levels < 0 || p_levels > 6, "EditableMesh: subdivision levels must be between 0 and 6.");
	for (int i = 0; i < p_levels; i++) {
		size_t quads = 0;
		for (const ModelCore::Face &f : mesh.faces) {
			quads += f.size();
		}
		ERR_FAIL_COND_MSG(quads > (size_t)MAX_RESULT_FACES, "EditableMesh: subdividing further would exceed the face limit.");
		mesh = ModelCore::subdivide_catmull_clark(mesh);
	}
	emit_changed();
}

void EditableMesh::extrude_faces(const PackedInt32Array &p_faces, float p_distance) {
	ModelCore::extrude_faces(mesh, _from_ints(p_faces), p_distance);
	emit_changed();
}

void EditableMesh::inset_faces(const PackedInt32Array &p_faces, float p_amount) {
	ModelCore::inset_faces(mesh, _from_ints(p_faces), p_amount);
	emit_changed();
}

void EditableMesh::delete_faces(const PackedInt32Array &p_faces) {
	ModelCore::delete_faces(mesh, _from_ints(p_faces));
	emit_changed();
}

void EditableMesh::flip_normals() {
	ModelCore::flip_normals(mesh);
	emit_changed();
}

int EditableMesh::merge_by_distance(float p_distance) {
	const int removed = ModelCore::merge_by_distance(mesh, MAX(p_distance, 0.0f));
	emit_changed();
	return removed;
}

void EditableMesh::mirror(int p_axis, float p_weld_distance) {
	ERR_FAIL_INDEX_MSG(p_axis, 3, "EditableMesh: axis must be 0 (X), 1 (Y) or 2 (Z).");
	ModelCore::mirror(mesh, p_axis, MAX(p_weld_distance, 0.0f));
	emit_changed();
}

void EditableMesh::bend(int p_axis, int p_bend_axis, float p_angle_degrees) {
	ERR_FAIL_INDEX_MSG(p_axis, 3, "EditableMesh: axis must be 0 (X), 1 (Y) or 2 (Z).");
	ERR_FAIL_INDEX_MSG(p_bend_axis, 3, "EditableMesh: bend axis must be 0 (X), 1 (Y) or 2 (Z).");
	ModelCore::bend(mesh, p_axis, p_bend_axis, Math::deg_to_rad((double)p_angle_degrees));
	emit_changed();
}

void EditableMesh::twist(int p_axis, float p_angle_degrees) {
	ERR_FAIL_INDEX_MSG(p_axis, 3, "EditableMesh: axis must be 0 (X), 1 (Y) or 2 (Z).");
	ModelCore::twist(mesh, p_axis, Math::deg_to_rad((double)p_angle_degrees));
	emit_changed();
}

void EditableMesh::taper(int p_axis, float p_scale_min, float p_scale_max) {
	ERR_FAIL_INDEX_MSG(p_axis, 3, "EditableMesh: axis must be 0 (X), 1 (Y) or 2 (Z).");
	ModelCore::taper(mesh, p_axis, p_scale_min, p_scale_max);
	emit_changed();
}

void EditableMesh::inflate(float p_amount) {
	ModelCore::inflate(mesh, p_amount);
	emit_changed();
}

void EditableMesh::smooth(int p_iterations, float p_factor) {
	ModelCore::smooth(mesh, CLAMP(p_iterations, 0, 100), CLAMP(p_factor, 0.0f, 1.0f));
	emit_changed();
}

void EditableMesh::transform(const Transform3D &p_transform) {
	for (ModelCore::V3 &v : mesh.verts) {
		const Vector3 t = p_transform.xform(Vector3((real_t)v.x, (real_t)v.y, (real_t)v.z));
		v = ModelCore::V3(t.x, t.y, t.z);
	}
	if (p_transform.basis.determinant() < 0) {
		ModelCore::flip_normals(mesh); // A mirroring transform inverts the winding.
	}
	emit_changed();
}

Ref<ArrayMesh> EditableMesh::to_array_mesh(float p_smooth_angle_degrees) const {
	Ref<ArrayMesh> out;
	out.instantiate();
	const ModelCore::Buffers b = ModelCore::to_buffers(mesh, p_smooth_angle_degrees);
	if (b.indices.empty()) {
		return out;
	}
	const int n = (int)(b.positions.size() / 3);
	PackedVector3Array pos, nrm;
	PackedVector2Array uv;
	PackedInt32Array idx;
	pos.resize(n);
	nrm.resize(n);
	uv.resize(n);
	idx.resize((int)b.indices.size());
	for (int i = 0; i < n; i++) {
		pos.write[i] = Vector3(b.positions[i * 3], b.positions[i * 3 + 1], b.positions[i * 3 + 2]);
		nrm.write[i] = Vector3(b.normals[i * 3], b.normals[i * 3 + 1], b.normals[i * 3 + 2]);
		uv.write[i] = Vector2(b.uvs[i * 2], b.uvs[i * 2 + 1]);
	}
	for (int i = 0; i < (int)b.indices.size(); i++) {
		idx.write[i] = (int)b.indices[i];
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = pos;
	arrays[Mesh::ARRAY_NORMAL] = nrm;
	arrays[Mesh::ARRAY_TEX_UV] = uv;
	arrays[Mesh::ARRAY_INDEX] = idx;
	out->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return out;
}

void EditableMesh::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_vertices", "vertices"), &EditableMesh::set_vertices);
	ClassDB::bind_method(D_METHOD("get_vertices"), &EditableMesh::get_vertices);
	ClassDB::bind_method(D_METHOD("set_face_sizes", "sizes"), &EditableMesh::set_face_sizes);
	ClassDB::bind_method(D_METHOD("get_face_sizes"), &EditableMesh::get_face_sizes);
	ClassDB::bind_method(D_METHOD("set_face_indices", "indices"), &EditableMesh::set_face_indices);
	ClassDB::bind_method(D_METHOD("get_face_indices"), &EditableMesh::get_face_indices);

	ClassDB::bind_static_method("EditableMesh", D_METHOD("create_cube", "size"), &EditableMesh::create_cube, DEFVAL(Vector3(1, 1, 1)));
	ClassDB::bind_static_method("EditableMesh", D_METHOD("create_plane", "size", "cells"), &EditableMesh::create_plane, DEFVAL(Vector2(1, 1)), DEFVAL(Vector2i(1, 1)));
	ClassDB::bind_static_method("EditableMesh", D_METHOD("create_cylinder", "radius", "height", "segments", "caps"), &EditableMesh::create_cylinder, DEFVAL(0.5f), DEFVAL(1.0f), DEFVAL(16), DEFVAL(true));
	ClassDB::bind_static_method("EditableMesh", D_METHOD("create_sphere", "radius", "rings", "segments"), &EditableMesh::create_sphere, DEFVAL(0.5f), DEFVAL(8), DEFVAL(16));

	ClassDB::bind_method(D_METHOD("get_vertex_count"), &EditableMesh::get_vertex_count);
	ClassDB::bind_method(D_METHOD("get_face_count"), &EditableMesh::get_face_count);
	ClassDB::bind_method(D_METHOD("get_face_center", "face"), &EditableMesh::get_face_center);
	ClassDB::bind_method(D_METHOD("get_face_normal", "face"), &EditableMesh::get_face_normal);
	ClassDB::bind_method(D_METHOD("select_faces_by_normal", "direction", "tolerance_degrees"), &EditableMesh::select_faces_by_normal, DEFVAL(10.0f));
	ClassDB::bind_method(D_METHOD("select_all_faces"), &EditableMesh::select_all_faces);

	ClassDB::bind_method(D_METHOD("subdivide", "levels"), &EditableMesh::subdivide, DEFVAL(1));
	ClassDB::bind_method(D_METHOD("extrude_faces", "faces", "distance"), &EditableMesh::extrude_faces);
	ClassDB::bind_method(D_METHOD("inset_faces", "faces", "amount"), &EditableMesh::inset_faces);
	ClassDB::bind_method(D_METHOD("delete_faces", "faces"), &EditableMesh::delete_faces);
	ClassDB::bind_method(D_METHOD("flip_normals"), &EditableMesh::flip_normals);
	ClassDB::bind_method(D_METHOD("merge_by_distance", "distance"), &EditableMesh::merge_by_distance, DEFVAL(0.0001f));
	ClassDB::bind_method(D_METHOD("mirror", "axis", "weld_distance"), &EditableMesh::mirror, DEFVAL(0.0001f));
	ClassDB::bind_method(D_METHOD("bend", "axis", "bend_axis", "angle_degrees"), &EditableMesh::bend);
	ClassDB::bind_method(D_METHOD("twist", "axis", "angle_degrees"), &EditableMesh::twist);
	ClassDB::bind_method(D_METHOD("taper", "axis", "scale_min", "scale_max"), &EditableMesh::taper);
	ClassDB::bind_method(D_METHOD("inflate", "amount"), &EditableMesh::inflate);
	ClassDB::bind_method(D_METHOD("smooth", "iterations", "factor"), &EditableMesh::smooth, DEFVAL(1), DEFVAL(0.5f));
	ClassDB::bind_method(D_METHOD("transform", "transform"), &EditableMesh::transform);
	ClassDB::bind_method(D_METHOD("to_array_mesh", "smooth_angle_degrees"), &EditableMesh::to_array_mesh, DEFVAL(40.0f));

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "vertices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_vertices", "get_vertices");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "face_sizes", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_face_sizes", "get_face_sizes");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "face_indices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_face_indices", "get_face_indices");
}
