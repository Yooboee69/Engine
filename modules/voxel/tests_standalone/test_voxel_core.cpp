// Standalone tests for voxel_core.h (no engine required).
// Build & run:  g++ -std=c++17 -O1 -Wall -Wextra test_voxel_core.cpp -o /tmp/test_voxel_core && /tmp/test_voxel_core
#include "../voxel_core.h"

#include <cstdio>
#include <cstdlib>
#include <cmath>

using namespace VoxelCore;

static int failures = 0;
#define CHECK(cond, ...)                                  \
	do {                                                  \
		if (!(cond)) {                                    \
			std::printf("FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond); \
			std::printf(__VA_ARGS__);                     \
			std::printf("\n");                            \
			failures++;                                   \
		}                                                 \
	} while (0)

struct Chunk {
	uint8_t v[CHUNK_VOLUME];
	Chunk() { std::memset(v, 0, sizeof(v)); }
	void set(int x, int y, int z, uint8_t id) { v[voxel_index(x, y, z)] = id; }
};

static BlockTable make_table() {
	BlockTable t;
	t.solid[1] = true; // stone, opaque
	t.solid[5] = false; // water, transparent
	t.transparent[5] = true;
	t.solid[6] = true; // glass: solid + transparent
	t.transparent[6] = true;
	return t;
}

static ChunkMeshResult mesh(const Chunk &c, const BlockTable &t, const Chunk *neighbor_px = nullptr) {
	Neighborhood nb;
	nb.chunks[13] = c.v;
	if (neighbor_px) {
		nb.chunks[14] = neighbor_px->v; // (+1, 0, 0)
	}
	ChunkMeshResult r;
	mesh_chunk(nb, t, r);
	return r;
}

// Godot front faces are clockwise seen from outside: (b-a)x(c-a) must oppose the stored normal.
static void check_winding(const MeshBuffers &mb, const char *label) {
	for (size_t i = 0; i + 2 < mb.indices.size(); i += 3) {
		const float *a = &mb.vertices[mb.indices[i] * 3];
		const float *b = &mb.vertices[mb.indices[i + 1] * 3];
		const float *c = &mb.vertices[mb.indices[i + 2] * 3];
		const float *n = &mb.normals[mb.indices[i] * 3];
		const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
		const float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
		const float cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx;
		const float dot = cx * n[0] + cy * n[1] + cz * n[2];
		CHECK(dot < -0.5f, "%s: triangle %zu winding wrong (dot=%f)", label, i / 3, dot);
	}
}

static void test_single_block() {
	BlockTable t = make_table();
	Chunk c;
	c.set(5, 5, 5, 1);
	ChunkMeshResult r = mesh(c, t);
	CHECK(r.opaque.face_count() == 6, "faces=%d", r.opaque.face_count());
	CHECK(r.opaque.vertices.size() == 24 * 3, "verts");
	CHECK(r.opaque.indices.size() == 36, "indices");
	CHECK(r.transparent.empty(), "no transparent");
	CHECK(r.collision.size() == 12 * 3 * 3, "collision floats=%zu", r.collision.size());
	check_winding(r.opaque, "single");
	// All vertices lie on the unit cube at (5,5,5).
	for (size_t i = 0; i < r.opaque.vertices.size(); i += 3) {
		CHECK(r.opaque.vertices[i] >= 5 && r.opaque.vertices[i] <= 6, "x range");
		CHECK(r.opaque.vertices[i + 1] >= 5 && r.opaque.vertices[i + 1] <= 6, "y range");
		CHECK(r.opaque.vertices[i + 2] >= 5 && r.opaque.vertices[i + 2] <= 6, "z range");
	}
}

static void test_adjacent_blocks() {
	BlockTable t = make_table();
	Chunk c;
	c.set(5, 5, 5, 1);
	c.set(6, 5, 5, 1);
	ChunkMeshResult r = mesh(c, t);
	CHECK(r.opaque.face_count() == 10, "faces=%d", r.opaque.face_count());
	check_winding(r.opaque, "adjacent");
}

static void test_slab() {
	BlockTable t = make_table();
	Chunk c;
	for (int z = 0; z < 16; z++) {
		for (int x = 0; x < 16; x++) {
			c.set(x, 0, z, 1);
		}
	}
	ChunkMeshResult r = mesh(c, t);
	CHECK(r.opaque.face_count() == 256 + 256 + 64, "faces=%d", r.opaque.face_count());
	check_winding(r.opaque, "slab");
}

static void test_cross_chunk_culling() {
	BlockTable t = make_table();
	Chunk c, n;
	c.set(15, 5, 5, 1);
	n.set(0, 5, 5, 1);
	ChunkMeshResult r = mesh(c, t, &n);
	CHECK(r.opaque.face_count() == 5, "faces=%d (expected +X face culled)", r.opaque.face_count());
	ChunkMeshResult r2 = mesh(c, t, nullptr);
	CHECK(r2.opaque.face_count() == 6, "faces=%d (missing neighbour reads as air)", r2.opaque.face_count());
}

static void test_transparent() {
	BlockTable t = make_table();
	Chunk c;
	c.set(5, 5, 5, 1); // stone
	c.set(6, 5, 5, 5); // water
	ChunkMeshResult r = mesh(c, t);
	CHECK(r.opaque.face_count() == 6, "stone faces=%d (water does not hide them)", r.opaque.face_count());
	CHECK(r.transparent.face_count() == 5, "water faces=%d (face against stone hidden)", r.transparent.face_count());
	CHECK(r.collision.size() == 12 * 9, "collision only for solid stone, floats=%zu", r.collision.size());
	// Water next to water: shared face culled.
	Chunk w;
	w.set(5, 5, 5, 5);
	w.set(6, 5, 5, 5);
	ChunkMeshResult rw = mesh(w, t);
	CHECK(rw.transparent.face_count() == 10, "water pair faces=%d", rw.transparent.face_count());
	CHECK(rw.collision.empty(), "water has no collision");
	// Glass: solid and transparent -> collision yes.
	Chunk g;
	g.set(5, 5, 5, 6);
	ChunkMeshResult rg = mesh(g, t);
	CHECK(rg.transparent.face_count() == 6 && rg.collision.size() == 12 * 9, "glass");
}

static void test_ao() {
	BlockTable t = make_table();
	Chunk c;
	c.set(5, 5, 5, 1);
	c.set(6, 6, 5, 1); // diagonal neighbour above-right darkens the shared top corner of (5,5,5).
	ChunkMeshResult r = mesh(c, t);
	float lo = 10, hi = 0;
	// Find the top face (+Y normal) vertices of the first block (x in [5,6], y == 6, z in [5,6]).
	for (size_t i = 0; i < r.opaque.vertices.size() / 3; i++) {
		const float *v = &r.opaque.vertices[i * 3];
		const float *n = &r.opaque.normals[i * 3];
		if (n[1] == 1.0f && v[1] == 6.0f && v[0] <= 6.0f && v[2] >= 5.0f && v[2] <= 6.0f && v[0] >= 5.0f) {
			const float g = r.opaque.colors[i * 4 + 1];
			lo = g < lo ? g : lo;
			hi = g > hi ? g : hi;
		}
	}
	// Same face => same per-voxel variation, so the ratio is the pure AO ratio: 0.85 for one occluder.
	CHECK(hi > 0.0f && lo / hi < 0.9f && lo / hi > 0.8f, "ao ratio should be ~0.85, lo=%f hi=%f", lo, hi);
	check_winding(r.opaque, "ao");
}

static void test_rle() {
	Chunk c;
	std::vector<uint8_t> enc;
	rle_encode(c.v, enc);
	CHECK(enc.size() == 3, "uniform chunk -> one run, got %zu bytes", enc.size());
	uint8_t out[CHUNK_VOLUME];
	CHECK(rle_decode(enc.data(), enc.size(), out) && std::memcmp(out, c.v, CHUNK_VOLUME) == 0, "uniform roundtrip");

	std::srand(1234);
	for (int i = 0; i < CHUNK_VOLUME; i++) {
		c.v[i] = (std::rand() % 7 == 0) ? (uint8_t)(std::rand() % 256) : 3;
	}
	enc.clear();
	rle_encode(c.v, enc);
	CHECK(rle_decode(enc.data(), enc.size(), out) && std::memcmp(out, c.v, CHUNK_VOLUME) == 0, "random roundtrip");

	// Worst case: alternating values.
	for (int i = 0; i < CHUNK_VOLUME; i++) {
		c.v[i] = (uint8_t)(i & 1);
	}
	enc.clear();
	rle_encode(c.v, enc);
	CHECK(rle_decode(enc.data(), enc.size(), out) && std::memcmp(out, c.v, CHUNK_VOLUME) == 0, "alternating roundtrip");

	// Malformed data is rejected.
	CHECK(!rle_decode(enc.data(), enc.size() - 1, out), "truncated");
	uint8_t bad[3] = { 0, 0, 1 };
	CHECK(!rle_decode(bad, 3, out), "zero-length run");
	uint8_t shortrun[3] = { 10, 0, 1 };
	CHECK(!rle_decode(shortrun, 3, out), "wrong total");
	uint8_t toolong[6] = { 0xFF, 0xFF, 1, 0xFF, 0xFF, 1 };
	CHECK(!rle_decode(toolong, 6, out), "overflow");
}

static void test_raycast() {
	auto floor_getter = [](int, int y, int) -> int { return y <= 3 ? 1 : 0; };
	RayHit h = raycast(floor_getter, 0.5, 10.5, 0.5, 0, -1, 0, 20);
	CHECK(h.hit && h.voxel[0] == 0 && h.voxel[1] == 3 && h.voxel[2] == 0, "down hit voxel %d %d %d", h.voxel[0], h.voxel[1], h.voxel[2]);
	CHECK(h.normal[0] == 0 && h.normal[1] == 1 && h.normal[2] == 0, "down normal");
	CHECK(std::fabs(h.distance - 6.5) < 1e-9, "down distance %f", h.distance);

	h = raycast(floor_getter, 0.5, 10.0, 0.5, 1, -1, 0, 20);
	CHECK(h.hit && h.voxel[0] == 6 && h.voxel[1] == 3 && h.normal[1] == 1, "diagonal hit %d %d %d", h.voxel[0], h.voxel[1], h.voxel[2]);
	CHECK(std::fabs(h.distance - 6.0 * std::sqrt(2.0)) < 1e-9, "diag distance %f", h.distance);

	h = raycast(floor_getter, 0.5, 10.5, 0.5, 0, -1, 0, 5);
	CHECK(!h.hit, "too short");

	h = raycast(floor_getter, 0.5, 2.5, 0.5, 0, 1, 0, 5);
	CHECK(h.hit && h.distance == 0.0, "start inside");

	h = raycast(floor_getter, -0.5, 10.5, -0.5, 0, -1, 0, 20);
	CHECK(h.hit && h.voxel[0] == -1 && h.voxel[2] == -1 && h.voxel[1] == 3, "negative coords %d %d %d", h.voxel[0], h.voxel[1], h.voxel[2]);

	// Wall in +X: stone at x>=4.
	auto wall = [](int x, int, int) -> int { return x >= 4 ? 2 : 0; };
	h = raycast(wall, 0.5, 0.5, 0.5, 3, 0, 0, 10);
	CHECK(h.hit && h.id == 2 && h.voxel[0] == 4 && h.normal[0] == -1, "wall hit");
	h = raycast(wall, 0.5, 0.5, 0.5, -1, 0, 0, 100);
	CHECK(!h.hit, "ray away from wall");
	h = raycast(wall, 0.5, 0.5, 0.5, 0, 0, 0, 10);
	CHECK(!h.hit, "zero direction");
}

static void test_layers() {
	GenIds ids;
	CHECK(layer_block(0, 30, 20, 40, ids) == ids.bedrock, "bedrock");
	CHECK(layer_block(30, 30, 20, 40, ids) == ids.grass, "grass");
	CHECK(layer_block(29, 30, 20, 40, ids) == ids.dirt, "dirt");
	CHECK(layer_block(20, 30, 20, 40, ids) == ids.stone, "stone");
	CHECK(layer_block(45, 45, 20, 40, ids) == ids.snow, "snow");
	CHECK(layer_block(21, 21, 20, 40, ids) == ids.sand && layer_block(19, 21, 20, 40, ids) == ids.sand, "beach");
	CHECK(layer_block(15, 10, 20, 40, ids) == ids.water, "water fills to sea level");
	CHECK(layer_block(25, 10, 20, 40, ids) == 0, "air above sea");
	CHECK(floor_div(-1, 16) == -1 && floor_div(-16, 16) == -1 && floor_div(-17, 16) == -2 && floor_div(15, 16) == 0 && floor_div(16, 16) == 1, "floor_div");
	CHECK(floor_mod(-1, 16) == 15 && floor_mod(-16, 16) == 0 && floor_mod(17, 16) == 1, "floor_mod");
}

int main() {
	test_single_block();
	test_adjacent_blocks();
	test_slab();
	test_cross_chunk_culling();
	test_transparent();
	test_ao();
	test_rle();
	test_raycast();
	test_layers();
	if (failures) {
		std::printf("%d check(s) FAILED\n", failures);
		return 1;
	}
	std::printf("all voxel_core tests passed\n");
	return 0;
}
