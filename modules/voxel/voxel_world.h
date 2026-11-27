/**************************************************************************/
/*  voxel_world.h                                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "voxel_core.h"
#include "voxel_library.h"

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/list.h"
#include "core/templates/local_vector.h"
#include "modules/noise/fastnoise_lite.h"
#include "modules/noise/noise.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/material.h"

class VoxelWorld : public Node3D {
	GDCLASS(VoxelWorld, Node3D);

public:
	static constexpr int CHUNK_SIZE = VoxelCore::CHUNK_SIZE;

private:
	struct Chunk {
		Vector3i pos;
		uint8_t voxels[VoxelCore::CHUNK_VOLUME];
		bool modified = false;
		ObjectID mesh_id;
		ObjectID body_id;

		Chunk() { memset(voxels, 0, sizeof(voxels)); }
	};

	struct ChunkEntry {
		int dist = 0;
		Vector3i pos;
	};
	struct ChunkEntryFarthestFirst {
		bool operator()(const ChunkEntry &p_a, const ChunkEntry &p_b) const { return p_a.dist > p_b.dist; }
	};

	// Properties.
	Ref<VoxelLibrary> library;
	Ref<Noise> noise;
	Ref<Material> material;
	Ref<Material> transparent_material;
	int seed = 0;
	int view_distance = 6;
	int vertical_chunks = 4;
	NodePath target_path;
	bool generate_on_ready = true;
	bool generate_collision = true;
	bool generate_caves = true;
	int sea_level = 24;
	int terrain_height = 20;
	real_t terrain_scale = 1.0;
	int build_budget_msec = 5;

	// Runtime state.
	HashMap<Vector3i, Chunk *> chunks;
	HashMap<Vector3i, Vector<uint8_t>> saved_chunks; // RLE data of edited chunks that are not loaded.
	LocalVector<Vector3i> gen_queue; // Farthest first: pop_back() yields the nearest chunk.
	LocalVector<Vector3i> dirty_list;
	HashSet<Vector3i> dirty_set;
	Vector3i stream_center = Vector3i(INT32_MAX, 0, INT32_MAX);
	bool streaming = false;
	bool force_requeue = true;

	Ref<VoxelLibrary> default_library;
	Ref<FastNoiseLite> default_noise;
	Ref<FastNoiseLite> cave_noise;
	Ref<Material> default_material;
	Ref<Material> default_transparent_material;
	VoxelCore::BlockTable table;
	bool table_dirty = true;
	VoxelCore::GenIds gen_ids;

	void _library_changed();
	Ref<VoxelLibrary> _get_library();
	void _ensure_table();
	Ref<Noise> _get_noise();
	Ref<Material> _get_material(bool p_transparent);

	int _column_height(int p_wx, int p_wz);
	uint8_t _voxel_from_height(int p_wx, int p_wy, int p_wz, int p_height);
	uint8_t _generate_voxel(int p_wx, int p_wy, int p_wz);
	void _generate_chunk_data(Chunk *p_chunk);

	Chunk *_get_chunk(const Vector3i &p_pos) const;
	Chunk *_load_chunk(const Vector3i &p_pos);
	void _unload_chunk(const Vector3i &p_pos);
	void _free_chunk_nodes(Chunk *p_chunk);
	void _free_all_chunks(bool p_keep_modified);

	void _mark_dirty(const Vector3i &p_pos, bool p_priority);
	void _mark_all_dirty();
	bool _can_mesh(const Vector3i &p_pos) const;
	void _mesh_chunk(Chunk *p_chunk);

	void _update_streaming();
	void _process_queues();
	Vector3i _get_stream_center() const;

	int _set_voxel_internal(const Vector3i &p_pos, int p_id, bool p_emit);

	void _clear_noise_cache();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_library(const Ref<VoxelLibrary> &p_library);
	Ref<VoxelLibrary> get_library() const { return library; }
	void set_noise(const Ref<Noise> &p_noise);
	Ref<Noise> get_noise() const { return noise; }
	void set_material(const Ref<Material> &p_material);
	Ref<Material> get_material() const { return material; }
	void set_transparent_material(const Ref<Material> &p_material);
	Ref<Material> get_transparent_material() const { return transparent_material; }
	void set_seed(int p_seed);
	int get_seed() const { return seed; }
	void set_view_distance(int p_distance);
	int get_view_distance() const { return view_distance; }
	void set_vertical_chunks(int p_count);
	int get_vertical_chunks() const { return vertical_chunks; }
	void set_target_path(const NodePath &p_path);
	NodePath get_target_path() const { return target_path; }
	void set_generate_on_ready(bool p_enabled) { generate_on_ready = p_enabled; }
	bool get_generate_on_ready() const { return generate_on_ready; }
	void set_generate_collision(bool p_enabled);
	bool get_generate_collision() const { return generate_collision; }
	void set_generate_caves(bool p_enabled);
	bool get_generate_caves() const { return generate_caves; }
	void set_sea_level(int p_level);
	int get_sea_level() const { return sea_level; }
	void set_terrain_height(int p_height);
	int get_terrain_height() const { return terrain_height; }
	void set_terrain_scale(real_t p_scale);
	real_t get_terrain_scale() const { return terrain_scale; }
	void set_build_budget_msec(int p_msec) { build_budget_msec = CLAMP(p_msec, 1, 100); }
	int get_build_budget_msec() const { return build_budget_msec; }

	void start_generation();
	void stop_generation();
	bool is_generating() const { return streaming; }

	void set_voxel(const Vector3i &p_pos, int p_id);
	int get_voxel(const Vector3i &p_pos);
	void fill_box(const Vector3i &p_from, const Vector3i &p_to, int p_id);
	void fill_sphere(const Vector3 &p_center, real_t p_radius, int p_id);
	Vector3i world_to_voxel(const Vector3 &p_world_position) const;
	Vector3 voxel_to_world(const Vector3i &p_voxel) const;
	Dictionary raycast(const Vector3 &p_origin, const Vector3 &p_direction, real_t p_max_distance = 10.0);

	void clear();
	void regenerate();
	int get_loaded_chunk_count() const { return chunks.size(); }
	int get_pending_chunk_count() const { return gen_queue.size() + dirty_list.size(); }

	Error save_to_file(const String &p_path);
	Error load_from_file(const String &p_path);

	~VoxelWorld();
};
