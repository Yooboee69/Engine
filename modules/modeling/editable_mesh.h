/**************************************************************************/
/*  editable_mesh.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "mesh_core.h"

#include "core/io/resource.h"
#include "core/object/class_db.h"
#include "scene/resources/mesh.h"

class EditableMesh : public Resource {
	GDCLASS(EditableMesh, Resource);

	ModelCore::Mesh mesh;

	PackedInt32Array _to_ints(const std::vector<int> &p_in) const;
	static std::vector<int> _from_ints(const PackedInt32Array &p_in);

protected:
	static void _bind_methods();

public:
	// Storage (used by the resource system; also handy for scripts).
	void set_vertices(const PackedVector3Array &p_vertices);
	PackedVector3Array get_vertices() const;
	void set_face_sizes(const PackedInt32Array &p_sizes);
	PackedInt32Array get_face_sizes() const;
	void set_face_indices(const PackedInt32Array &p_indices);
	PackedInt32Array get_face_indices() const;

	// Primitives.
	static Ref<EditableMesh> create_cube(const Vector3 &p_size = Vector3(1, 1, 1));
	static Ref<EditableMesh> create_plane(const Vector2 &p_size = Vector2(1, 1), const Vector2i &p_cells = Vector2i(1, 1));
	static Ref<EditableMesh> create_cylinder(float p_radius = 0.5f, float p_height = 1.0f, int p_segments = 16, bool p_caps = true);
	static Ref<EditableMesh> create_sphere(float p_radius = 0.5f, int p_rings = 8, int p_segments = 16);

	// Queries.
	int get_vertex_count() const { return (int)mesh.verts.size(); }
	int get_face_count() const { return (int)mesh.faces.size(); }
	Vector3 get_face_center(int p_face) const;
	Vector3 get_face_normal(int p_face) const;
	PackedInt32Array select_faces_by_normal(const Vector3 &p_direction, float p_tolerance_degrees = 10.0f) const;
	PackedInt32Array select_all_faces() const;

	// Modeling operations.
	void subdivide(int p_levels = 1);
	void extrude_faces(const PackedInt32Array &p_faces, float p_distance);
	void inset_faces(const PackedInt32Array &p_faces, float p_amount);
	void delete_faces(const PackedInt32Array &p_faces);
	void flip_normals();
	int merge_by_distance(float p_distance = 0.0001f);
	void mirror(int p_axis, float p_weld_distance = 0.0001f);
	void bend(int p_axis, int p_bend_axis, float p_angle_degrees);
	void twist(int p_axis, float p_angle_degrees);
	void taper(int p_axis, float p_scale_min, float p_scale_max);
	void inflate(float p_amount);
	void smooth(int p_iterations = 1, float p_factor = 0.5f);
	void transform(const Transform3D &p_transform);

	// Output.
	Ref<ArrayMesh> to_array_mesh(float p_smooth_angle_degrees = 40.0f) const;
};
