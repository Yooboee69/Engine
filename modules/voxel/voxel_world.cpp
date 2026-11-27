/**************************************************************************/
/*  voxel_world.cpp                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "voxel_world.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/resources/3d/concave_polygon_shape_3d.h"
#include "scene/resources/mesh.h"

#include <vector>

namespace {

const char WORLD_MAGIC[4] = { 'V', 'X', 'W', 'D' };
const uint8_t WORLD_FILE_VERSION = 1;

_FORCE_INLINE_ Vector3i chunk_of(const Vector3i &p_voxel, Vector3i &r_local) {
	const int cs = VoxelCore::CHUNK_SIZE;
	r_local = Vector3i(VoxelCore::floor_mod(p_voxel.x, cs), VoxelCore::floor_mod(p_voxel.y, cs), VoxelCore::floor_mod(p_voxel.z, cs));
	return Vector3i(VoxelCore::floor_div(p_voxel.x, cs), VoxelCore::floor_div(p_voxel.y, cs), VoxelCore::floor_div(p_voxel.z, cs));
}

void fill_arrays(const VoxelCore::MeshBuffers &p_mb, Array &r_arrays) {
	const int vcount = (int)(p_mb.vertices.size() / 3);
	PackedVector3Array verts;
	PackedVector3Array norms;
	PackedColorArray cols;
	PackedVector2Array uvs;
	PackedInt32Array idx;
	verts.resize(vcount);
	norms.resize(vcount);
	cols.resize(vcount);
	uvs.resize(vcount);
	idx.resize((int)p_mb.indices.size());
	Vector3 *vw = verts.ptrw();
	Vector3 *nw = norms.ptrw();
	Color *cw = cols.ptrw();
	Vector2 *uw = uvs.ptrw();
	for (int i = 0; i < vcount; i++) {
		vw[i] = Vector3(p_mb.vertices[i * 3], p_mb.vertices[i * 3 + 1], p_mb.vertices[i * 3 + 2]);
		nw[i] = Vector3(p_mb.normals[i * 3], p_mb.normals[i * 3 + 1], p_mb.normals[i * 3 + 2]);
		cw[i] = Color(p_mb.colors[i * 4], p_mb.colors[i * 4 + 1], p_mb.colors[i * 4 + 2], p_mb.colors[i * 4 + 3]);
		uw[i] = Vector2(p_mb.uvs[i * 2], p_mb.uvs[i * 2 + 1]);
	}
	int32_t *iw = idx.ptrw();
	for (int i = 0; i < (int)p_mb.indices.size(); i++) {
		iw[i] = p_mb.indices[i];
	}
	r_arrays.resize(Mesh::ARRAY_MAX);
	r_arrays[Mesh::ARRAY_VERTEX] = verts;
	r_arrays[Mesh::ARRAY_NORMAL] = norms;
	r_arrays[Mesh::ARRAY_COLOR] = cols;
	r_arrays[Mesh::ARRAY_TEX_UV] = uvs;
	r_arrays[Mesh::ARRAY_INDEX] = idx;
}

Vector<uint8_t> encode_chunk(const uint8_t *p_voxels) {
	std::vector<uint8_t> tmp;
	VoxelCore::rle_encode(p_voxels, tmp);
	Vector<uint8_t> out;
	out.resize((int)tmp.size());
	memcpy(out.ptrw(), tmp.data(), tmp.size());
	return out;
}

} // namespace

// ----------------------------------------------------------------------------- setup helpers
void VoxelWorld::_library_changed() {
	table_dirty = true;
	_mark_all_dirty();
}

Ref<VoxelLibrary> VoxelWorld::_get_library() {
	if (library.is_valid()) {
		return library;
	}
	if (default_library.is_null()) {
		default_library = VoxelLibrary::create_default();
	}
	return default_library;
}

void VoxelWorld::_ensure_table() {
	if (!table_dirty) {
		return;
	}
	table_dirty = false;
	Ref<VoxelLibrary> lib = _get_library();
	lib->fill_table(table);

	// Fallback for libraries that do not define the standard terrain blocks: the first solid block.
	int any_solid = 0;
	for (int i = 1; i < lib->get_block_count(); i++) {
		if (lib->has_block(i) && lib->is_block_solid(i) && !lib->is_block_transparent(i)) {
			any_solid = i;
			break;
		}
	}
	auto resolve = [&](const char *p_name, int p_default, bool p_optional) -> uint8_t {
		const int found = lib->find_block(p_name);
		if (found > 0) {
			return (uint8_t)found;
		}
		if (!p_optional && lib->has_block(p_default)) {
			return (uint8_t)p_default; // Keep the default numbering (1 grass, 2 dirt, 3 stone, ...).
		}
		return p_optional ? 0 : (uint8_t)any_solid;
	};
	gen_ids.stone = resolve("stone", 3, false);
	gen_ids.dirt = resolve("dirt", 2, false);
	gen_ids.grass = resolve("grass", 1, false);
	gen_ids.sand = resolve("sand", 4, false);
	gen_ids.snow = resolve("snow", 8, false);
	gen_ids.bedrock = resolve("bedrock", 9, false);
	gen_ids.water = resolve("water", 5, true);
}

Ref<Noise> VoxelWorld::_get_noise() {
	if (noise.is_valid()) {
		return noise;
	}
	if (default_noise.is_null()) {
		default_noise.instantiate();
		default_noise->set_seed(seed);
		default_noise->set_noise_type(FastNoiseLite::TYPE_SIMPLEX_SMOOTH);
		default_noise->set_frequency(0.012);
		default_noise->set_fractal_type(FastNoiseLite::FRACTAL_FBM);
		default_noise->set_fractal_octaves(4);
	}
	return default_noise;
}

Ref<Material> VoxelWorld::_get_material(bool p_transparent) {
	const Ref<Material> &user = p_transparent ? transparent_material : material;
	if (user.is_valid()) {
		return user;
	}
	Ref<Material> &def = p_transparent ? default_transparent_material : default_material;
	if (def.is_null()) {
		Ref<StandardMaterial3D> m;
		m.instantiate();
		m->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		m->set_roughness(0.95);
		if (p_transparent) {
			m->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
		}
		Ref<VoxelLibrary> lib = _get_library();
		if (lib->get_atlas().is_valid()) {
			m->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, lib->get_atlas());
			m->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_NEAREST);
		}
		def = m;
	}
	return def;
}

void VoxelWorld::_clear_noise_cache() {
	default_noise.unref();
	cave_noise.unref();
}

// ----------------------------------------------------------------------------- terrain generation
int VoxelWorld::_column_height(int p_wx, int p_wz) {
	Ref<Noise> n = _get_noise();
	const real_t v = n->get_noise_2d(p_wx * terrain_scale, p_wz * terrain_scale);
	const int h = sea_level + 4 + (int)Math::round(v * terrain_height);
	return CLAMP(h, 1, vertical_chunks * CHUNK_SIZE - 2);
}

uint8_t VoxelWorld::_voxel_from_height(int p_wx, int p_wy, int p_wz, int p_height) {
	const int snow_line = sea_level + 4 + terrain_height * 7 / 10;
	uint8_t id = VoxelCore::layer_block(p_wy, p_height, sea_level, snow_line, gen_ids);
	if (generate_caves && id != 0 && id != gen_ids.water && id != gen_ids.bedrock && p_wy > 2 && p_wy < p_height - 3) {
		if (cave_noise.is_null()) {
			cave_noise.instantiate();
			cave_noise->set_seed(seed + 1337);
			cave_noise->set_noise_type(FastNoiseLite::TYPE_SIMPLEX_SMOOTH);
			cave_noise->set_frequency(0.045);
		}
		if (cave_noise->get_noise_3d(p_wx, p_wy, p_wz) > 0.55) {
			id = 0;
		}
	}
	return id;
}

uint8_t VoxelWorld::_generate_voxel(int p_wx, int p_wy, int p_wz) {
	_ensure_table();
	return _voxel_from_height(p_wx, p_wy, p_wz, _column_height(p_wx, p_wz));
}

void VoxelWorld::_generate_chunk_data(Chunk *p_chunk) {
	_ensure_table();
	const int cs = CHUNK_SIZE;
	const int bx = p_chunk->pos.x * cs;
	const int by = p_chunk->pos.y * cs;
	const int bz = p_chunk->pos.z * cs;
	int heights[CHUNK_SIZE * CHUNK_SIZE];
	int max_h = 0;
	for (int z = 0; z < cs; z++) {
		for (int x = 0; x < cs; x++) {
			const int h = _column_height(bx + x, bz + z);
			heights[x + cs * z] = h;
			max_h = MAX(max_h, h);
		}
	}
	if (by > MAX(max_h, sea_level)) {
		return; // Entirely air.
	}
	for (int z = 0; z < cs; z++) {
		for (int y = 0; y < cs; y++) {
			for (int x = 0; x < cs; x++) {
				p_chunk->voxels[VoxelCore::voxel_index(x, y, z)] = _voxel_from_height(bx + x, by + y, bz + z, heights[x + cs * z]);
			}
		}
	}
}

// ----------------------------------------------------------------------------- chunk management
VoxelWorld::Chunk *VoxelWorld::_get_chunk(const Vector3i &p_pos) const {
	Chunk *const *c = chunks.getptr(p_pos);
	return c ? *c : nullptr;
}

VoxelWorld::Chunk *VoxelWorld::_load_chunk(const Vector3i &p_pos) {
	Chunk *c = memnew(Chunk);
	c->pos = p_pos;
	Vector<uint8_t> *saved = saved_chunks.getptr(p_pos);
	if (saved && VoxelCore::rle_decode(saved->ptr(), saved->size(), c->voxels)) {
		c->modified = true;
		saved_chunks.erase(p_pos);
	} else {
		if (saved) {
			saved_chunks.erase(p_pos);
			memset(c->voxels, 0, sizeof(c->voxels));
		}
		_generate_chunk_data(c);
	}
	chunks.insert(p_pos, c);

	_mark_dirty(p_pos, false);
	static const Vector3i FACE_NEIGHBORS[6] = { Vector3i(1, 0, 0), Vector3i(-1, 0, 0), Vector3i(0, 1, 0), Vector3i(0, -1, 0), Vector3i(0, 0, 1), Vector3i(0, 0, -1) };
	for (int i = 0; i < 6; i++) {
		_mark_dirty(p_pos + FACE_NEIGHBORS[i], false);
	}
	emit_signal(SNAME("chunk_generated"), p_pos);
	return c;
}

void VoxelWorld::_free_chunk_nodes(Chunk *p_chunk) {
	Node *mesh_node = ObjectDB::get_instance<Node>(p_chunk->mesh_id);
	if (mesh_node) {
		mesh_node->queue_free();
	}
	Node *body_node = ObjectDB::get_instance<Node>(p_chunk->body_id);
	if (body_node) {
		body_node->queue_free();
	}
	p_chunk->mesh_id = ObjectID();
	p_chunk->body_id = ObjectID();
}

void VoxelWorld::_unload_chunk(const Vector3i &p_pos) {
	Chunk **cp = chunks.getptr(p_pos);
	if (!cp) {
		return;
	}
	Chunk *c = *cp;
	if (c->modified) {
		saved_chunks[p_pos] = encode_chunk(c->voxels);
	}
	_free_chunk_nodes(c);
	chunks.erase(p_pos);
	dirty_set.erase(p_pos);
	memdelete(c);
}

void VoxelWorld::_free_all_chunks(bool p_keep_modified) {
	LocalVector<Vector3i> keys;
	for (const KeyValue<Vector3i, Chunk *> &kv : chunks) {
		keys.push_back(kv.key);
	}
	for (const Vector3i &k : keys) {
		if (p_keep_modified) {
			_unload_chunk(k);
		} else {
			Chunk *c = chunks[k];
			_free_chunk_nodes(c);
			chunks.erase(k);
			memdelete(c);
		}
	}
	gen_queue.clear();
	dirty_list.clear();
	dirty_set.clear();
}

void VoxelWorld::_mark_dirty(const Vector3i &p_pos, bool p_priority) {
	if (!chunks.has(p_pos)) {
		return;
	}
	if (dirty_set.has(p_pos)) {
		if (p_priority) {
			const int idx = dirty_list.find(p_pos);
			if (idx > 0) {
				dirty_list.remove_at(idx);
				dirty_list.insert(0, p_pos);
			}
		}
		return;
	}
	dirty_set.insert(p_pos);
	if (p_priority) {
		dirty_list.insert(0, p_pos);
	} else {
		dirty_list.push_back(p_pos);
	}
}

void VoxelWorld::_mark_all_dirty() {
	for (const KeyValue<Vector3i, Chunk *> &kv : chunks) {
		_mark_dirty(kv.key, false);
	}
}

bool VoxelWorld::_can_mesh(const Vector3i &p_pos) const {
	static const Vector3i FACE_NEIGHBORS[6] = { Vector3i(1, 0, 0), Vector3i(-1, 0, 0), Vector3i(0, 1, 0), Vector3i(0, -1, 0), Vector3i(0, 0, 1), Vector3i(0, 0, -1) };
	const int64_t vd2 = (int64_t)view_distance * view_distance;
	for (int i = 0; i < 6; i++) {
		const Vector3i np = p_pos + FACE_NEIGHBORS[i];
		if (chunks.has(np)) {
			continue;
		}
		if (np.y < 0 || np.y >= vertical_chunks) {
			continue; // Outside the world: reads as air.
		}
		const int64_t dx = (int64_t)np.x - stream_center.x;
		const int64_t dz = (int64_t)np.z - stream_center.z;
		if (!streaming || dx * dx + dz * dz > vd2) {
			continue; // Will never be loaded.
		}
		return false; // Wait for the neighbour so the border faces are correct.
	}
	return true;
}

void VoxelWorld::_mesh_chunk(Chunk *p_chunk) {
	_ensure_table();
	VoxelCore::Neighborhood nb;
	nb.origin[0] = p_chunk->pos.x * CHUNK_SIZE;
	nb.origin[1] = p_chunk->pos.y * CHUNK_SIZE;
	nb.origin[2] = p_chunk->pos.z * CHUNK_SIZE;
	for (int dz = -1; dz <= 1; dz++) {
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				const Chunk *n = _get_chunk(p_chunk->pos + Vector3i(dx, dy, dz));
				nb.chunks[(dx + 1) + 3 * ((dy + 1) + 3 * (dz + 1))] = n ? n->voxels : nullptr;
			}
		}
	}
	VoxelCore::ChunkMeshResult res;
	VoxelCore::mesh_chunk(nb, table, res, generate_collision);

	const Vector3 origin = Vector3(p_chunk->pos.x * CHUNK_SIZE, p_chunk->pos.y * CHUNK_SIZE, p_chunk->pos.z * CHUNK_SIZE);

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	if (!res.opaque.empty()) {
		Array arrays;
		fill_arrays(res.opaque, arrays);
		const int s = mesh->get_surface_count();
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
		mesh->surface_set_material(s, _get_material(false));
	}
	if (!res.transparent.empty()) {
		Array arrays;
		fill_arrays(res.transparent, arrays);
		const int s = mesh->get_surface_count();
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
		mesh->surface_set_material(s, _get_material(true));
	}

	MeshInstance3D *mi = ObjectDB::get_instance<MeshInstance3D>(p_chunk->mesh_id);
	if (mesh->get_surface_count() > 0) {
		if (!mi) {
			mi = memnew(MeshInstance3D);
			mi->set_position(origin);
			add_child(mi, false, INTERNAL_MODE_FRONT);
			p_chunk->mesh_id = mi->get_instance_id();
		}
		mi->set_mesh(mesh);
	} else if (mi) {
		mi->queue_free();
		p_chunk->mesh_id = ObjectID();
	}

	StaticBody3D *body = ObjectDB::get_instance<StaticBody3D>(p_chunk->body_id);
	if (generate_collision && !res.collision.empty()) {
		const int vcount = (int)(res.collision.size() / 3);
		PackedVector3Array faces;
		faces.resize(vcount);
		Vector3 *fw = faces.ptrw();
		for (int i = 0; i < vcount; i++) {
			fw[i] = Vector3(res.collision[i * 3], res.collision[i * 3 + 1], res.collision[i * 3 + 2]);
		}
		Ref<ConcavePolygonShape3D> shape;
		shape.instantiate();
		shape->set_faces(faces);
		if (!body) {
			body = memnew(StaticBody3D);
			body->set_position(origin);
			CollisionShape3D *cs = memnew(CollisionShape3D);
			body->add_child(cs);
			add_child(body, false, INTERNAL_MODE_FRONT);
			p_chunk->body_id = body->get_instance_id();
		}
		CollisionShape3D *cs = Object::cast_to<CollisionShape3D>(body->get_child(0));
		if (cs) {
			cs->set_shape(shape);
		}
	} else if (body) {
		body->queue_free();
		p_chunk->body_id = ObjectID();
	}

	emit_signal(SNAME("chunk_meshed"), p_chunk->pos);
}

// ----------------------------------------------------------------------------- streaming
Vector3i VoxelWorld::_get_stream_center() const {
	Vector3 local;
	if (!target_path.is_empty()) {
		Node3D *t = Object::cast_to<Node3D>(get_node_or_null(target_path));
		if (t && t->is_inside_tree() && is_inside_tree()) {
			local = get_global_transform().affine_inverse().xform(t->get_global_position());
		}
	}
	const int cs = CHUNK_SIZE;
	return Vector3i(VoxelCore::floor_div((int)Math::floor(local.x), cs), CLAMP(VoxelCore::floor_div((int)Math::floor(local.y), cs), 0, vertical_chunks - 1), VoxelCore::floor_div((int)Math::floor(local.z), cs));
}

void VoxelWorld::_update_streaming() {
	const Vector3i center = _get_stream_center();
	if (!force_requeue && center.x == stream_center.x && center.z == stream_center.z) {
		return;
	}
	force_requeue = false;
	stream_center = center;

	const int vd = view_distance;
	LocalVector<ChunkEntry> entries;
	for (int dz = -vd; dz <= vd; dz++) {
		for (int dx = -vd; dx <= vd; dx++) {
			const int d2 = dx * dx + dz * dz;
			if (d2 > vd * vd) {
				continue;
			}
			for (int y = 0; y < vertical_chunks; y++) {
				const Vector3i p(center.x + dx, y, center.z + dz);
				if (chunks.has(p)) {
					continue;
				}
				ChunkEntry e;
				e.dist = d2 + (y - center.y) * (y - center.y);
				e.pos = p;
				entries.push_back(e);
			}
		}
	}
	entries.sort_custom<ChunkEntryFarthestFirst>();
	gen_queue.clear();
	for (const ChunkEntry &e : entries) {
		gen_queue.push_back(e.pos);
	}

	// Unload chunks that fell out of range (one ring of hysteresis).
	LocalVector<Vector3i> to_unload;
	const int64_t limit = (int64_t)(vd + 1) * (vd + 1);
	for (const KeyValue<Vector3i, Chunk *> &kv : chunks) {
		const int64_t dx = (int64_t)kv.key.x - center.x;
		const int64_t dz = (int64_t)kv.key.z - center.z;
		if (dx * dx + dz * dz > limit) {
			to_unload.push_back(kv.key);
		}
	}
	for (const Vector3i &p : to_unload) {
		_unload_chunk(p);
	}
}

void VoxelWorld::_process_queues() {
	_ensure_table();
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	const uint64_t budget = (uint64_t)build_budget_msec * 1000;
	bool did_work = false;
	bool progress = true;
	while (progress) {
		progress = false;
		if (did_work && OS::get_singleton()->get_ticks_usec() - start > budget) {
			break;
		}
		if (!gen_queue.is_empty()) {
			const Vector3i p = gen_queue[gen_queue.size() - 1];
			gen_queue.resize(gen_queue.size() - 1);
			if (!chunks.has(p)) {
				_load_chunk(p);
			}
			progress = true;
			did_work = true;
		}
		if (did_work && OS::get_singleton()->get_ticks_usec() - start > budget) {
			break;
		}
		// Mesh the first dirty chunk whose neighbours are ready.
		for (uint32_t i = 0; i < dirty_list.size();) {
			const Vector3i p = dirty_list[i];
			if (!dirty_set.has(p) || !chunks.has(p)) {
				dirty_list.remove_at(i); // Stale entry (unloaded or already meshed).
				continue;
			}
			if (!_can_mesh(p)) {
				i++;
				continue;
			}
			dirty_set.erase(p);
			dirty_list.remove_at(i);
			_mesh_chunk(chunks[p]);
			progress = true;
			did_work = true;
			break;
		}
	}
}

void VoxelWorld::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			set_process(true);
			if (generate_on_ready) {
				start_generation();
			}
		} break;
		case NOTIFICATION_PROCESS: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			if (streaming) {
				_update_streaming();
			}
			_process_queues();
		} break;
	}
}

// ----------------------------------------------------------------------------- property setters
void VoxelWorld::set_library(const Ref<VoxelLibrary> &p_library) {
	if (library == p_library) {
		return;
	}
	if (library.is_valid()) {
		library->disconnect_changed(callable_mp(this, &VoxelWorld::_library_changed));
	}
	library = p_library;
	if (library.is_valid()) {
		library->connect_changed(callable_mp(this, &VoxelWorld::_library_changed));
	}
	default_material.unref();
	default_transparent_material.unref();
	_library_changed();
}

void VoxelWorld::set_noise(const Ref<Noise> &p_noise) {
	noise = p_noise;
	if (is_inside_tree()) {
		regenerate();
	}
}

void VoxelWorld::set_material(const Ref<Material> &p_material) {
	material = p_material;
	_mark_all_dirty();
}

void VoxelWorld::set_transparent_material(const Ref<Material> &p_material) {
	transparent_material = p_material;
	_mark_all_dirty();
}

void VoxelWorld::set_seed(int p_seed) {
	seed = p_seed;
	_clear_noise_cache();
	if (is_inside_tree()) {
		regenerate();
	}
}

void VoxelWorld::set_view_distance(int p_distance) {
	view_distance = CLAMP(p_distance, 1, 32);
	force_requeue = true;
}

void VoxelWorld::set_vertical_chunks(int p_count) {
	vertical_chunks = CLAMP(p_count, 1, 16);
	if (is_inside_tree()) {
		regenerate();
	}
}

void VoxelWorld::set_target_path(const NodePath &p_path) {
	target_path = p_path;
	force_requeue = true;
}

void VoxelWorld::set_generate_collision(bool p_enabled) {
	if (generate_collision == p_enabled) {
		return;
	}
	generate_collision = p_enabled;
	_mark_all_dirty();
}

void VoxelWorld::set_generate_caves(bool p_enabled) {
	generate_caves = p_enabled;
	if (is_inside_tree()) {
		regenerate();
	}
}

void VoxelWorld::set_sea_level(int p_level) {
	sea_level = CLAMP(p_level, 1, 255);
	if (is_inside_tree()) {
		regenerate();
	}
}

void VoxelWorld::set_terrain_height(int p_height) {
	terrain_height = CLAMP(p_height, 1, 128);
	if (is_inside_tree()) {
		regenerate();
	}
}

void VoxelWorld::set_terrain_scale(real_t p_scale) {
	terrain_scale = CLAMP(p_scale, (real_t)0.01, (real_t)16.0);
	if (is_inside_tree()) {
		regenerate();
	}
}

// ----------------------------------------------------------------------------- public API
void VoxelWorld::start_generation() {
	streaming = true;
	force_requeue = true;
	if (is_inside_tree()) {
		set_process(true);
	}
}

void VoxelWorld::stop_generation() {
	streaming = false;
	gen_queue.clear();
}

int VoxelWorld::_set_voxel_internal(const Vector3i &p_pos, int p_id, bool p_emit) {
	ERR_FAIL_COND_V_MSG(p_id < 0 || p_id > 255, -1, "Voxel id must be in the range 0-255.");
	Vector3i local;
	const Vector3i cpos = chunk_of(p_pos, local);
	if (cpos.y < 0 || cpos.y >= vertical_chunks) {
		return -1; // Outside the world height.
	}
	Chunk *c = _get_chunk(cpos);
	if (!c) {
		c = _load_chunk(cpos);
	}
	const int idx = VoxelCore::voxel_index(local.x, local.y, local.z);
	const int old_id = c->voxels[idx];
	if (old_id == p_id) {
		return old_id;
	}
	c->voxels[idx] = (uint8_t)p_id;
	c->modified = true;
	_mark_dirty(cpos, true);
	const int last = CHUNK_SIZE - 1;
	for (int dz = -1; dz <= 1; dz++) {
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				if (dx == 0 && dy == 0 && dz == 0) {
					continue;
				}
				if ((dx < 0 && local.x != 0) || (dx > 0 && local.x != last) || (dy < 0 && local.y != 0) || (dy > 0 && local.y != last) || (dz < 0 && local.z != 0) || (dz > 0 && local.z != last)) {
					continue;
				}
				_mark_dirty(cpos + Vector3i(dx, dy, dz), true);
			}
		}
	}
	if (p_emit) {
		emit_signal(SNAME("voxel_changed"), p_pos, old_id, p_id);
	}
	return old_id;
}

void VoxelWorld::set_voxel(const Vector3i &p_pos, int p_id) {
	_set_voxel_internal(p_pos, p_id, true);
}

int VoxelWorld::get_voxel(const Vector3i &p_pos) {
	Vector3i local;
	const Vector3i cpos = chunk_of(p_pos, local);
	if (cpos.y < 0 || cpos.y >= vertical_chunks) {
		return 0;
	}
	const int idx = VoxelCore::voxel_index(local.x, local.y, local.z);
	const Chunk *c = _get_chunk(cpos);
	if (c) {
		return c->voxels[idx];
	}
	const Vector<uint8_t> *saved = saved_chunks.getptr(cpos);
	if (saved) {
		uint8_t tmp[VoxelCore::CHUNK_VOLUME];
		if (VoxelCore::rle_decode(saved->ptr(), saved->size(), tmp)) {
			return tmp[idx];
		}
	}
	return _generate_voxel(p_pos.x, p_pos.y, p_pos.z);
}

void VoxelWorld::fill_box(const Vector3i &p_from, const Vector3i &p_to, int p_id) {
	const Vector3i lo = p_from.min(p_to);
	const Vector3i hi = p_from.max(p_to);
	const int64_t volume = (int64_t)(hi.x - lo.x + 1) * (hi.y - lo.y + 1) * (hi.z - lo.z + 1);
	ERR_FAIL_COND_MSG(volume > (1 << 24), "fill_box() volume is too large (limit is 16777216 voxels).");
	for (int z = lo.z; z <= hi.z; z++) {
		for (int y = lo.y; y <= hi.y; y++) {
			for (int x = lo.x; x <= hi.x; x++) {
				_set_voxel_internal(Vector3i(x, y, z), p_id, false);
			}
		}
	}
}

void VoxelWorld::fill_sphere(const Vector3 &p_center, real_t p_radius, int p_id) {
	ERR_FAIL_COND_MSG(p_radius <= 0, "Radius must be positive.");
	ERR_FAIL_COND_MSG(p_radius > 256, "fill_sphere() radius is too large (limit is 256).");
	const int r = (int)Math::ceil(p_radius);
	const Vector3i c(Math::floor(p_center.x), Math::floor(p_center.y), Math::floor(p_center.z));
	const real_t r2 = p_radius * p_radius;
	for (int z = -r; z <= r; z++) {
		for (int y = -r; y <= r; y++) {
			for (int x = -r; x <= r; x++) {
				const Vector3 d = Vector3(c.x + x + 0.5, c.y + y + 0.5, c.z + z + 0.5) - p_center;
				if (d.length_squared() <= r2) {
					_set_voxel_internal(c + Vector3i(x, y, z), p_id, false);
				}
			}
		}
	}
}

Vector3i VoxelWorld::world_to_voxel(const Vector3 &p_world_position) const {
	Vector3 l = p_world_position;
	if (is_inside_tree()) {
		l = get_global_transform().affine_inverse().xform(p_world_position);
	}
	return Vector3i((int)Math::floor(l.x), (int)Math::floor(l.y), (int)Math::floor(l.z));
}

Vector3 VoxelWorld::voxel_to_world(const Vector3i &p_voxel) const {
	const Vector3 l = Vector3(p_voxel.x + 0.5, p_voxel.y + 0.5, p_voxel.z + 0.5);
	return is_inside_tree() ? get_global_transform().xform(l) : l;
}

Dictionary VoxelWorld::raycast(const Vector3 &p_origin, const Vector3 &p_direction, real_t p_max_distance) {
	Dictionary result;
	result["hit"] = false;
	const real_t dir_len = p_direction.length();
	ERR_FAIL_COND_V_MSG(dir_len < CMP_EPSILON, result, "Raycast direction must not be zero.");
	_ensure_table();

	const Transform3D inv = is_inside_tree() ? get_global_transform().affine_inverse() : Transform3D();
	const Vector3 lo = inv.xform(p_origin);
	const Vector3 ld = inv.basis.xform(p_direction);
	const real_t scale = ld.length() / dir_len; // Local units per world unit.
	if (scale < CMP_EPSILON) {
		return result;
	}
	auto getter = [this](int x, int y, int z) -> int {
		const int id = get_voxel(Vector3i(x, y, z));
		return (id > 0 && table.solid[id]) ? id : 0;
	};
	const VoxelCore::RayHit h = VoxelCore::raycast(getter, lo.x, lo.y, lo.z, ld.x, ld.y, ld.z, p_max_distance * scale);
	if (!h.hit) {
		return result;
	}
	result["hit"] = true;
	result["position"] = Vector3i(h.voxel[0], h.voxel[1], h.voxel[2]);
	result["normal"] = Vector3i(h.normal[0], h.normal[1], h.normal[2]);
	result["voxel_id"] = h.id;
	result["distance"] = h.distance / scale;
	return result;
}

void VoxelWorld::clear() {
	_free_all_chunks(false);
	saved_chunks.clear();
	force_requeue = true;
	stream_center = Vector3i(INT32_MAX, 0, INT32_MAX);
}

void VoxelWorld::regenerate() {
	_free_all_chunks(true); // Edited chunks are kept (stored) and come back when streamed in again.
	_clear_noise_cache();
	table_dirty = true;
	force_requeue = true;
	stream_center = Vector3i(INT32_MAX, 0, INT32_MAX);
}

// ----------------------------------------------------------------------------- persistence
Error VoxelWorld::save_to_file(const String &p_path) {
	Error err = OK;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE, &err);
	ERR_FAIL_COND_V_MSG(f.is_null(), err, vformat("Cannot open '%s' for writing.", p_path));

	HashMap<Vector3i, Vector<uint8_t>> all;
	for (const KeyValue<Vector3i, Vector<uint8_t>> &kv : saved_chunks) {
		all.insert(kv.key, kv.value);
	}
	for (const KeyValue<Vector3i, Chunk *> &kv : chunks) {
		if (kv.value->modified) {
			all[kv.key] = encode_chunk(kv.value->voxels);
		}
	}
	f->store_buffer((const uint8_t *)WORLD_MAGIC, 4);
	f->store_8(WORLD_FILE_VERSION);
	f->store_32((uint32_t)seed);
	f->store_32((uint32_t)all.size());
	for (const KeyValue<Vector3i, Vector<uint8_t>> &kv : all) {
		f->store_32((uint32_t)kv.key.x);
		f->store_32((uint32_t)kv.key.y);
		f->store_32((uint32_t)kv.key.z);
		f->store_32((uint32_t)kv.value.size());
		f->store_buffer(kv.value.ptr(), kv.value.size());
	}
	return f->get_error();
}

Error VoxelWorld::load_from_file(const String &p_path) {
	Error err = OK;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ, &err);
	ERR_FAIL_COND_V_MSG(f.is_null(), err, vformat("Cannot open '%s' for reading.", p_path));

	char magic[4];
	ERR_FAIL_COND_V_MSG(f->get_buffer((uint8_t *)magic, 4) != 4 || memcmp(magic, WORLD_MAGIC, 4) != 0, ERR_FILE_UNRECOGNIZED, "Not a VOXEL ENGINE world file.");
	const uint8_t version = f->get_8();
	ERR_FAIL_COND_V_MSG(version != WORLD_FILE_VERSION, ERR_FILE_UNRECOGNIZED, vformat("Unsupported world file version %d.", (int)version));
	const int file_seed = (int32_t)f->get_32();
	const uint32_t count = f->get_32();
	ERR_FAIL_COND_V_MSG(count > (1u << 22), ERR_FILE_CORRUPT, "World file reports an implausible chunk count.");

	HashMap<Vector3i, Vector<uint8_t>> parsed;
	uint8_t tmp[VoxelCore::CHUNK_VOLUME];
	for (uint32_t i = 0; i < count; i++) {
		const Vector3i pos((int32_t)f->get_32(), (int32_t)f->get_32(), (int32_t)f->get_32());
		const uint32_t len = f->get_32();
		ERR_FAIL_COND_V_MSG(f->get_error() != OK || len == 0 || len > 3 * VoxelCore::CHUNK_VOLUME, ERR_FILE_CORRUPT, "World file is corrupt.");
		Vector<uint8_t> data;
		data.resize((int)len);
		ERR_FAIL_COND_V_MSG(f->get_buffer(data.ptrw(), len) != len, ERR_FILE_CORRUPT, "World file is truncated.");
		ERR_FAIL_COND_V_MSG(!VoxelCore::rle_decode(data.ptr(), data.size(), tmp), ERR_FILE_CORRUPT, "World file contains an invalid chunk.");
		parsed[pos] = data;
	}

	clear();
	seed = file_seed;
	_clear_noise_cache();
	for (const KeyValue<Vector3i, Vector<uint8_t>> &kv : parsed) {
		saved_chunks.insert(kv.key, kv.value);
	}
	return OK;
}

// ----------------------------------------------------------------------------- binding
void VoxelWorld::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_library", "library"), &VoxelWorld::set_library);
	ClassDB::bind_method(D_METHOD("get_library"), &VoxelWorld::get_library);
	ClassDB::bind_method(D_METHOD("set_noise", "noise"), &VoxelWorld::set_noise);
	ClassDB::bind_method(D_METHOD("get_noise"), &VoxelWorld::get_noise);
	ClassDB::bind_method(D_METHOD("set_material", "material"), &VoxelWorld::set_material);
	ClassDB::bind_method(D_METHOD("get_material"), &VoxelWorld::get_material);
	ClassDB::bind_method(D_METHOD("set_transparent_material", "material"), &VoxelWorld::set_transparent_material);
	ClassDB::bind_method(D_METHOD("get_transparent_material"), &VoxelWorld::get_transparent_material);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &VoxelWorld::set_seed);
	ClassDB::bind_method(D_METHOD("get_seed"), &VoxelWorld::get_seed);
	ClassDB::bind_method(D_METHOD("set_view_distance", "chunks"), &VoxelWorld::set_view_distance);
	ClassDB::bind_method(D_METHOD("get_view_distance"), &VoxelWorld::get_view_distance);
	ClassDB::bind_method(D_METHOD("set_vertical_chunks", "chunks"), &VoxelWorld::set_vertical_chunks);
	ClassDB::bind_method(D_METHOD("get_vertical_chunks"), &VoxelWorld::get_vertical_chunks);
	ClassDB::bind_method(D_METHOD("set_target_path", "path"), &VoxelWorld::set_target_path);
	ClassDB::bind_method(D_METHOD("get_target_path"), &VoxelWorld::get_target_path);
	ClassDB::bind_method(D_METHOD("set_generate_on_ready", "enabled"), &VoxelWorld::set_generate_on_ready);
	ClassDB::bind_method(D_METHOD("get_generate_on_ready"), &VoxelWorld::get_generate_on_ready);
	ClassDB::bind_method(D_METHOD("set_generate_collision", "enabled"), &VoxelWorld::set_generate_collision);
	ClassDB::bind_method(D_METHOD("get_generate_collision"), &VoxelWorld::get_generate_collision);
	ClassDB::bind_method(D_METHOD("set_generate_caves", "enabled"), &VoxelWorld::set_generate_caves);
	ClassDB::bind_method(D_METHOD("get_generate_caves"), &VoxelWorld::get_generate_caves);
	ClassDB::bind_method(D_METHOD("set_sea_level", "level"), &VoxelWorld::set_sea_level);
	ClassDB::bind_method(D_METHOD("get_sea_level"), &VoxelWorld::get_sea_level);
	ClassDB::bind_method(D_METHOD("set_terrain_height", "height"), &VoxelWorld::set_terrain_height);
	ClassDB::bind_method(D_METHOD("get_terrain_height"), &VoxelWorld::get_terrain_height);
	ClassDB::bind_method(D_METHOD("set_terrain_scale", "scale"), &VoxelWorld::set_terrain_scale);
	ClassDB::bind_method(D_METHOD("get_terrain_scale"), &VoxelWorld::get_terrain_scale);
	ClassDB::bind_method(D_METHOD("set_build_budget_msec", "msec"), &VoxelWorld::set_build_budget_msec);
	ClassDB::bind_method(D_METHOD("get_build_budget_msec"), &VoxelWorld::get_build_budget_msec);

	ClassDB::bind_method(D_METHOD("start_generation"), &VoxelWorld::start_generation);
	ClassDB::bind_method(D_METHOD("stop_generation"), &VoxelWorld::stop_generation);
	ClassDB::bind_method(D_METHOD("is_generating"), &VoxelWorld::is_generating);

	ClassDB::bind_method(D_METHOD("set_voxel", "position", "id"), &VoxelWorld::set_voxel);
	ClassDB::bind_method(D_METHOD("get_voxel", "position"), &VoxelWorld::get_voxel);
	ClassDB::bind_method(D_METHOD("fill_box", "from", "to", "id"), &VoxelWorld::fill_box);
	ClassDB::bind_method(D_METHOD("fill_sphere", "center", "radius", "id"), &VoxelWorld::fill_sphere);
	ClassDB::bind_method(D_METHOD("world_to_voxel", "world_position"), &VoxelWorld::world_to_voxel);
	ClassDB::bind_method(D_METHOD("voxel_to_world", "voxel"), &VoxelWorld::voxel_to_world);
	ClassDB::bind_method(D_METHOD("raycast", "origin", "direction", "max_distance"), &VoxelWorld::raycast, DEFVAL(10.0));

	ClassDB::bind_method(D_METHOD("clear"), &VoxelWorld::clear);
	ClassDB::bind_method(D_METHOD("regenerate"), &VoxelWorld::regenerate);
	ClassDB::bind_method(D_METHOD("get_loaded_chunk_count"), &VoxelWorld::get_loaded_chunk_count);
	ClassDB::bind_method(D_METHOD("get_pending_chunk_count"), &VoxelWorld::get_pending_chunk_count);
	ClassDB::bind_method(D_METHOD("save_to_file", "path"), &VoxelWorld::save_to_file);
	ClassDB::bind_method(D_METHOD("load_from_file", "path"), &VoxelWorld::load_from_file);

	ADD_GROUP("Generation", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "library", PROPERTY_HINT_RESOURCE_TYPE, "VoxelLibrary"), "set_library", "get_library");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "noise", PROPERTY_HINT_RESOURCE_TYPE, "Noise"), "set_noise", "get_noise");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sea_level", PROPERTY_HINT_RANGE, "1,255,1"), "set_sea_level", "get_sea_level");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "terrain_height", PROPERTY_HINT_RANGE, "1,128,1"), "set_terrain_height", "get_terrain_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "terrain_scale", PROPERTY_HINT_RANGE, "0.01,16,0.01"), "set_terrain_scale", "get_terrain_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "generate_caves"), "set_generate_caves", "get_generate_caves");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vertical_chunks", PROPERTY_HINT_RANGE, "1,16,1"), "set_vertical_chunks", "get_vertical_chunks");
	ADD_GROUP("Streaming", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "view_distance", PROPERTY_HINT_RANGE, "1,32,1"), "set_view_distance", "get_view_distance");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_target_path", "get_target_path");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "generate_on_ready"), "set_generate_on_ready", "get_generate_on_ready");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "build_budget_msec", PROPERTY_HINT_RANGE, "1,100,1,suffix:ms"), "set_build_budget_msec", "get_build_budget_msec");
	ADD_GROUP("Rendering & Physics", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "Material"), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "transparent_material", PROPERTY_HINT_RESOURCE_TYPE, "Material"), "set_transparent_material", "get_transparent_material");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "generate_collision"), "set_generate_collision", "get_generate_collision");

	ADD_SIGNAL(MethodInfo("chunk_generated", PropertyInfo(Variant::VECTOR3I, "chunk_position")));
	ADD_SIGNAL(MethodInfo("chunk_meshed", PropertyInfo(Variant::VECTOR3I, "chunk_position")));
	ADD_SIGNAL(MethodInfo("voxel_changed", PropertyInfo(Variant::VECTOR3I, "position"), PropertyInfo(Variant::INT, "old_id"), PropertyInfo(Variant::INT, "new_id")));
}

VoxelWorld::~VoxelWorld() {
	for (const KeyValue<Vector3i, Chunk *> &kv : chunks) {
		memdelete(kv.value);
	}
	chunks.clear();
}
