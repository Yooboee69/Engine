// Standalone tests for extra_import.h (the file -> engine mesh pipeline). Not part of the engine build.
// build: g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I. -Itests_standalone tests_standalone/test_extra_import.cpp

#include "extra_import.h"
#include "test_util.h"

#include <cstring>

using namespace ExtraFormats;

static std::vector<uint8_t> bytes_of(const std::string &s) {
	return std::vector<uint8_t>(s.begin(), s.end());
}

static ImportedMesh load(FileKind k, const std::string &text, const ImportSettings &s) {
	const std::vector<uint8_t> d = bytes_of(text);
	return load_mesh(k, d.data(), d.size(), s);
}

// Right-hand geometric normal of triangle t (unnormalised).
static void geo_normal(const MeshData &m, size_t t, double n[3]) {
	const float *a = &m.positions[(size_t)m.indices[t * 3] * 3];
	const float *b = &m.positions[(size_t)m.indices[t * 3 + 1] * 3];
	const float *c = &m.positions[(size_t)m.indices[t * 3 + 2] * 3];
	const double ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
	const double vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
	n[0] = uy * vz - uz * vy;
	n[1] = uz * vx - ux * vz;
	n[2] = ux * vy - uy * vx;
}

// The engine draws clockwise triangles as front faces, so the right-hand normal must point AGAINST the stored normal.
static bool winding_is_engine_front(const MeshData &m) {
	for (size_t t = 0; t < m.triangle_count(); t++) {
		double n[3];
		geo_normal(m, t, n);
		const float *sn = &m.normals[(size_t)m.indices[t * 3] * 3];
		if (n[0] * sn[0] + n[1] * sn[1] + n[2] * sn[2] >= 0) {
			return false;
		}
	}
	return true;
}

static const char *TRI_STL = "solid t\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 2 0 0\nvertex 0 2 0\nendloop\nendfacet\nendsolid t\n";
static const char *FOLD_STL = "solid f\n"
							  "facet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\n"
							  "facet normal 0 1 0\nouter loop\nvertex 0 0 0\nvertex 0 0 1\nvertex 1 0 0\nendloop\nendfacet\n"
							  "endsolid f\n";

static void test_kinds() {
	CHECK(kind_from_extension("stl") == FileKind::STL);
	CHECK(kind_from_extension("STL") == FileKind::STL);
	CHECK(kind_from_extension("Ply") == FileKind::PLY);
	CHECK(kind_from_extension("vox") == FileKind::VOX);
	CHECK(kind_from_extension("VOX") == FileKind::VOX);
	CHECK(kind_from_extension("obj") == FileKind::UNKNOWN);
	CHECK(kind_from_extension("") == FileKind::UNKNOWN);
	CHECK(kind_from_extension("stlx") == FileKind::UNKNOWN);
}

static void test_stl_pipeline() {
	ImportSettings s;
	ImportedMesh r = load(FileKind::STL, TRI_STL, s);
	CHECK(r.ok && r.kind == FileKind::STL);
	CHECK(r.mesh.vertex_count() == 3 && r.mesh.triangle_count() == 1);
	CHECK(r.mesh.normals.size() == 9 && r.mesh.normals[2] == 1.0f);
	CHECK(winding_is_engine_front(r.mesh));
	// Index order was flipped: the second and third vertices swapped places.
	CHECK(r.mesh.indices == std::vector<uint32_t>({ 0, 2, 1 }));

	// Scale and Z-up.
	s.scale = 0.5f;
	s.z_up = true;
	r = load(FileKind::STL, TRI_STL, s);
	CHECK(r.ok);
	// (2,0,0) -> (1,0,0); (0,2,0) -> (0,0,-1) with Z-up; the normal (0,0,1) becomes (0,1,0).
	CHECK(r.mesh.positions[3] == 1.0f && r.mesh.positions[4] == 0.0f && r.mesh.positions[5] == 0.0f);
	CHECK(r.mesh.positions[6] == 0.0f && r.mesh.positions[7] == 0.0f && r.mesh.positions[8] == -1.0f);
	CHECK(r.mesh.normals[1] == 1.0f && r.mesh.normals[2] == 0.0f);
	CHECK(winding_is_engine_front(r.mesh));

	// Flat shading keeps three vertices per triangle; smooth shading welds and averages.
	s = ImportSettings();
	r = load(FileKind::STL, FOLD_STL, s);
	CHECK(r.ok && r.mesh.vertex_count() == 6 && r.mesh.normals[2] == 1.0f && r.mesh.normals[10] == 1.0f);
	CHECK(winding_is_engine_front(r.mesh));
	s.smooth_shading = true;
	r = load(FileKind::STL, FOLD_STL, s);
	CHECK(r.ok && r.mesh.vertex_count() == 4);
	bool found_average = false;
	for (size_t i = 0; i < r.mesh.vertex_count(); i++) {
		if (r.mesh.positions[i * 3] == 0.0f && r.mesh.positions[i * 3 + 1] == 0.0f && r.mesh.positions[i * 3 + 2] == 0.0f) {
			found_average = std::fabs(r.mesh.normals[i * 3 + 1] - std::sqrt(0.5)) < 1e-6 && std::fabs(r.mesh.normals[i * 3 + 2] - std::sqrt(0.5)) < 1e-6;
		}
	}
	CHECK(found_average);

	// Errors come back as text.
	r = load(FileKind::STL, "not an stl at all", ImportSettings());
	CHECK(!r.ok && !r.error.empty() && r.kind == FileKind::STL);
	r = load(FileKind::UNKNOWN, TRI_STL, ImportSettings());
	CHECK(!r.ok && r.error.find("not handled") != std::string::npos);
	for (float bad : { 0.0f, -1.0f, NAN, INFINITY }) {
		ImportSettings b;
		b.scale = bad;
		r = load(FileKind::STL, TRI_STL, b);
		CHECK(!r.ok && r.error.find("scale") != std::string::npos);
	}
	// A huge scale makes coordinates overflow to infinity, which is rejected rather than passed on.
	ImportSettings huge;
	huge.scale = 3.0e38f;
	r = load(FileKind::STL, TRI_STL, huge);
	CHECK(!r.ok && r.error.find("finite") != std::string::npos);
}

static void test_ply_pipeline() {
	const std::string head = "ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\n";
	const std::string tail = "element face 1\nproperty list uchar int vertex_indices\nend_header\n";
	// No normals: flat shading, so the vertices are not shared and normals exist.
	ImportedMesh r = load(FileKind::PLY, head + tail + "0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n", ImportSettings());
	CHECK(r.ok && r.mesh.normals.size() == 9 && r.mesh.normals[2] == 1.0f);
	CHECK(winding_is_engine_front(r.mesh));
	ImportSettings smooth;
	smooth.smooth_shading = true;
	r = load(FileKind::PLY, head + tail + "0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n", smooth);
	CHECK(r.ok && r.mesh.vertex_count() == 3 && r.mesh.normals[2] == 1.0f);
	CHECK(winding_is_engine_front(r.mesh));

	// File normals are kept as they are (and rotated with Z-up); colors pass through.
	const std::string with_n = "ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\nproperty float ny\nproperty float nz\nproperty uchar red\nproperty uchar green\nproperty uchar blue\n" + tail +
			"0 0 0 0 0 1 255 0 0\n1 0 0 0 0 1 0 255 0\n0 1 0 0 0 1 0 0 255\n3 0 1 2\n";
	ImportSettings z;
	z.z_up = true;
	r = load(FileKind::PLY, with_n, z);
	CHECK(r.ok && r.mesh.vertex_count() == 3);
	CHECK(r.mesh.normals[0] == 0.0f && r.mesh.normals[1] == 1.0f && r.mesh.normals[2] == 0.0f);
	CHECK(r.mesh.colors.size() == 12 && r.mesh.colors[0] == 1.0f && r.mesh.colors[5] == 1.0f && r.mesh.colors[10] == 1.0f);
	CHECK(r.mesh.indices == std::vector<uint32_t>({ 0, 2, 1 }));
	// With file normals present, smooth shading does not replace them.
	r = load(FileKind::PLY, with_n, smooth);
	CHECK(r.ok && r.mesh.normals[2] == 1.0f && r.mesh.vertex_count() == 3);

	r = load(FileKind::PLY, "garbage", ImportSettings());
	CHECK(!r.ok && r.kind == FileKind::PLY);
}

static void put32(std::vector<uint8_t> &b, int32_t v) {
	for (int i = 0; i < 4; i++) {
		b.push_back((uint8_t)(((uint32_t)v >> (i * 8)) & 0xFF));
	}
}
static std::vector<uint8_t> chunk(const char *id, const std::vector<uint8_t> &c) {
	std::vector<uint8_t> b(id, id + 4);
	put32(b, (int32_t)c.size());
	put32(b, 0);
	b.insert(b.end(), c.begin(), c.end());
	return b;
}

static void test_vox_pipeline() {
	// A 3 x 3 x 5 model with a column of two voxels at (1,1,0) and (1,1,1): centred at the origin in file space.
	std::vector<uint8_t> kids;
	std::vector<uint8_t> sz;
	put32(sz, 3);
	put32(sz, 3);
	put32(sz, 5);
	auto a = chunk("SIZE", sz);
	kids.insert(kids.end(), a.begin(), a.end());
	std::vector<uint8_t> xyzi;
	put32(xyzi, 2);
	for (uint8_t v : { (uint8_t)1, (uint8_t)1, (uint8_t)0, (uint8_t)5, (uint8_t)1, (uint8_t)1, (uint8_t)1, (uint8_t)5 }) {
		xyzi.push_back(v);
	}
	auto b = chunk("XYZI", xyzi);
	kids.insert(kids.end(), b.begin(), b.end());
	std::vector<uint8_t> file = { 'V', 'O', 'X', ' ' };
	put32(file, 150);
	file.insert(file.end(), { 'M', 'A', 'I', 'N' });
	put32(file, 0);
	put32(file, (int32_t)kids.size());
	file.insert(file.end(), kids.begin(), kids.end());

	ImportSettings s;
	s.scale = 0.1f;
	ImportedMesh r = load_mesh(FileKind::VOX, file.data(), file.size(), s);
	CHECK(r.ok && r.kind == FileKind::VOX);
	CHECK(r.mesh.triangle_count() == 2 * 10); // two stacked cubes share one face pair
	CHECK(winding_is_engine_front(r.mesh));
	float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
	for (size_t i = 0; i < r.mesh.vertex_count(); i++) {
		for (int k = 0; k < 3; k++) {
			lo[k] = std::min(lo[k], r.mesh.positions[i * 3 + k]);
			hi[k] = std::max(hi[k], r.mesh.positions[i * 3 + k]);
		}
	}
	// Ground origin: stands on y = 0, 2 voxels * 0.1 tall, one voxel wide and deep, centred.
	CHECK_NEAR(lo[1], 0.0, 1e-6);
	CHECK_NEAR(hi[1], 0.2, 1e-6);
	CHECK_NEAR(lo[0], -0.05, 1e-6);
	CHECK_NEAR(hi[0], 0.05, 1e-6);
	CHECK_NEAR(lo[2], -0.05, 1e-6);
	CHECK_NEAR(hi[2], 0.05, 1e-6);

	// Without ground origin the file-space position is kept: voxel (1,1,0) -> centred cell (0,0,-2): file z -2..-1 -> y -0.2..0.
	s.ground_origin = false;
	r = load_mesh(FileKind::VOX, file.data(), file.size(), s);
	CHECK(r.ok);
	float ymin = 1e9f, ymax = -1e9f;
	for (size_t i = 0; i < r.mesh.vertex_count(); i++) {
		ymin = std::min(ymin, r.mesh.positions[i * 3 + 1]);
		ymax = std::max(ymax, r.mesh.positions[i * 3 + 1]);
	}
	CHECK_NEAR(ymin, -0.2, 1e-6);
	CHECK_NEAR(ymax, 0.0, 1e-6);
	// The z_up setting does not matter for voxel files (they are always Z-up).
	s.z_up = false;
	ImportedMesh r2 = load_mesh(FileKind::VOX, file.data(), file.size(), s);
	CHECK(r2.ok && r2.mesh.positions == r.mesh.positions);

	std::vector<uint8_t> bad = file;
	bad[0] = 'X';
	r = load_mesh(FileKind::VOX, bad.data(), bad.size(), ImportSettings());
	CHECK(!r.ok && r.error.find("not a MagicaVoxel") != std::string::npos);
	// A scene with more voxels than the importer will build is refused with the reason.
	std::vector<uint8_t> empty_model;
	std::vector<uint8_t> k2;
	auto sz2 = chunk("SIZE", sz);
	k2.insert(k2.end(), sz2.begin(), sz2.end());
	std::vector<uint8_t> none;
	put32(none, 0);
	auto x2 = chunk("XYZI", none);
	k2.insert(k2.end(), x2.begin(), x2.end());
	std::vector<uint8_t> f2 = { 'V', 'O', 'X', ' ' };
	put32(f2, 150);
	f2.insert(f2.end(), { 'M', 'A', 'I', 'N' });
	put32(f2, 0);
	put32(f2, (int32_t)k2.size());
	f2.insert(f2.end(), k2.begin(), k2.end());
	r = load_mesh(FileKind::VOX, f2.data(), f2.size(), ImportSettings());
	CHECK(!r.ok && r.error.find("no voxels") != std::string::npos);
}

int main() {
	test_kinds();
	test_stl_pipeline();
	test_ply_pipeline();
	test_vox_pipeline();
	return finish("test_extra_import");
}
