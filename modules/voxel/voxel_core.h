/**************************************************************************/
/*  voxel_core.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent voxel algorithms: chunk indexing, face-culling mesher with baked ambient
// occlusion, RLE codec, DDA raycast and terrain layering. Deliberately free of engine headers so it
// can be unit-tested standalone (see tests_standalone/).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace VoxelCore {

constexpr int CHUNK_SIZE = 16;
constexpr int CHUNK_VOLUME = CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE;

inline int voxel_index(int x, int y, int z) {
	return x + (y << 4) + (z << 8);
}

inline int floor_div(int a, int b) {
	int q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0))) {
		q--;
	}
	return q;
}

inline int floor_mod(int a, int b) {
	int m = a % b;
	return m < 0 ? m + b : m;
}

// ----------------------------------------------------------------------------- block table
struct BlockTable {
	bool solid[256];
	bool transparent[256];
	float color[256][4];
	int tile[256][3]; // top, bottom, side atlas tile index; -1 = none.
	int atlas_cols = 1;
	int atlas_rows = 1;
	bool use_atlas = false;

	BlockTable() {
		for (int i = 0; i < 256; i++) {
			solid[i] = false;
			transparent[i] = false;
			color[i][0] = color[i][1] = color[i][2] = color[i][3] = 1.0f;
			tile[i][0] = tile[i][1] = tile[i][2] = -1;
		}
	}

	// Opaque blocks hide the faces behind them. Air (id 0) is never opaque.
	bool is_opaque(int id) const { return id != 0 && !transparent[id]; }
};

// ----------------------------------------------------------------------------- neighbourhood
// 3x3x3 block of chunk data pointers around the chunk being meshed. Index = (cx+1) + 3*((cy+1) + 3*(cz+1)).
struct Neighborhood {
	const uint8_t *chunks[27];
	int origin[3] = { 0, 0, 0 }; // World voxel coordinate of the centre chunk's corner (for colour variation).

	Neighborhood() {
		for (int i = 0; i < 27; i++) {
			chunks[i] = nullptr;
		}
	}

	// Local coordinates may range from -16 to 31. Missing chunks read as air.
	uint8_t get(int x, int y, int z) const {
		int cx = x < 0 ? -1 : (x >= CHUNK_SIZE ? 1 : 0);
		int cy = y < 0 ? -1 : (y >= CHUNK_SIZE ? 1 : 0);
		int cz = z < 0 ? -1 : (z >= CHUNK_SIZE ? 1 : 0);
		const uint8_t *c = chunks[(cx + 1) + 3 * ((cy + 1) + 3 * (cz + 1))];
		if (!c) {
			return 0;
		}
		return c[voxel_index(x - cx * CHUNK_SIZE, y - cy * CHUNK_SIZE, z - cz * CHUNK_SIZE)];
	}
};

// ----------------------------------------------------------------------------- mesher
struct MeshBuffers {
	std::vector<float> vertices; // xyz
	std::vector<float> normals; // xyz
	std::vector<float> colors; // rgba
	std::vector<float> uvs; // uv
	std::vector<int32_t> indices;

	int face_count() const { return (int)(indices.size() / 6); }
	bool empty() const { return indices.empty(); }
	void clear() {
		vertices.clear();
		normals.clear();
		colors.clear();
		uvs.clear();
		indices.clear();
	}
};

struct ChunkMeshResult {
	MeshBuffers opaque;
	MeshBuffers transparent;
	std::vector<float> collision; // Triangle soup, xyz per vertex, 3 vertices per triangle.

	void clear() {
		opaque.clear();
		transparent.clear();
		collision.clear();
	}
};

// Face index: 0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z.
// Winding is clockwise seen from outside (the engine's front-face convention).
inline void add_face(MeshBuffers &mb, const Neighborhood &nb, const BlockTable &t, int x, int y, int z, int d, int id, std::vector<float> *collision) {
	static const float AO_LEVELS[4] = { 0.5f, 0.7f, 0.85f, 1.0f };
	static const int CU[4] = { 0, 1, 1, 0 };
	static const int CV[4] = { 0, 0, 1, 1 };

	const int axis = d >> 1;
	const int sign = (d & 1) ? -1 : 1;
	const int ua = (axis + 1) % 3;
	const int va = (axis + 2) % 3;
	const int p[3] = { x, y, z };
	int n[3] = { 0, 0, 0 };
	n[axis] = sign;

	// Deterministic per-voxel brightness variation so large flat areas do not look flat.
	uint32_t h = (uint32_t)(x + nb.origin[0]) * 73856093u ^ (uint32_t)(y + nb.origin[1]) * 19349663u ^ (uint32_t)(z + nb.origin[2]) * 83492791u;
	h ^= h >> 13;
	h *= 0x5bd1e995u;
	h ^= h >> 15;
	const float variation = 0.95f + 0.1f * (float)(h & 255u) / 255.0f;

	float pos[4][3];
	float ao[4];
	float uv[4][2];

	int tile_index = -1;
	if (t.use_atlas) {
		tile_index = t.tile[id][d == 2 ? 0 : (d == 3 ? 1 : 2)];
	}

	for (int i = 0; i < 4; i++) {
		const int su = CU[i] ? 1 : -1;
		const int sv = CV[i] ? 1 : -1;
		int s1[3] = { p[0] + n[0], p[1] + n[1], p[2] + n[2] };
		int s2[3] = { s1[0], s1[1], s1[2] };
		int sc[3] = { s1[0], s1[1], s1[2] };
		s1[ua] += su;
		s2[va] += sv;
		sc[ua] += su;
		sc[va] += sv;
		const int o1 = t.is_opaque(nb.get(s1[0], s1[1], s1[2])) ? 1 : 0;
		const int o2 = t.is_opaque(nb.get(s2[0], s2[1], s2[2])) ? 1 : 0;
		const int oc = t.is_opaque(nb.get(sc[0], sc[1], sc[2])) ? 1 : 0;
		const int level = (o1 && o2) ? 0 : 3 - (o1 + o2 + oc);
		ao[i] = AO_LEVELS[level];

		float q[3] = { (float)x, (float)y, (float)z };
		if (sign > 0) {
			q[axis] += 1.0f;
		}
		q[ua] += (float)CU[i];
		q[va] += (float)CV[i];
		pos[i][0] = q[0];
		pos[i][1] = q[1];
		pos[i][2] = q[2];

		if (tile_index >= 0) {
			float tu, tv;
			if (axis == 0) {
				tu = (float)CV[i];
				tv = 1.0f - (float)CU[i];
			} else if (axis == 2) {
				tu = (float)CU[i];
				tv = 1.0f - (float)CV[i];
			} else {
				tu = (float)CU[i];
				tv = (float)CV[i];
			}
			const int tx = tile_index % t.atlas_cols;
			const int ty = tile_index / t.atlas_cols;
			uv[i][0] = ((float)tx + tu) / (float)t.atlas_cols;
			uv[i][1] = ((float)ty + tv) / (float)t.atlas_rows;
		} else {
			uv[i][0] = 0.0f;
			uv[i][1] = 0.0f;
		}
	}

	// Triangulation: counter-clockwise in the (u,v) plane, reversed for positive faces to get clockwise-from-outside.
	static const int DEFAULT_TRIS[6] = { 0, 1, 2, 0, 2, 3 };
	static const int FLIPPED_TRIS[6] = { 1, 2, 3, 1, 3, 0 };
	const bool flip = (ao[0] + ao[2]) > (ao[1] + ao[3]);
	const int *tris = flip ? FLIPPED_TRIS : DEFAULT_TRIS;

	const int32_t base = (int32_t)(mb.vertices.size() / 3);
	for (int i = 0; i < 4; i++) {
		mb.vertices.push_back(pos[i][0]);
		mb.vertices.push_back(pos[i][1]);
		mb.vertices.push_back(pos[i][2]);
		mb.normals.push_back((float)n[0]);
		mb.normals.push_back((float)n[1]);
		mb.normals.push_back((float)n[2]);
		const float shade = ao[i] * variation;
		mb.colors.push_back(t.color[id][0] * shade);
		mb.colors.push_back(t.color[id][1] * shade);
		mb.colors.push_back(t.color[id][2] * shade);
		mb.colors.push_back(t.color[id][3]);
		mb.uvs.push_back(uv[i][0]);
		mb.uvs.push_back(uv[i][1]);
	}
	for (int k = 0; k < 6; k += 3) {
		const int a = tris[k], b = tris[k + 1], c = tris[k + 2];
		if (sign > 0) {
			mb.indices.push_back(base + a);
			mb.indices.push_back(base + c);
			mb.indices.push_back(base + b);
		} else {
			mb.indices.push_back(base + a);
			mb.indices.push_back(base + b);
			mb.indices.push_back(base + c);
		}
	}

	if (collision) {
		// Collision uses the default triangulation, same winding rule.
		for (int k = 0; k < 6; k += 3) {
			int tri[3] = { DEFAULT_TRIS[k], DEFAULT_TRIS[k + 1], DEFAULT_TRIS[k + 2] };
			if (sign > 0) {
				const int tmp = tri[1];
				tri[1] = tri[2];
				tri[2] = tmp;
			}
			for (int j = 0; j < 3; j++) {
				collision->push_back(pos[tri[j]][0]);
				collision->push_back(pos[tri[j]][1]);
				collision->push_back(pos[tri[j]][2]);
			}
		}
	}
}

inline void mesh_chunk(const Neighborhood &nb, const BlockTable &t, ChunkMeshResult &out, bool p_collision = true) {
	const uint8_t *center = nb.chunks[13];
	if (!center) {
		return;
	}
	static const int DIRS[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	for (int z = 0; z < CHUNK_SIZE; z++) {
		for (int y = 0; y < CHUNK_SIZE; y++) {
			for (int x = 0; x < CHUNK_SIZE; x++) {
				const int id = center[voxel_index(x, y, z)];
				if (id == 0) {
					continue;
				}
				const bool transparent = t.transparent[id];
				for (int d = 0; d < 6; d++) {
					const int nid = nb.get(x + DIRS[d][0], y + DIRS[d][1], z + DIRS[d][2]);
					bool visible;
					if (transparent) {
						visible = (nid != id) && !t.is_opaque(nid);
					} else {
						visible = !t.is_opaque(nid);
					}
					if (visible) {
						add_face(transparent ? out.transparent : out.opaque, nb, t, x, y, z, d, id, (p_collision && t.solid[id] && !t.solid[nid]) ? &out.collision : nullptr);
					} else if (p_collision && t.solid[id] && !t.solid[nid]) {
						// Solid face next to a non-solid, opaque block (cannot happen with default tables, kept for safety).
						MeshBuffers dummy;
						add_face(dummy, nb, t, x, y, z, d, id, &out.collision);
					}
				}
			}
		}
	}
}

// ----------------------------------------------------------------------------- RLE codec
// Stream of runs: u16 length (little endian), u8 value.
inline void rle_encode(const uint8_t *src, std::vector<uint8_t> &out) {
	int i = 0;
	while (i < CHUNK_VOLUME) {
		const uint8_t v = src[i];
		int run = 1;
		while (i + run < CHUNK_VOLUME && src[i + run] == v && run < 65535) {
			run++;
		}
		out.push_back((uint8_t)(run & 255));
		out.push_back((uint8_t)(run >> 8));
		out.push_back(v);
		i += run;
	}
}

// Returns false on malformed data (wrong total length or truncated stream).
inline bool rle_decode(const uint8_t *data, size_t size, uint8_t *dst) {
	size_t pos = 0;
	int written = 0;
	while (pos + 3 <= size) {
		const int run = data[pos] | (data[pos + 1] << 8);
		const uint8_t v = data[pos + 2];
		pos += 3;
		if (run <= 0 || written + run > CHUNK_VOLUME) {
			return false;
		}
		std::memset(dst + written, v, (size_t)run);
		written += run;
	}
	return pos == size && written == CHUNK_VOLUME;
}

// ----------------------------------------------------------------------------- raycast
struct RayHit {
	bool hit = false;
	int voxel[3] = { 0, 0, 0 };
	int normal[3] = { 0, 0, 0 };
	double distance = 0.0;
	int id = 0;
};

// Amanatides & Woo DDA traversal. `getter(x,y,z)` must return the block id to stop on, or 0 to keep going.
template <class Getter>
inline RayHit raycast(const Getter &getter, double ox, double oy, double oz, double dx, double dy, double dz, double max_distance) {
	RayHit r;
	const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
	if (len < 1e-12 || max_distance <= 0.0) {
		return r;
	}
	dx /= len;
	dy /= len;
	dz /= len;

	int v[3] = { (int)std::floor(ox), (int)std::floor(oy), (int)std::floor(oz) };
	const double o[3] = { ox, oy, oz };
	const double dir[3] = { dx, dy, dz };
	int step[3];
	double t_max[3];
	double t_delta[3];
	const double INF = 1e300;
	for (int a = 0; a < 3; a++) {
		if (dir[a] > 0) {
			step[a] = 1;
			t_delta[a] = 1.0 / dir[a];
			t_max[a] = ((double)(v[a] + 1) - o[a]) / dir[a];
		} else if (dir[a] < 0) {
			step[a] = -1;
			t_delta[a] = -1.0 / dir[a];
			t_max[a] = (o[a] - (double)v[a]) / -dir[a];
		} else {
			step[a] = 0;
			t_delta[a] = INF;
			t_max[a] = INF;
		}
	}

	int id = getter(v[0], v[1], v[2]);
	if (id) {
		r.hit = true;
		r.id = id;
		r.voxel[0] = v[0];
		r.voxel[1] = v[1];
		r.voxel[2] = v[2];
		r.distance = 0.0;
		return r;
	}
	for (;;) {
		int a = 0;
		if (t_max[1] < t_max[a]) {
			a = 1;
		}
		if (t_max[2] < t_max[a]) {
			a = 2;
		}
		const double t = t_max[a];
		if (t > max_distance) {
			return r;
		}
		v[a] += step[a];
		t_max[a] += t_delta[a];
		id = getter(v[0], v[1], v[2]);
		if (id) {
			r.hit = true;
			r.id = id;
			r.voxel[0] = v[0];
			r.voxel[1] = v[1];
			r.voxel[2] = v[2];
			r.normal[a] = -step[a];
			r.distance = t;
			return r;
		}
	}
}

// ----------------------------------------------------------------------------- terrain layering
struct GenIds {
	uint8_t grass = 1;
	uint8_t dirt = 2;
	uint8_t stone = 3;
	uint8_t sand = 4;
	uint8_t water = 5;
	uint8_t snow = 8;
	uint8_t bedrock = 9;
};

// Block at world height `wy` in a column whose surface is `height` (top solid voxel).
inline uint8_t layer_block(int wy, int height, int sea_level, int snow_line, const GenIds &ids) {
	if (wy <= 0) {
		return ids.bedrock;
	}
	if (wy > height) {
		return wy <= sea_level ? ids.water : 0;
	}
	const bool beach = height <= sea_level + 1;
	if (wy == height) {
		if (beach) {
			return ids.sand;
		}
		return height >= snow_line ? ids.snow : ids.grass;
	}
	if (height - wy <= 3) {
		return beach ? ids.sand : ids.dirt;
	}
	return ids.stone;
}

} // namespace VoxelCore
