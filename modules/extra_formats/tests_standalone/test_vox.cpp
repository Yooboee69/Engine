// Standalone tests for vox_parser.h and vox_mesher.h. Not part of the engine build.
// build: g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I. -Itests_standalone tests_standalone/test_vox.cpp

#include "mesh_data.h"
#include "test_util.h"
#include "vox_mesher.h"
#include "vox_parser.h"

#include <cstring>
#include <set>
#include <tuple>

using namespace ExtraFormats;

// ---- independent writer ---------------------------------------------------------------------------

typedef std::vector<uint8_t> Bytes;

static void w32(Bytes &b, int32_t v) {
	const uint32_t u = (uint32_t)v;
	for (int i = 0; i < 4; i++) {
		b.push_back((uint8_t)((u >> (i * 8)) & 0xFF));
	}
}
static void wstr(Bytes &b, const std::string &s) {
	w32(b, (int32_t)s.size());
	b.insert(b.end(), s.begin(), s.end());
}
static void wdict(Bytes &b, const std::vector<std::pair<std::string, std::string>> &d) {
	w32(b, (int32_t)d.size());
	for (const auto &kv : d) {
		wstr(b, kv.first);
		wstr(b, kv.second);
	}
}
static Bytes chunk(const char *id, const Bytes &content) {
	Bytes b(id, id + 4);
	w32(b, (int32_t)content.size());
	w32(b, 0);
	b.insert(b.end(), content.begin(), content.end());
	return b;
}
static void append(Bytes &a, const Bytes &b) {
	a.insert(a.end(), b.begin(), b.end());
}

struct V {
	int x, y, z, i;
};

static Bytes size_chunk(int sx, int sy, int sz) {
	Bytes c;
	w32(c, sx);
	w32(c, sy);
	w32(c, sz);
	return chunk("SIZE", c);
}
static Bytes xyzi_chunk(const std::vector<V> &voxels) {
	Bytes c;
	w32(c, (int32_t)voxels.size());
	for (const V &v : voxels) {
		c.push_back((uint8_t)v.x);
		c.push_back((uint8_t)v.y);
		c.push_back((uint8_t)v.z);
		c.push_back((uint8_t)v.i);
	}
	return chunk("XYZI", c);
}
static Bytes rgba_chunk() {
	Bytes c;
	for (int k = 0; k < 256; k++) { // file entry k: R = k, G = 255 - k, B = 7, A = 255
		c.push_back((uint8_t)k);
		c.push_back((uint8_t)(255 - k));
		c.push_back(7);
		c.push_back(255);
	}
	return chunk("RGBA", c);
}
static Bytes ntrn(int id, int child, const std::string &t, const std::string &r, bool hidden = false) {
	Bytes c;
	w32(c, id);
	std::vector<std::pair<std::string, std::string>> attrs;
	if (hidden) {
		attrs.push_back({ "_hidden", "1" });
	}
	wdict(c, attrs);
	w32(c, child);
	w32(c, -1);
	w32(c, 0);
	w32(c, 1);
	std::vector<std::pair<std::string, std::string>> frame;
	if (!t.empty()) {
		frame.push_back({ "_t", t });
	}
	if (!r.empty()) {
		frame.push_back({ "_r", r });
	}
	wdict(c, frame);
	return chunk("nTRN", c);
}
static Bytes ngrp(int id, const std::vector<int> &children) {
	Bytes c;
	w32(c, id);
	wdict(c, {});
	w32(c, (int32_t)children.size());
	for (int ch : children) {
		w32(c, ch);
	}
	return chunk("nGRP", c);
}
static Bytes nshp(int id, const std::vector<int> &models) {
	Bytes c;
	w32(c, id);
	wdict(c, {});
	w32(c, (int32_t)models.size());
	for (int m : models) {
		w32(c, m);
		wdict(c, {});
	}
	return chunk("nSHP", c);
}
static Bytes vox_file(const Bytes &children, int version = 150) {
	Bytes b = { 'V', 'O', 'X', ' ' };
	w32(b, version);
	b.insert(b.end(), { 'M', 'A', 'I', 'N' });
	w32(b, 0);
	w32(b, (int32_t)children.size());
	append(b, children);
	return b;
}

static double signed_volume(const MeshData &m) {
	double vol = 0;
	for (size_t t = 0; t < m.triangle_count(); t++) {
		const float *a = &m.positions[(size_t)m.indices[t * 3] * 3];
		const float *b = &m.positions[(size_t)m.indices[t * 3 + 1] * 3];
		const float *c = &m.positions[(size_t)m.indices[t * 3 + 2] * 3];
		vol += (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6.0;
	}
	return vol;
}

// Every triangle's right-hand normal must equal the normal stored at its vertices.
static bool normals_match_winding(const MeshData &m) {
	for (size_t t = 0; t < m.triangle_count(); t++) {
		const uint32_t ia = m.indices[t * 3], ib = m.indices[t * 3 + 1], ic = m.indices[t * 3 + 2];
		const float *a = &m.positions[(size_t)ia * 3];
		const float *b = &m.positions[(size_t)ib * 3];
		const float *c = &m.positions[(size_t)ic * 3];
		const double ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
		const double vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
		const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
		const float *n = &m.normals[(size_t)ia * 3];
		if (nx * n[0] + ny * n[1] + nz * n[2] <= 0.5) {
			return false;
		}
	}
	return true;
}

static void bounds(const MeshData &m, float lo[3], float hi[3]) {
	for (int k = 0; k < 3; k++) {
		lo[k] = 1e30f;
		hi[k] = -1e30f;
	}
	for (size_t i = 0; i + 2 < m.positions.size(); i += 3) {
		for (int k = 0; k < 3; k++) {
			lo[k] = std::min(lo[k], m.positions[i + k]);
			hi[k] = std::max(hi[k], m.positions[i + k]);
		}
	}
}

static bool has_warning(const std::vector<std::string> &w, const char *needle) {
	for (const std::string &s : w) {
		if (s.find(needle) != std::string::npos) {
			return true;
		}
	}
	return false;
}

static VoxMeshResult mesh_of(const Bytes &file, const VoxMeshOptions &o = VoxMeshOptions()) {
	VoxResult p = parse_vox(file.data(), file.size());
	if (!p.ok) {
		VoxMeshResult r;
		r.error = "parse: " + p.error;
		return r;
	}
	return build_vox_mesh(p.file, o);
}

// ---- tests ---------------------------------------------------------------------------------------

static void test_rotation_byte() {
	int32_t m[3][3];
	CHECK(decode_vox_rotation(4, m));
	CHECK(m[0][0] == 1 && m[1][1] == 1 && m[2][2] == 1 && m[0][1] == 0 && m[1][0] == 0 && m[0][2] == 0 && m[2][0] == 0 && m[1][2] == 0 && m[2][1] == 0);
	// 90 degrees about Z: row0 = (0,-1,0), row1 = (1,0,0), row2 = (0,0,1).
	CHECK(decode_vox_rotation(1 | (0 << 2) | 16, m));
	CHECK(m[0][1] == -1 && m[1][0] == 1 && m[2][2] == 1 && m[0][0] == 0 && m[1][1] == 0);
	// All signs negative on the identity.
	CHECK(decode_vox_rotation(4 | 16 | 32 | 64, m));
	CHECK(m[0][0] == -1 && m[1][1] == -1 && m[2][2] == -1);
	// Rows (0,0,1), (1,0,0), (0,1,0): i0 = 2, i1 = 0, third gets 1.
	CHECK(decode_vox_rotation(2 | (0 << 2), m));
	CHECK(m[0][2] == 1 && m[1][0] == 1 && m[2][1] == 1);
	// Only the second row negative.
	CHECK(decode_vox_rotation(4 | 32, m));
	CHECK(m[0][0] == 1 && m[1][1] == -1 && m[2][2] == 1);
	// Only the third row negative.
	CHECK(decode_vox_rotation(4 | 64, m));
	CHECK(m[0][0] == 1 && m[1][1] == 1 && m[2][2] == -1);
	// Invalid: same column twice, column 3, high bit.
	CHECK(!decode_vox_rotation(0, m));
	CHECK(!decode_vox_rotation(3, m));
	CHECK(!decode_vox_rotation(3 << 2 | 0, m));
	CHECK(!decode_vox_rotation(4 | 128, m));
	CHECK(!decode_vox_rotation(1 | (1 << 2), m));
	// Every valid byte gives a signed permutation matrix (one +-1 per row and column).
	int valid = 0;
	for (int b = 0; b < 256; b++) {
		if (decode_vox_rotation((uint8_t)b, m)) {
			valid++;
			for (int i = 0; i < 3; i++) {
				int rs = 0, cs = 0;
				for (int j = 0; j < 3; j++) {
					rs += std::abs(m[i][j]);
					cs += std::abs(m[j][i]);
				}
				CHECK(rs == 1 && cs == 1);
			}
		}
	}
	CHECK(valid == 6 * 8);
}

static void test_parse_basic() {
	Bytes kids;
	append(kids, size_chunk(4, 5, 6));
	append(kids, xyzi_chunk({ { 0, 0, 0, 1 }, { 3, 4, 5, 255 }, { 1, 2, 3, 2 } }));
	append(kids, rgba_chunk());
	Bytes file = vox_file(kids);
	VoxResult r = parse_vox(file.data(), file.size());
	CHECK(r.ok);
	CHECK(r.file.version == 150);
	CHECK(r.file.models.size() == 1);
	const VoxModel &m = r.file.models[0];
	CHECK(m.sx == 4 && m.sy == 5 && m.sz == 6);
	CHECK(m.voxels.size() == 3);
	CHECK(m.voxels[1].x == 3 && m.voxels[1].y == 4 && m.voxels[1].z == 5 && m.voxels[1].i == 255);
	CHECK(r.file.has_palette);
	// File entry k belongs to voxel index k + 1: index 1 = entry 0 (R=0, G=255), index 2 = entry 1.
	CHECK((r.file.palette[1] & 0xFF) == 0 && ((r.file.palette[1] >> 8) & 0xFF) == 255);
	CHECK((r.file.palette[2] & 0xFF) == 1 && ((r.file.palette[2] >> 8) & 0xFF) == 254);
	CHECK((r.file.palette[255] & 0xFF) == 254);
	CHECK((r.file.palette[0] & 0xFF) == 255); // entry 255 wraps to index 0
	CHECK(((r.file.palette[1] >> 16) & 0xFF) == 7 && ((r.file.palette[1] >> 24) & 0xFF) == 255);
	CHECK(r.file.warnings.empty());
	CHECK(r.file.nodes.empty());

	// Without a palette: gray ramp, flag unset.
	Bytes nopal;
	append(nopal, size_chunk(2, 2, 2));
	append(nopal, xyzi_chunk({ { 0, 0, 0, 10 } }));
	file = vox_file(nopal);
	r = parse_vox(file.data(), file.size());
	CHECK(r.ok && !r.file.has_palette);
	CHECK(r.file.palette[10] == 0xFF0A0A0Au);
	CHECK(r.file.palette[0] == 0xFF000000u);

	// Old version note; unknown chunks (with children) are skipped.
	Bytes odd;
	append(odd, chunk("PACK", [] { Bytes c; w32(c, 1); return c; }()));
	append(odd, size_chunk(2, 2, 2));
	{
		Bytes junk = chunk("JUNK", Bytes{ 1, 2, 3, 4, 5 });
		// give JUNK a children block of 8 bytes
		junk[8] = 8;
		for (int i = 0; i < 8; i++) {
			junk.push_back(0xEE);
		}
		append(odd, junk);
	}
	append(odd, xyzi_chunk({ { 1, 1, 1, 3 } }));
	file = vox_file(odd, 100);
	r = parse_vox(file.data(), file.size());
	CHECK(r.ok && r.file.models.size() == 1 && r.file.models[0].voxels.size() == 1);
	CHECK(has_warning(r.file.warnings, "old MagicaVoxel file (version 100)"));

	// Two models; voxels outside the model or with index 0 are dropped with a count.
	Bytes two;
	append(two, size_chunk(2, 2, 2));
	append(two, xyzi_chunk({ { 0, 0, 0, 1 }, { 2, 0, 0, 1 }, { 0, 2, 0, 1 }, { 0, 0, 2, 1 }, { 1, 1, 1, 0 } }));
	append(two, size_chunk(3, 3, 3));
	append(two, xyzi_chunk({ { 2, 2, 2, 5 } }));
	file = vox_file(two);
	r = parse_vox(file.data(), file.size());
	CHECK(r.ok && r.file.models.size() == 2);
	CHECK(r.file.models[0].voxels.size() == 1);
	CHECK(r.file.models[1].voxels.size() == 1);
	CHECK(has_warning(r.file.warnings, "4 voxel(s)"));

	// MAIN children size 0 (some writers): the rest of the file is read.
	Bytes zero_children = vox_file(nopal);
	zero_children[16] = zero_children[17] = zero_children[18] = zero_children[19] = 0;
	r = parse_vox(zero_children.data(), zero_children.size());
	CHECK(r.ok && r.file.models.size() == 1 && r.file.warnings.empty());
	// MAIN children size too big: warned, what is there is read.
	Bytes too_big = vox_file(nopal);
	too_big[16] = 0xFF;
	r = parse_vox(too_big.data(), too_big.size());
	CHECK(r.ok && has_warning(r.file.warnings, "cut short"));
}

static void test_parse_errors() {
	auto fails = [](const Bytes &b, const char *needle) {
		VoxResult r = parse_vox(b.data(), b.size());
		const bool good = !r.ok && r.error.find(needle) != std::string::npos;
		if (!good) {
			std::printf("  (got ok=%d error=[%s], wanted [%s])\n", (int)r.ok, r.error.c_str(), needle);
		}
		return good;
	};
	Bytes good_kids;
	append(good_kids, size_chunk(2, 2, 2));
	append(good_kids, xyzi_chunk({ { 0, 0, 0, 1 } }));
	CHECK(parse_vox(vox_file(good_kids).data(), vox_file(good_kids).size()).ok);

	CHECK(fails(Bytes(), "not a MagicaVoxel"));
	CHECK(fails(Bytes{ 'V', 'O', 'X', ' ' }, "not a MagicaVoxel"));
	CHECK(fails(Bytes{ 'V', 'O', 'X', '!', 150, 0, 0, 0 }, "not a MagicaVoxel"));
	{
		Bytes b = vox_file(good_kids);
		b[8] = 'X';
		CHECK(fails(b, "MAIN chunk is missing"));
		Bytes short_file(b.begin(), b.begin() + 12);
		CHECK(fails(short_file, "MAIN chunk is missing"));
		b = vox_file(good_kids);
		b[15] = 0x80; // negative content size
		CHECK(fails(b, "MAIN chunk header"));
		b = vox_file(good_kids);
		b[12] = 0xFF; // content size larger than the file
		CHECK(fails(b, "MAIN chunk header"));
		b = vox_file(good_kids);
		b[19] = 0x80; // negative children size
		CHECK(fails(b, "MAIN chunk header"));
	}
	{
		Bytes k;
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		CHECK(fails(vox_file(k), "before any SIZE"));
	}
	{
		Bytes k;
		append(k, size_chunk(2, 2, 2));
		CHECK(fails(vox_file(k), "no voxel models"));
	}
	{
		Bytes k;
		append(k, size_chunk(0, 2, 2));
		CHECK(fails(vox_file(k), "invalid size"));
		k.clear();
		append(k, size_chunk(2, -1, 2));
		CHECK(fails(vox_file(k), "invalid size"));
		k.clear();
		append(k, size_chunk(2, 2, 4097));
		CHECK(fails(vox_file(k), "invalid size"));
		k.clear();
		append(k, size_chunk(4096, 4096, 4096));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		CHECK(parse_vox(vox_file(k).data(), vox_file(k).size()).ok);
		k.clear();
		append(k, chunk("SIZE", Bytes(8, 0)));
		CHECK(fails(vox_file(k), "SIZE chunk is too small"));
	}
	{
		Bytes k;
		append(k, size_chunk(2, 2, 2));
		append(k, chunk("XYZI", Bytes(2, 0)));
		CHECK(fails(vox_file(k), "XYZI chunk is too small"));
		k.clear();
		append(k, size_chunk(2, 2, 2));
		Bytes c;
		w32(c, 5);
		c.insert(c.end(), 8, 0);
		append(k, chunk("XYZI", c));
		CHECK(fails(vox_file(k), "more voxels than it holds"));
		k.clear();
		append(k, size_chunk(2, 2, 2));
		Bytes neg;
		w32(neg, -1);
		append(k, chunk("XYZI", neg));
		CHECK(fails(vox_file(k), "more voxels than it holds"));
		k.clear();
		append(k, chunk("RGBA", Bytes(1000, 0)));
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		CHECK(fails(vox_file(k), "RGBA chunk is too small"));
	}
	{
		VoxLimits lim;
		lim.max_models = 1;
		Bytes k;
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		Bytes f = vox_file(k);
		VoxResult r = parse_vox(f.data(), f.size(), lim);
		CHECK(!r.ok && r.error.find("more models than the limit of 1") != std::string::npos);
		lim.max_models = 2;
		CHECK(parse_vox(f.data(), f.size(), lim).ok);

		lim = VoxLimits();
		lim.max_nodes = 1;
		Bytes g;
		append(g, size_chunk(2, 2, 2));
		append(g, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(g, ntrn(0, 1, "", ""));
		append(g, nshp(1, { 0 }));
		f = vox_file(g);
		r = parse_vox(f.data(), f.size(), lim);
		CHECK(!r.ok && r.error.find("more nodes than the limit of 1") != std::string::npos);
		lim.max_nodes = 2;
		CHECK(parse_vox(f.data(), f.size(), lim).ok);

		lim = VoxLimits();
		lim.max_model_dim = 2;
		f = vox_file(good_kids);
		CHECK(parse_vox(f.data(), f.size(), lim).ok);
		lim.max_model_dim = 1;
		CHECK(!parse_vox(f.data(), f.size(), lim).ok);
	}
	// A chunk that claims more bytes than the file has stops reading with a note; models read so far are kept.
	{
		Bytes k;
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		Bytes bad = chunk("NOTE", Bytes(4, 0));
		bad[4] = 0xFF;
		bad[5] = 0xFF;
		append(k, bad);
		Bytes f = vox_file(k);
		VoxResult r = parse_vox(f.data(), f.size());
		CHECK(r.ok && r.file.models.size() == 1 && has_warning(r.file.warnings, "damaged"));
		Bytes neg = chunk("NOTE", Bytes(4, 0));
		neg[7] = 0x80;
		Bytes k2;
		append(k2, size_chunk(2, 2, 2));
		append(k2, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(k2, neg);
		f = vox_file(k2);
		r = parse_vox(f.data(), f.size());
		CHECK(r.ok && has_warning(r.file.warnings, "damaged"));
		// A chunk whose children block is longer than the file also stops reading.
		Bytes k3;
		append(k3, size_chunk(2, 2, 2));
		append(k3, xyzi_chunk({ { 0, 0, 0, 1 } }));
		Bytes junk = chunk("JUNK", Bytes());
		junk[8] = 0xFF;
		junk[9] = 0xFF;
		append(k3, junk);
		append(k3, ntrn(0, 1, "", ""));
		f = vox_file(k3);
		r = parse_vox(f.data(), f.size());
		CHECK(r.ok && r.file.nodes.empty());
	}
}

static void test_scene_nodes_parse() {
	Bytes k;
	append(k, size_chunk(2, 2, 2));
	append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
	append(k, ntrn(0, 1, "", ""));
	append(k, ngrp(1, { 2, 4 }));
	append(k, ntrn(2, 3, "10 -20 30", "17"));
	append(k, nshp(3, { 0 }));
	append(k, ntrn(4, 3, "", "", true));
	Bytes f = vox_file(k);
	VoxResult r = parse_vox(f.data(), f.size());
	CHECK(r.ok && r.file.nodes.size() == 5);
	CHECK(r.file.nodes[0].kind == VoxNode::TRANSFORM && r.file.nodes[0].child == 1);
	CHECK(r.file.nodes[0].rotation == 4 && r.file.nodes[0].translation[0] == 0);
	CHECK(r.file.nodes[1].kind == VoxNode::GROUP && r.file.nodes[1].children.size() == 2 && r.file.nodes[1].children[1] == 4);
	CHECK(r.file.nodes[2].translation[0] == 10 && r.file.nodes[2].translation[1] == -20 && r.file.nodes[2].translation[2] == 30);
	CHECK(r.file.nodes[2].rotation == 17 && !r.file.nodes[2].hidden);
	CHECK(r.file.nodes[3].kind == VoxNode::SHAPE && r.file.nodes[3].models.size() == 1 && r.file.nodes[3].models[0] == 0);
	CHECK(r.file.nodes[4].hidden);
	CHECK(r.file.warnings.empty());

	// Duplicate id keeps the first node.
	Bytes d;
	append(d, size_chunk(2, 2, 2));
	append(d, xyzi_chunk({ { 0, 0, 0, 1 } }));
	append(d, ntrn(0, 1, "5 0 0", ""));
	append(d, ntrn(0, 1, "9 0 0", ""));
	f = vox_file(d);
	r = parse_vox(f.data(), f.size());
	CHECK(r.ok && r.file.nodes.size() == 1 && r.file.nodes[0].translation[0] == 5);
	CHECK(has_warning(r.file.warnings, "Two scene nodes have the id 0"));

	// Bad translation text, bad rotation text, rotation out of byte range: node skipped with a note.
	for (const char *bad_t : { "1 2", "1 2 x", "1 2 3 4", "99999999 0 0", "" }) {
		Bytes b;
		append(b, size_chunk(2, 2, 2));
		append(b, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(b, ntrn(0, 1, bad_t, ""));
		f = vox_file(b);
		r = parse_vox(f.data(), f.size());
		if (std::string(bad_t).empty()) {
			CHECK(r.ok && r.file.nodes.size() == 1);
		} else {
			CHECK(r.ok && r.file.nodes.empty() && has_warning(r.file.warnings, "damaged"));
		}
	}
	for (const char *bad_r : { "x", "256", "-1", "1.5" }) {
		Bytes b;
		append(b, size_chunk(2, 2, 2));
		append(b, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(b, ntrn(0, 1, "", bad_r));
		f = vox_file(b);
		r = parse_vox(f.data(), f.size());
		CHECK(r.ok && r.file.nodes.empty() && has_warning(r.file.warnings, "damaged"));
	}
	// Truncated node bodies.
	for (const char *tag : { "nTRN", "nGRP", "nSHP" }) {
		for (size_t cut = 0; cut < 40; cut += 3) {
			Bytes whole = std::string(tag) == "nTRN" ? ntrn(0, 1, "1 2 3", "4") : (std::string(tag) == "nGRP" ? ngrp(0, { 1, 2 }) : nshp(0, { 0 }));
			Bytes body(whole.begin() + 12, whole.end());
			if (cut >= body.size()) {
				continue;
			}
			body.resize(cut);
			Bytes b;
			append(b, size_chunk(2, 2, 2));
			append(b, xyzi_chunk({ { 0, 0, 0, 1 } }));
			append(b, chunk(tag, body));
			f = vox_file(b);
			r = parse_vox(f.data(), f.size());
			CHECK(r.ok && r.file.nodes.empty() && has_warning(r.file.warnings, "damaged"));
		}
	}
	// nTRN with zero frames, nGRP with a negative or huge child count.
	{
		Bytes c;
		w32(c, 0);
		wdict(c, {});
		w32(c, 1);
		w32(c, -1);
		w32(c, 0);
		w32(c, 0);
		Bytes b;
		append(b, size_chunk(2, 2, 2));
		append(b, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(b, chunk("nTRN", c));
		f = vox_file(b);
		r = parse_vox(f.data(), f.size());
		CHECK(r.ok && r.file.nodes.empty());
		for (int32_t cnt : { -1, 1000000 }) {
			Bytes g;
			w32(g, 0);
			wdict(g, {});
			w32(g, cnt);
			Bytes b2;
			append(b2, size_chunk(2, 2, 2));
			append(b2, xyzi_chunk({ { 0, 0, 0, 1 } }));
			append(b2, chunk("nGRP", g));
			f = vox_file(b2);
			r = parse_vox(f.data(), f.size());
			CHECK(r.ok && r.file.nodes.empty());
			Bytes s;
			w32(s, 0);
			wdict(s, {});
			w32(s, cnt);
			Bytes b3;
			append(b3, size_chunk(2, 2, 2));
			append(b3, xyzi_chunk({ { 0, 0, 0, 1 } }));
			append(b3, chunk("nSHP", s));
			f = vox_file(b3);
			r = parse_vox(f.data(), f.size());
			CHECK(r.ok && r.file.nodes.empty());
		}
		// A dictionary that announces more pairs than the chunk holds.
		Bytes dd;
		w32(dd, 0);
		w32(dd, 1000);
		Bytes b4;
		append(b4, size_chunk(2, 2, 2));
		append(b4, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(b4, chunk("nGRP", dd));
		f = vox_file(b4);
		r = parse_vox(f.data(), f.size());
		CHECK(r.ok && r.file.nodes.empty());
		// A string whose length runs past the chunk.
		Bytes ss;
		w32(ss, 0);
		w32(ss, 1);
		w32(ss, 1000);
		ss.insert(ss.end(), 8, 'a');
		Bytes b5;
		append(b5, size_chunk(2, 2, 2));
		append(b5, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(b5, chunk("nGRP", ss));
		f = vox_file(b5);
		r = parse_vox(f.data(), f.size());
		CHECK(r.ok && r.file.nodes.empty());
		Bytes neg_str;
		w32(neg_str, 0);
		w32(neg_str, 1);
		w32(neg_str, -5);
		neg_str.insert(neg_str.end(), 16, 'a');
		Bytes b6;
		append(b6, size_chunk(2, 2, 2));
		append(b6, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(b6, chunk("nGRP", neg_str));
		f = vox_file(b6);
		r = parse_vox(f.data(), f.size());
		CHECK(r.ok && r.file.nodes.empty());
	}
}

static MeshData single_voxel_mesh() {
	Bytes k;
	append(k, size_chunk(1, 1, 1));
	append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
	VoxMeshResult r = mesh_of(vox_file(k));
	return r.mesh;
}

static void test_mesher() {
	// One voxel: 6 quads, 24 vertices, 12 triangles, outward winding, volume 1.
	{
		Bytes k;
		append(k, size_chunk(1, 1, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(k, rgba_chunk());
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 1);
		CHECK(r.mesh.vertex_count() == 24 && r.mesh.triangle_count() == 12);
		CHECK(r.mesh.normals.size() == 72 && r.mesh.colors.size() == 96);
		CHECK_NEAR(signed_volume(r.mesh), 1.0, 1e-6);
		CHECK(normals_match_winding(r.mesh));
		std::string err;
		CHECK(validate_mesh(r.mesh, err));
		// Color of index 1 = file entry 0 = (R 0, G 255, B 7).
		CHECK_NEAR(r.mesh.colors[0], 0.0, 1e-6);
		CHECK_NEAR(r.mesh.colors[1], 1.0, 1e-6);
		CHECK_NEAR(r.mesh.colors[2], 7.0 / 255.0, 1e-6);
		CHECK_NEAR(r.mesh.colors[3], 1.0, 1e-6);
		float lo[3], hi[3];
		bounds(r.mesh, lo, hi);
		// size 1: centre offset 0 -> cell (0,0,0) spans 0..1.
		CHECK(lo[0] == 0.0f && hi[0] == 1.0f && lo[1] == 0.0f && hi[2] == 1.0f);
		// Each of the six normals appears on exactly four vertices.
		int count[6] = { 0, 0, 0, 0, 0, 0 };
		for (size_t i = 0; i < r.mesh.vertex_count(); i++) {
			const float *n = &r.mesh.normals[i * 3];
			if (n[0] == 1) count[0]++;
			if (n[0] == -1) count[1]++;
			if (n[1] == 1) count[2]++;
			if (n[1] == -1) count[3]++;
			if (n[2] == 1) count[4]++;
			if (n[2] == -1) count[5]++;
		}
		for (int c = 0; c < 6; c++) {
			CHECK(count[c] == 4);
		}
	}
	// Two touching voxels: the shared faces are not emitted (10 faces); volume 2.
	{
		Bytes k;
		append(k, size_chunk(2, 1, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 }, { 1, 0, 0, 2 } }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.mesh.triangle_count() == 20 && r.mesh.vertex_count() == 40);
		CHECK_NEAR(signed_volume(r.mesh), 2.0, 1e-6);
		CHECK(normals_match_winding(r.mesh));
	}
	// Each axis direction culls: voxels touching along y and z.
	{
		Bytes k;
		append(k, size_chunk(1, 2, 2));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 }, { 0, 1, 0, 1 }, { 0, 0, 1, 1 } }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.mesh.triangle_count() == 2 * (18 - 4));
		CHECK_NEAR(signed_volume(r.mesh), 3.0, 1e-6);
		CHECK(normals_match_winding(r.mesh));
	}
	// 2x2x2 solid cube: 24 faces, volume 8. Hollow shell of a 3x3x3 cube keeps inner faces.
	{
		std::vector<V> vs;
		for (int x = 0; x < 2; x++) for (int y = 0; y < 2; y++) for (int z = 0; z < 2; z++) vs.push_back({ x, y, z, 1 });
		Bytes k;
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk(vs));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.mesh.triangle_count() == 48);
		CHECK_NEAR(signed_volume(r.mesh), 8.0, 1e-5);
		vs.clear();
		for (int x = 0; x < 3; x++) for (int y = 0; y < 3; y++) for (int z = 0; z < 3; z++) if (!(x == 1 && y == 1 && z == 1)) vs.push_back({ x, y, z, 1 });
		Bytes k2;
		append(k2, size_chunk(3, 3, 3));
		append(k2, xyzi_chunk(vs));
		r = mesh_of(vox_file(k2));
		CHECK(r.ok && r.mesh.triangle_count() == 2 * (54 + 6));
		CHECK_NEAR(signed_volume(r.mesh), 26.0, 1e-4);
		CHECK(normals_match_winding(r.mesh));
	}
	// Diagonal voxels do not touch faces.
	{
		Bytes k;
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 }, { 1, 1, 1, 1 } }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.mesh.triangle_count() == 24);
	}
	// Centring on the model's centre: size 4 -> cell x = 0 sits at -2 (spans -2..-1); size 3 -> -1.
	{
		Bytes k;
		append(k, size_chunk(4, 3, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		VoxMeshResult r = mesh_of(vox_file(k));
		float lo[3], hi[3];
		bounds(r.mesh, lo, hi);
		CHECK(lo[0] == -2.0f && hi[0] == -1.0f);
		CHECK(lo[1] == -1.0f && hi[1] == 0.0f);
		CHECK(lo[2] == 0.0f && hi[2] == 1.0f);
	}
	// Deterministic output: the same file gives identical arrays.
	{
		std::vector<V> vs;
		for (int i = 0; i < 40; i++) vs.push_back({ (i * 7) % 10, (i * 3) % 10, (i * 5) % 10, 1 + i % 3 });
		Bytes k;
		append(k, size_chunk(10, 10, 10));
		append(k, xyzi_chunk(vs));
		VoxMeshResult a = mesh_of(vox_file(k)), b = mesh_of(vox_file(k));
		CHECK(a.ok && a.mesh.positions == b.mesh.positions && a.mesh.indices == b.mesh.indices && a.mesh.colors == b.mesh.colors);
	}
	// Palette without RGBA: gray ramp color of index 10 is 10/255.
	{
		Bytes k;
		append(k, size_chunk(1, 1, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 10 } }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK_NEAR(r.mesh.colors[0], 10.0 / 255.0, 1e-6);
		CHECK_NEAR(r.mesh.colors[1], 10.0 / 255.0, 1e-6);
		CHECK_NEAR(r.mesh.colors[2], 10.0 / 255.0, 1e-6);
	}
	// Limit on the voxel count.
	{
		std::vector<V> vs;
		for (int i = 0; i < 10; i++) vs.push_back({ i, 0, 0, 1 });
		Bytes k;
		append(k, size_chunk(10, 1, 1));
		append(k, xyzi_chunk(vs));
		VoxMeshOptions o;
		o.max_voxels = 9;
		VoxMeshResult r = mesh_of(vox_file(k), o);
		CHECK(!r.ok && r.error.find("more than 9 voxels") != std::string::npos);
		o.max_voxels = 10;
		CHECK(mesh_of(vox_file(k), o).ok);
	}
}

static void test_scene_graph_placement() {
	// Model 0: one voxel at (1,1,1) in a 3x3x3 model -> centred cell (0,0,0).
	Bytes base;
	append(base, size_chunk(3, 3, 3));
	append(base, xyzi_chunk({ { 1, 1, 1, 1 } }));

	// Translation only: root TRN -> GRP -> two TRN -> SHP.
	{
		Bytes k = base;
		append(k, ntrn(0, 1, "", ""));
		append(k, ngrp(1, { 2, 4 }));
		append(k, ntrn(2, 3, "10 0 0", ""));
		append(k, nshp(3, { 0 }));
		append(k, ntrn(4, 3, "0 -5 7", ""));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 2);
		float lo[3], hi[3];
		bounds(r.mesh, lo, hi);
		CHECK(lo[0] == 0.0f && hi[0] == 11.0f); // second cube spans 0..1, first 10..11
		CHECK(lo[1] == -5.0f && hi[1] == 1.0f);
		CHECK(lo[2] == 0.0f && hi[2] == 8.0f);
		CHECK(r.mesh.triangle_count() == 24);
		CHECK(r.mesh.warnings.empty());
	}
	// Nested transforms add up, parent rotation turns the child's offset.
	{
		Bytes k = base;
		append(k, ntrn(0, 1, "100 0 0", "17")); // 90 degrees about Z: (x,y,z) -> (-y, x, z)
		append(k, ntrn(1, 2, "5 0 0", ""));
		append(k, nshp(2, { 0 }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 1);
		// Child offset (5,0,0) -> rotated (0,5,0) -> plus (100,0,0): cell (100,5,0) spans 100..101, 5..6.
		float lo[3], hi[3];
		bounds(r.mesh, lo, hi);
		CHECK(lo[0] == 100.0f && hi[0] == 101.0f && lo[1] == 5.0f && hi[1] == 6.0f && lo[2] == 0.0f);
		CHECK(has_warning(r.mesh.warnings, "rotated"));
	}
	// A rotated asymmetric model: voxel at q = (1,0,0) goes to (0,1,0) under byte 17.
	{
		Bytes k;
		append(k, size_chunk(3, 3, 3));
		append(k, xyzi_chunk({ { 2, 1, 1, 1 } })); // q = (1, 0, 0)
		append(k, ntrn(0, 1, "", "17"));
		append(k, nshp(1, { 0 }));
		VoxMeshResult r = mesh_of(vox_file(k));
		float lo[3], hi[3];
		bounds(r.mesh, lo, hi);
		CHECK(lo[0] == 0.0f && hi[0] == 1.0f && lo[1] == 1.0f && hi[1] == 2.0f);
		CHECK_NEAR(signed_volume(r.mesh), 1.0, 1e-6);
		// A reflection (all signs negative) maps (1,0,0) to (-1,0,0); winding stays outward (volume positive).
		Bytes k2;
		append(k2, size_chunk(3, 3, 3));
		append(k2, xyzi_chunk({ { 2, 1, 1, 1 }, { 1, 2, 1, 1 } }));
		append(k2, ntrn(0, 1, "", "116")); // 4 | 16 | 32 | 64
		append(k2, nshp(1, { 0 }));
		r = mesh_of(vox_file(k2));
		bounds(r.mesh, lo, hi);
		// Cells (-1,0,0) and (0,-1,0): x spans -1..1, y spans -1..1.
		CHECK(lo[0] == -1.0f && hi[0] == 1.0f && lo[1] == -1.0f && hi[1] == 1.0f);
		CHECK(r.ok && r.voxel_count == 2);
		CHECK_NEAR(signed_volume(r.mesh), 2.0, 1e-6);
	}
	// A hidden transform removes its subtree.
	{
		Bytes k = base;
		append(k, ntrn(0, 1, "", ""));
		append(k, ngrp(1, { 2, 4 }));
		append(k, ntrn(2, 3, "10 0 0", "", true));
		append(k, nshp(3, { 0 }));
		append(k, ntrn(4, 3, "", ""));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 1);
		float lo[3], hi[3];
		bounds(r.mesh, lo, hi);
		CHECK(lo[0] == 0.0f && hi[0] == 1.0f);
	}
	// All hidden: an error.
	{
		Bytes k = base;
		append(k, ntrn(0, 1, "", "", true));
		append(k, nshp(1, { 0 }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(!r.ok && r.error.find("no visible models") != std::string::npos);
	}
	// Overlapping instances: later one wins on the shared cell, and the cell is counted once.
	{
		Bytes k;
		append(k, size_chunk(1, 1, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(k, size_chunk(1, 1, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 2 } }));
		append(k, rgba_chunk());
		append(k, ntrn(0, 1, "", ""));
		append(k, ngrp(1, { 2, 4 }));
		append(k, ntrn(2, 3, "", ""));
		append(k, nshp(3, { 0 }));
		append(k, ntrn(4, 5, "", ""));
		append(k, nshp(5, { 1 }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 1 && r.mesh.triangle_count() == 12);
		CHECK_NEAR(r.mesh.colors[0], 1.0 / 255.0, 1e-6); // index 2 = file entry 1 (R = 1)
	}
	// A shape with two models, one of them missing; missing child; multiple roots; loops.
	{
		Bytes k = base;
		append(k, ntrn(0, 1, "", ""));
		append(k, nshp(1, { 0, 7, -1 }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 1);
		CHECK(has_warning(r.mesh.warnings, "model 7") && has_warning(r.mesh.warnings, "model -1"));
		Bytes k2 = base;
		append(k2, ntrn(0, 9, "", ""));
		r = mesh_of(vox_file(k2));
		CHECK(!r.ok && has_warning(r.mesh.warnings, "node 9"));
		Bytes k3 = base;
		append(k3, ntrn(0, 1, "", ""));
		append(k3, nshp(1, { 0 }));
		append(k3, ntrn(5, 6, "20 0 0", ""));
		append(k3, nshp(6, { 0 }));
		r = mesh_of(vox_file(k3));
		CHECK(r.ok && r.voxel_count == 2);
		Bytes k4 = base;
		append(k4, ntrn(0, 1, "", ""));
		append(k4, ngrp(1, { 0 }));
		r = mesh_of(vox_file(k4));
		CHECK(!r.ok);
		Bytes k5 = base;
		append(k5, ntrn(0, 1, "", ""));
		append(k5, ngrp(1, { 2, 0 }));
		append(k5, nshp(2, { 0 }));
		r = mesh_of(vox_file(k5));
		CHECK(!r.ok); // node 0 is listed as a child, so the graph has no root at all
		// A cycle that is reachable from a root keeps the parts before the loop.
		Bytes k6 = base;
		append(k6, ntrn(0, 1, "", ""));
		append(k6, ngrp(1, { 2, 3 }));
		append(k6, nshp(2, { 0 }));
		append(k6, ntrn(3, 1, "", ""));
		r = mesh_of(vox_file(k6));
		CHECK(r.ok && r.voxel_count == 1);
		CHECK(has_warning(r.mesh.warnings, "loops back on itself"));
		// Only one instance of the shape is made (the loop is cut, not walked 64 times).
		{
			std::vector<std::string> w;
			VoxResult pr = parse_vox(vox_file(k6).data(), vox_file(k6).size());
			CHECK(collect_vox_instances(pr.file, w).size() == 1);
		}
		// The same shape reached twice through different parents is two instances (a shared node, not a loop).
		Bytes k8 = base;
		append(k8, ntrn(0, 1, "", ""));
		append(k8, ngrp(1, { 2, 3 }));
		append(k8, ntrn(2, 4, "10 0 0", ""));
		append(k8, ntrn(3, 4, "20 0 0", ""));
		append(k8, nshp(4, { 0 }));
		{
			std::vector<std::string> w;
			VoxResult pr = parse_vox(vox_file(k8).data(), vox_file(k8).size());
			CHECK(collect_vox_instances(pr.file, w).size() == 2);
			CHECK(w.empty());
		}
		// A chain of 70 nested groups is cut with a note.
		{
			Bytes deep = base;
			for (int i = 0; i < 70; i++) {
				append(deep, ngrp(i, { i + 1 }));
			}
			append(deep, nshp(70, { 0 }));
			std::vector<std::string> w;
			VoxResult pr = parse_vox(vox_file(deep).data(), vox_file(deep).size());
			CHECK(collect_vox_instances(pr.file, w).empty());
			CHECK(has_warning(w, "nested too deeply"));
			// 60 levels are fine.
			Bytes ok60 = base;
			for (int i = 0; i < 60; i++) {
				append(ok60, ngrp(i, { i + 1 }));
			}
			append(ok60, nshp(60, { 0 }));
			std::vector<std::string> w2;
			VoxResult pr2 = parse_vox(vox_file(ok60).data(), vox_file(ok60).size());
			CHECK(collect_vox_instances(pr2.file, w2).size() == 1 && w2.empty());
		}
		// An unusable rotation byte leaves the part unrotated, with a note.
		Bytes k7 = base;
		append(k7, ntrn(0, 1, "3 0 0", "0"));
		append(k7, nshp(1, { 0 }));
		r = mesh_of(vox_file(k7));
		float lo[3], hi[3];
		bounds(r.mesh, lo, hi);
		CHECK(r.ok && lo[0] == 3.0f && has_warning(r.mesh.warnings, "unusable rotation"));
	}
	// Without a scene graph only the first model is used, with a note.
	{
		Bytes k;
		append(k, size_chunk(1, 1, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(k, size_chunk(1, 1, 1));
		append(k, xyzi_chunk({ { 0, 0, 0, 2 } }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 1 && has_warning(r.mesh.warnings, "only the first was imported"));
	}
	// A model without voxels yields an error.
	{
		Bytes k;
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk({}));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(!r.ok && r.error.find("no voxels") != std::string::npos);
	}
	// Far away translations drop voxels instead of overflowing.
	{
		Bytes k = base;
		append(k, ntrn(0, 1, "16000000 0 0", ""));
		append(k, nshp(1, { 0 }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(!r.ok);
		Bytes k2 = base;
		append(k2, ntrn(0, 1, "1048575 0 0", ""));
		append(k2, nshp(1, { 0 }));
		r = mesh_of(vox_file(k2));
		CHECK(r.ok && r.voxel_count == 1);
		Bytes k3 = base;
		append(k3, ntrn(0, 1, "1048576 0 0", ""));
		append(k3, nshp(1, { 0 }));
		r = mesh_of(vox_file(k3));
		CHECK(!r.ok);
		Bytes k4 = base;
		append(k4, ntrn(0, 1, "-1048575 0 0", ""));
		append(k4, nshp(1, { 0 }));
		r = mesh_of(vox_file(k4));
		CHECK(r.ok);
		Bytes k5 = base;
		append(k5, ntrn(0, 1, "-1048576 0 0", ""));
		append(k5, nshp(1, { 0 }));
		r = mesh_of(vox_file(k5));
		CHECK(!r.ok);
	}
}

static void test_pipeline_with_engine_conventions() {
	// A single voxel through the shared steps: Z-up -> Y-up, scale, flip to clockwise-outside.
	MeshData m = single_voxel_mesh();
	const double before = signed_volume(m);
	apply_transform(m, 0.5f, UpAxis::Z);
	CHECK_NEAR(signed_volume(m), before * 0.125, 1e-6); // a rotation keeps the sign, scale cubes the volume
	flip_winding(m);
	CHECK(signed_volume(m) < 0); // clockwise-outside: the engine's front faces
	float lo[3], hi[3];
	bounds(m, lo, hi);
	// The voxel spanned z 0..1 in the file; after the transform that is y 0..0.5, and file y 0..1 became z -0.5..0.
	CHECK_NEAR(lo[1], 0.0, 1e-6);
	CHECK_NEAR(hi[1], 0.5, 1e-6);
	CHECK_NEAR(lo[2], -0.5, 1e-6);
	CHECK_NEAR(hi[2], 0.0, 1e-6);
	// Normals follow the rotation: the +Z face (top in the file) points to +Y afterwards.
	int up_faces = 0;
	for (size_t i = 0; i < m.vertex_count(); i++) {
		if (m.normals[i * 3 + 1] == 1.0f) {
			up_faces++;
			CHECK(m.positions[i * 3 + 1] == 0.5f);
		}
	}
	CHECK(up_faces == 4);
	recenter_on_ground(m);
	bounds(m, lo, hi);
	CHECK_NEAR(lo[0], -0.25, 1e-6);
	CHECK_NEAR(hi[0], 0.25, 1e-6);
	CHECK_NEAR(lo[1], 0.0, 1e-6);
}

static void test_fuzz() {
	Bytes k;
	append(k, size_chunk(4, 4, 4));
	append(k, xyzi_chunk({ { 0, 0, 0, 1 }, { 1, 1, 1, 2 }, { 3, 3, 3, 3 } }));
	append(k, rgba_chunk());
	append(k, ntrn(0, 1, "", ""));
	append(k, ngrp(1, { 2, 4 }));
	append(k, ntrn(2, 3, "10 0 0", "17"));
	append(k, nshp(3, { 0 }));
	append(k, ntrn(4, 3, "0 -5 7", "4"));
	const Bytes base = vox_file(k);
	uint32_t seed = 987654321u;
	auto rnd = [&seed]() {
		seed = seed * 1664525u + 1013904223u;
		return seed >> 8;
	};
	// Every truncation.
	for (size_t cut = 0; cut <= base.size(); cut++) {
		VoxResult r = parse_vox(base.data(), cut);
		if (r.ok) {
			VoxMeshOptions o;
			o.max_voxels = 100000;
			VoxMeshResult m = build_vox_mesh(r.file, o);
			if (m.ok) {
				std::string err;
				CHECK(validate_mesh(m.mesh, err));
			}
		}
	}
	for (int it = 0; it < 6000; it++) {
		Bytes d = base;
		const int flips = 1 + (int)(rnd() % 5);
		for (int j = 0; j < flips; j++) {
			d[rnd() % d.size()] = (uint8_t)rnd();
		}
		VoxResult r = parse_vox(d.data(), d.size());
		if (r.ok) {
			VoxMeshOptions o;
			o.max_voxels = 100000;
			VoxMeshResult m = build_vox_mesh(r.file, o);
			if (m.ok) {
				std::string err;
				CHECK(validate_mesh(m.mesh, err));
				CHECK(m.mesh.triangle_count() > 0);
			}
		}
	}
}

// Cases added after mutation testing showed that boundary conditions of the parser and the mesher
// (chunk size limits, the scene-graph walk, the coordinate range, the output order) were unchecked.
static void test_vox_gaps() {
	auto parse = [](const Bytes &b) { return parse_vox(b.data(), b.size()); };
	auto fails = [&](const Bytes &b, const char *needle) {
		VoxResult r = parse(b);
		const bool good = !r.ok && r.error.find(needle) != std::string::npos;
		if (!good) {
			std::printf("  (got ok=%d error=[%s], wanted [%s])\n", (int)r.ok, r.error.c_str(), needle);
		}
		return good;
	};
	Bytes model;
	append(model, size_chunk(2, 2, 2));
	append(model, xyzi_chunk({ { 0, 0, 0, 1 } }));

	// --- MAIN chunk: its own content is skipped, and its children size limits what is read
	{
		Bytes b = { 'V', 'O', 'X', ' ' };
		w32(b, 150);
		b.insert(b.end(), { 'M', 'A', 'I', 'N' });
		w32(b, 8);
		w32(b, (int32_t)model.size());
		b.insert(b.end(), 8, 0xAA);
		append(b, model);
		VoxResult r = parse(b);
		CHECK(r.ok && r.file.models.size() == 1);

		Bytes two = model;
		append(two, model);
		Bytes f = vox_file(two);
		const int32_t only_first = (int32_t)model.size();
		for (int i = 0; i < 4; i++) {
			f[16 + i] = (uint8_t)((only_first >> (i * 8)) & 0xFF);
		}
		r = parse(f);
		CHECK(r.ok && r.file.models.size() == 1);
	}

	// --- a chunk whose children size is negative stops the reading with a note
	{
		Bytes k = model;
		Bytes note = chunk("NOTE", Bytes(4, 0));
		note[11] = 0x80;
		append(k, note);
		Bytes f = vox_file(k);
		VoxResult r = parse(f);
		CHECK(r.ok && r.file.models.size() == 1 && has_warning(r.file.warnings, "damaged"));
	}

	// --- chunk bodies that are one byte too short
	{
		Bytes k = model;
		append(k, chunk("SIZE", Bytes(11, 1)));
		CHECK(fails(vox_file(k), "SIZE chunk is too small"));

		k.clear();
		append(k, size_chunk(2, 2, 2));
		append(k, chunk("XYZI", Bytes(3, 0)));
		CHECK(fails(vox_file(k), "XYZI chunk is too small"));

		// 4 voxels announced, room for 3 (12 bytes): must be refused, not read past the chunk
		k.clear();
		append(k, size_chunk(2, 2, 2));
		Bytes c;
		w32(c, 4);
		c.insert(c.end(), 12, 1);
		append(k, chunk("XYZI", c));
		CHECK(fails(vox_file(k), "more voxels than it holds"));

		k = model;
		append(k, chunk("RGBA", Bytes(1023, 0)));
		CHECK(fails(vox_file(k), "RGBA chunk is too small"));

		// the SIZE of a model is used once
		k.clear();
		append(k, size_chunk(2, 2, 2));
		append(k, xyzi_chunk({ { 0, 0, 0, 1 } }));
		append(k, xyzi_chunk({ { 1, 1, 1, 1 } }));
		CHECK(fails(vox_file(k), "before any SIZE"));
	}

	// --- scene nodes: a transform needs at least one frame; translations stay within +-2^24
	{
		Bytes c;
		w32(c, 0);
		wdict(c, {});
		w32(c, 1);
		w32(c, -1);
		w32(c, 0);
		w32(c, 0); // zero frames
		wdict(c, {});
		Bytes k = model;
		append(k, chunk("nTRN", c));
		Bytes f = vox_file(k);
		VoxResult r = parse(f);
		CHECK(r.ok && r.file.nodes.empty() && has_warning(r.file.warnings, "damaged"));

		const char *bad[] = { "-16777217 0 0", "16777217 0 0", "0 -16777217 0", "0 0 -16777217" };
		for (const char *t : bad) {
			k = model;
			append(k, ntrn(0, 1, t, ""));
			f = vox_file(k);
			r = parse(f);
			CHECK(r.ok && r.file.nodes.empty() && has_warning(r.file.warnings, "damaged"));
		}
		k = model;
		append(k, ntrn(0, 1, "-16777216 16777216 0", ""));
		f = vox_file(k);
		r = parse(f);
		CHECK(r.ok && r.file.nodes.size() == 1);
		if (r.ok && r.file.nodes.size() == 1) {
			CHECK(r.file.nodes.begin()->second.translation[0] == -16777216 && r.file.nodes.begin()->second.translation[1] == 16777216);
		}
	}

	// --- scene-graph walk
	auto instances = [&](const Bytes &file, std::vector<std::string> &warn) {
		VoxResult r = parse(file);
		CHECK(r.ok);
		return r.ok ? collect_vox_instances(r.file, warn) : std::vector<VoxInstance>();
	};
	{
		// depth limit: a shape 64 levels down is placed, one 65 levels down is not
		auto chain = [&](int transforms) {
			Bytes k = model;
			for (int i = 0; i < transforms; i++) {
				append(k, ntrn(i, i + 1, "", ""));
			}
			append(k, nshp(transforms, { 0 }));
			return vox_file(k);
		};
		std::vector<std::string> w;
		std::vector<VoxInstance> inst = instances(chain(64), w);
		CHECK(inst.size() == 1 && !has_warning(w, "nested too deeply"));
		w.clear();
		inst = instances(chain(65), w);
		CHECK(inst.empty() && has_warning(w, "nested too deeply"));
	}
	{
		// a group passes the transform of its parent on to its children
		Bytes k = model;
		append(k, ntrn(0, 1, "10 0 0", ""));
		append(k, ngrp(1, { 2 }));
		append(k, ntrn(2, 3, "0 5 0", ""));
		append(k, nshp(3, { 0 }));
		std::vector<std::string> w;
		std::vector<VoxInstance> inst = instances(vox_file(k), w);
		CHECK(inst.size() == 1);
		if (inst.size() == 1) {
			CHECK(inst[0].trans[0] == 10 && inst[0].trans[1] == 5 && inst[0].trans[2] == 0);
		}
	}
	{
		// a shape that names model number models.size() (one past the end)
		Bytes k = model;
		append(k, ntrn(0, 1, "", ""));
		append(k, nshp(1, { 1 }));
		std::vector<std::string> w;
		std::vector<VoxInstance> inst = instances(vox_file(k), w);
		CHECK(inst.empty() && has_warning(w, "does not exist"));
	}
	{
		// a scene that fans out to more node visits than the budget allows is cut off
		VoxFile f;
		VoxModel mdl;
		mdl.sx = mdl.sy = mdl.sz = 1;
		VoxVoxel v;
		v.i = 1;
		mdl.voxels.push_back(v);
		f.models.push_back(mdl);
		for (int id = 0; id < 6; id++) {
			VoxNode g;
			g.kind = VoxNode::GROUP;
			g.children.assign(10, id + 1);
			f.nodes[id] = g;
		}
		VoxNode shape;
		shape.kind = VoxNode::SHAPE;
		shape.models.push_back(0);
		f.nodes[6] = shape;
		std::vector<std::string> w;
		const std::vector<VoxInstance> inst = collect_vox_instances(f, w);
		CHECK(inst.size() > 100000 && inst.size() < 1000000);
	}

	// --- coordinate range of the voxel grid (2^20 in every direction, exclusive)
	{
		const int OFF = 1 << 20;
		Bytes one;
		append(one, size_chunk(1, 1, 1));
		append(one, xyzi_chunk({ { 0, 0, 0, 1 } }));
		auto at = [&](int x, int y, int z) {
			Bytes k = one;
			append(k, ntrn(0, 1, std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z), ""));
			append(k, nshp(1, { 0 }));
			return mesh_of(vox_file(k));
		};
		for (int axis = 0; axis < 3; axis++) {
			for (int sign = -1; sign <= 1; sign += 2) {
				int p[3] = { 0, 0, 0 };
				p[axis] = sign * OFF;
				VoxMeshResult r = at(p[0], p[1], p[2]);
				CHECK(!r.ok && has_warning(r.mesh.warnings, "too far"));
				p[axis] = sign * (OFF - 1);
				r = at(p[0], p[1], p[2]);
				CHECK(r.ok && r.voxel_count == 1);
			}
		}

		// one voxel out of range, one fine: the scene is built and the loss is reported
		Bytes k = one;
		append(k, ntrn(0, 1, "", ""));
		append(k, ngrp(1, { 2, 4 }));
		append(k, ntrn(2, 3, "0 0 1048576", ""));
		append(k, nshp(3, { 0 }));
		append(k, ntrn(4, 5, "0 0 0", ""));
		append(k, nshp(5, { 0 }));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok && r.voxel_count == 1 && has_warning(r.mesh.warnings, "1 voxel(s) lie too far"));
	}

	// --- the output order does not depend on the order of the voxels in the file
	{
		std::set<std::tuple<int, int, int>> seen;
		std::vector<V> voxels;
		uint32_t state = 12345;
		while (voxels.size() < 90) {
			state = state * 1664525u + 1013904223u;
			const int x = (int)((state >> 8) % 8), y = (int)((state >> 12) % 8), z = (int)((state >> 16) % 8);
			if (seen.insert(std::make_tuple(x, y, z)).second) {
				voxels.push_back({ x, y, z, 1 });
			}
		}
		Bytes k;
		append(k, size_chunk(8, 8, 8));
		append(k, xyzi_chunk(voxels));
		VoxMeshResult r = mesh_of(vox_file(k));
		CHECK(r.ok);
		if (r.ok) {
			const MeshData &m = r.mesh;
			CHECK(m.vertex_count() % 4 == 0 && m.vertex_count() > 0);
			std::tuple<int, int, int> prev(-1000, 0, 0);
			bool ordered = true;
			for (size_t q = 0; q * 4 + 3 < m.vertex_count(); q++) {
				double c[3] = { 0, 0, 0 };
				for (int j = 0; j < 4; j++) {
					for (int a = 0; a < 3; a++) {
						c[a] += m.positions[(q * 4 + j) * 3 + a] / 4.0;
					}
				}
				int cell[3];
				for (int a = 0; a < 3; a++) {
					cell[a] = (int)std::floor(c[a] - 0.5 * m.normals[q * 4 * 3 + a] - 0.5 + 1e-6);
				}
				const std::tuple<int, int, int> cur(cell[0], cell[1], cell[2]);
				if (cur < prev) {
					ordered = false;
				}
				prev = cur;
			}
			CHECK(ordered);
		}
	}
}

int main() {
	test_rotation_byte();
	test_parse_basic();
	test_parse_errors();
	test_scene_nodes_parse();
	test_mesher();
	test_scene_graph_placement();
	test_pipeline_with_engine_conventions();
	test_vox_gaps();
	test_fuzz();
	return finish("test_vox");
}
