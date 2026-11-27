// Standalone tests for text_scan.h, mesh_data.h, stl_parser.h and ply_parser.h. Not part of the engine build.
// build: g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I. -Itests_standalone tests_standalone/test_mesh_stl_ply.cpp

#include "mesh_data.h"
#include "ply_parser.h"
#include "stl_parser.h"
#include "test_util.h"
#include "text_scan.h"

#include <cstdlib>
#include <cstring>
#include <vector>

using namespace ExtraFormats;

// ---- independent builders (written separately from the parsers) --------------------------------

static void put_u32(std::vector<uint8_t> &v, uint32_t x, bool little = true) {
	for (int i = 0; i < 4; i++) {
		const int shift = little ? i * 8 : (3 - i) * 8;
		v.push_back((uint8_t)((x >> shift) & 0xFF));
	}
}
static void put_u16(std::vector<uint8_t> &v, uint16_t x, bool little = true) {
	if (little) {
		v.push_back((uint8_t)(x & 0xFF));
		v.push_back((uint8_t)(x >> 8));
	} else {
		v.push_back((uint8_t)(x >> 8));
		v.push_back((uint8_t)(x & 0xFF));
	}
}
static void put_f32(std::vector<uint8_t> &v, float f, bool little = true) {
	uint32_t b;
	std::memcpy(&b, &f, 4);
	put_u32(v, b, little);
}
static void put_f64(std::vector<uint8_t> &v, double d, bool little = true) {
	uint64_t b;
	std::memcpy(&b, &d, 8);
	uint8_t bytes[8];
	for (int i = 0; i < 8; i++) {
		bytes[i] = (uint8_t)((b >> (i * 8)) & 0xFF);
	}
	for (int i = 0; i < 8; i++) {
		v.push_back(little ? bytes[i] : bytes[7 - i]);
	}
}

struct Tri {
	float v[9];
};

static std::vector<uint8_t> binary_stl(const std::vector<Tri> &tris, const std::string &header = "binary stl") {
	std::vector<uint8_t> out(80, 0);
	std::memcpy(out.data(), header.data(), std::min<size_t>(80, header.size()));
	put_u32(out, (uint32_t)tris.size());
	for (const Tri &t : tris) {
		for (int i = 0; i < 3; i++) {
			put_f32(out, 0.0f); // facet normal (ignored)
		}
		for (int i = 0; i < 9; i++) {
			put_f32(out, t.v[i]);
		}
		put_u16(out, 0);
	}
	return out;
}

static std::vector<uint8_t> bytes_of(const std::string &s) {
	return std::vector<uint8_t>(s.begin(), s.end());
}

// ---- text_scan ----------------------------------------------------------------------------------

static bool pd(const char *s, double &out) {
	return parse_double(s, s + std::strlen(s), out);
}

static void test_parse_double() {
	double v = -1;
	CHECK(pd("0", v) && v == 0.0);
	CHECK(pd("1", v) && v == 1.0);
	CHECK(pd("-1.5", v) && v == -1.5);
	CHECK(pd("+2.25", v) && v == 2.25);
	CHECK(pd(".5", v) && v == 0.5);
	CHECK(pd("5.", v) && v == 5.0);
	CHECK(pd("0.001", v) && std::fabs(v - 0.001) < 1e-15);
	CHECK(pd("12345.6789", v) && std::fabs(v - 12345.6789) < 1e-9);
	CHECK(pd("1e3", v) && v == 1000.0);
	CHECK(pd("1E3", v) && v == 1000.0);
	CHECK(pd("1.5e-2", v) && std::fabs(v - 0.015) < 1e-15);
	CHECK(pd("-4.0e+2", v) && v == -400.0);
	CHECK(pd("0.000000", v) && v == 0.0);
	CHECK(pd("000123", v) && v == 123.0);
	CHECK(pd("0.0001234", v) && std::fabs(v - 0.0001234) < 1e-18);
	CHECK(pd("123456789012345678901234567890", v) && std::fabs(v / 1.2345678901234568e29 - 1.0) < 1e-12);
	CHECK(pd("0.12345678901234567890123", v) && std::fabs(v - 0.12345678901234567) < 1e-15);
	CHECK(pd("1e-500", v) && v == 0.0);
	CHECK(pd("0e999", v) && v == 0.0);
	CHECK(pd("3.4028235e38", v) && std::fabs(v / 3.4028235e38 - 1.0) < 1e-9);
	CHECK(!pd("1e999", v));
	CHECK(!pd("", v));
	CHECK(!pd("-", v));
	CHECK(!pd("+", v));
	CHECK(!pd(".", v));
	CHECK(!pd("e5", v));
	CHECK(!pd("1e", v));
	CHECK(!pd("1e+", v));
	CHECK(!pd("1.2.3", v));
	CHECK(!pd("1,5", v));
	CHECK(!pd("12abc", v));
	CHECK(!pd("nan", v));
	CHECK(!pd("inf", v));
	CHECK(!pd("0x10", v));
	CHECK(!pd(" 1", v));
	CHECK(!pd("1 ", v));
	CHECK(!pd("--1", v));
	// The locale must not matter: a range that only holds "1" parses even if followed by more text.
	const char *two = "1.5,2";
	CHECK(parse_double(two, two + 3, v) && v == 1.5);
}

static bool pi(const char *s, int64_t &out) {
	return parse_int64(s, s + std::strlen(s), out);
}

static void test_parse_int() {
	int64_t v = 0;
	CHECK(pi("0", v) && v == 0);
	CHECK(pi("42", v) && v == 42);
	CHECK(pi("-42", v) && v == -42);
	CHECK(pi("+7", v) && v == 7);
	CHECK(pi("9223372036854775807", v) && v == INT64_MAX);
	CHECK(pi("-9223372036854775808", v) && v == INT64_MIN);
	CHECK(!pi("9223372036854775808", v));
	CHECK(!pi("-9223372036854775809", v));
	CHECK(!pi("99999999999999999999", v));
	CHECK(!pi("", v));
	CHECK(!pi("-", v));
	CHECK(!pi("1.5", v));
	CHECK(!pi("1a", v));
	CHECK(!pi(" 1", v));
}

static void test_text_reader() {
	const std::string s = "  alpha\t beta\r\ngamma  \n\n 3.5  7 ";
	TextReader rd(s.data(), s.data() + s.size());
	std::string t;
	CHECK(rd.token_string(t) && t == "alpha");
	CHECK(rd.token_string(t) && t == "beta");
	CHECK(rd.token_string(t) && t == "gamma");
	double d = 0;
	CHECK(rd.next_double(d) && d == 3.5);
	int64_t n = 0;
	CHECK(rd.next_int64(n) && n == 7);
	CHECK(rd.at_end());
	CHECK(!rd.token_string(t));
	const std::string s2 = "solid name with words\nfacet 1";
	TextReader r2(s2.data(), s2.data() + s2.size());
	CHECK(r2.token_string(t) && t == "solid");
	r2.skip_line();
	CHECK(r2.token_string(t) && t == "facet");
	const std::string s3 = "x";
	TextReader r3(s3.data(), s3.data() + s3.size());
	double dd;
	CHECK(!r3.next_double(dd));
	CHECK(r3.remaining() == 0);
	const std::string s4 = "abc\n";
	TextReader r4(s4.data(), s4.data() + s4.size());
	r4.skip_line();
	CHECK(r4.at_end());
	const std::string s5 = "abc";
	TextReader r5(s5.data(), s5.data() + s5.size());
	r5.skip_line();
	CHECK(r5.at_end());
	CHECK(r5.remaining() == 0);
	TextReader r6(s5.data(), s5.data() + s5.size());
	CHECK(r6.remaining() == 3);
}

// ---- mesh_data -----------------------------------------------------------------------------------

static MeshData one_triangle() {
	MeshData m;
	m.positions = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
	m.indices = { 0, 1, 2 };
	return m;
}

static void test_mesh_ops() {
	std::string err;
	MeshData m = one_triangle();
	CHECK(validate_mesh(m, err));

	MeshData bad = m;
	bad.indices[2] = 3;
	CHECK(!validate_mesh(bad, err) && err.find("does not exist") != std::string::npos);
	bad = m;
	bad.indices.push_back(0);
	CHECK(!validate_mesh(bad, err) && err.find("multiple of 3") != std::string::npos);
	bad = m;
	bad.positions.push_back(1.0f);
	CHECK(!validate_mesh(bad, err) && err.find("multiple of 3") != std::string::npos);
	bad = m;
	bad.positions[1] = NAN;
	CHECK(!validate_mesh(bad, err) && err.find("finite") != std::string::npos);
	bad = m;
	bad.positions[1] = INFINITY;
	CHECK(!validate_mesh(bad, err));
	bad = m;
	bad.normals = { 0, 0, 1 };
	CHECK(!validate_mesh(bad, err) && err.find("Normal") != std::string::npos);
	bad = m;
	bad.normals = { 0, 0, 1, 0, 0, 1, 0, NAN, 1 };
	CHECK(!validate_mesh(bad, err) && err.find("normal") != std::string::npos);
	bad = m;
	bad.colors = { 1, 1, 1, 1 };
	CHECK(!validate_mesh(bad, err) && err.find("Color") != std::string::npos);

	// flip_winding swaps the 2nd and 3rd index of each triangle.
	MeshData f = one_triangle();
	f.indices = { 0, 1, 2, 2, 1, 0 };
	flip_winding(f);
	CHECK(f.indices == std::vector<uint32_t>({ 0, 2, 1, 2, 0, 1 }));
	MeshData partial;
	partial.indices = { 5, 6 };
	flip_winding(partial);
	CHECK(partial.indices == std::vector<uint32_t>({ 5, 6 }));

	// Scale only.
	MeshData s = one_triangle();
	s.normals = { 0, 0, 1, 0, 0, 1, 0, 0, 1 };
	apply_transform(s, 2.0f, UpAxis::Y);
	CHECK(s.positions[3] == 2.0f && s.positions[7] == 2.0f);
	CHECK(s.normals[2] == 1.0f && s.normals[1] == 0.0f);
	// Z-up: (x, y, z) -> (x, z, -y).
	MeshData z;
	z.positions = { 1, 2, 3 };
	z.normals = { 0, 1, 0 };
	apply_transform(z, 1.0f, UpAxis::Z);
	CHECK(z.positions[0] == 1.0f && z.positions[1] == 3.0f && z.positions[2] == -2.0f);
	CHECK(z.normals[0] == 0.0f && z.normals[1] == 0.0f && z.normals[2] == -1.0f);
	MeshData z2;
	z2.positions = { 0, 0, 1 };
	z2.normals = { 0, 0, 1 };
	apply_transform(z2, 0.5f, UpAxis::Z);
	CHECK(z2.positions[1] == 0.5f && z2.normals[1] == 1.0f && z2.normals[2] == 0.0f);

	// Ground recentering.
	MeshData g;
	g.positions = { 2, 5, 10, 4, 7, 14 };
	recenter_on_ground(g);
	CHECK(g.positions[0] == -1.0f && g.positions[1] == 0.0f && g.positions[2] == -2.0f);
	CHECK(g.positions[3] == 1.0f && g.positions[4] == 2.0f && g.positions[5] == 2.0f);
	MeshData empty;
	recenter_on_ground(empty);
	CHECK(empty.positions.empty());

	// Flat shading: counter-clockwise triangle in the XY plane faces +Z.
	MeshData t = one_triangle();
	t.colors = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1 };
	MeshData flat = make_flat_shaded(t);
	CHECK(flat.vertex_count() == 3 && flat.indices.size() == 3);
	CHECK(flat.normals[2] == 1.0f && flat.normals[5] == 1.0f && flat.normals[8] == 1.0f);
	CHECK(flat.colors.size() == 12 && flat.colors[4] == 0.0f && flat.colors[5] == 1.0f);
	// Two triangles sharing vertices become six vertices.
	MeshData quad;
	quad.positions = { 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 };
	quad.indices = { 0, 1, 2, 0, 2, 3 };
	MeshData fq = make_flat_shaded(quad);
	CHECK(fq.vertex_count() == 6 && fq.indices[5] == 5);
	CHECK(fq.positions[9] == 0.0f && fq.positions[10] == 0.0f && fq.positions[12] == 1.0f);
	// A triangle facing -Y: (0,0,0),(0,0,1),(1,0,0) -> cross = (0,0,1)x... check numerically.
	MeshData down;
	down.positions = { 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	down.indices = { 0, 1, 2 };
	MeshData fd = make_flat_shaded(down);
	CHECK(fd.normals[1] == -1.0f && fd.normals[0] == 0.0f);
	// Degenerate triangle falls back to +Y.
	MeshData deg;
	deg.positions = { 0, 0, 0, 1, 0, 0, 2, 0, 0 };
	deg.indices = { 0, 1, 2 };
	MeshData fdeg = make_flat_shaded(deg);
	CHECK(fdeg.normals[1] == 1.0f);

	// Welding: the quad's six vertices go back to four; -0 and +0 are the same vertex.
	MeshData w = weld_vertices(fq);
	CHECK(w.vertex_count() == 4);
	CHECK(w.indices.size() == 6);
	CHECK(w.indices[0] == w.indices[3]);
	CHECK(w.indices[2] == w.indices[4]);
	CHECK(w.normals.empty());
	MeshData zero;
	zero.positions = { 0.0f, 0.0f, 0.0f, -0.0f, 0.0f, 0.0f, 1, 1, 1 };
	zero.indices = { 0, 1, 2 };
	CHECK(weld_vertices(zero).vertex_count() == 2);
	// With colors, vertices of different color stay apart.
	MeshData cw;
	cw.positions = { 0, 0, 0, 0, 0, 0, 1, 0, 0 };
	cw.colors = { 1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1 };
	cw.indices = { 0, 1, 2 };
	CHECK(weld_vertices(cw).vertex_count() == 3);
	cw.colors[4] = 1;
	cw.colors[5] = 0;
	cw.colors[6] = 0;
	CHECK(weld_vertices(cw).vertex_count() == 2);
	CHECK(weld_vertices(cw).colors.size() == 8);

	// Smooth normals: a flat quad keeps +Z normals; a folded pair averages.
	MeshData sm = w;
	compute_smooth_normals(sm);
	CHECK(sm.normals.size() == 12);
	for (int i = 0; i < 4; i++) {
		CHECK_NEAR(sm.normals[i * 3 + 2], 1.0, 1e-6);
	}
	MeshData fold;
	fold.positions = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1 };
	fold.indices = { 0, 1, 2, 0, 3, 1 }; // +Z facing and +Y facing
	compute_smooth_normals(fold);
	CHECK_NEAR(fold.normals[0], 0.0, 1e-6);
	CHECK_NEAR(fold.normals[1], std::sqrt(0.5), 1e-6);
	CHECK_NEAR(fold.normals[2], std::sqrt(0.5), 1e-6);
	CHECK_NEAR(fold.normals[11], 0.0, 1e-6); // vertex 3 only belongs to the +Y triangle... z of its normal
	CHECK_NEAR(fold.normals[10], 1.0, 1e-6);
	// Area weighting: a big triangle outweighs a small one.
	MeshData aw;
	aw.positions = { 0, 0, 0, 10, 0, 0, 0, 10, 0, 0, 0, 0, 0, 0, 0.1f, 0.1f, 0, 0 };
	aw.indices = { 0, 1, 2, 0, 4, 3 };
	compute_smooth_normals(aw);
	CHECK(aw.normals[2] > 0.99f);
}

// ---- STL ----------------------------------------------------------------------------------------

static const char *ASCII_STL =
		"solid cube\n"
		"  facet normal 0 0 1\n"
		"    outer loop\n"
		"      vertex 0 0 0\n"
		"      vertex 1.5 0 0\n"
		"      vertex 0 2.5e0 0\n"
		"    endloop\n"
		"  endfacet\n"
		"  facet normal 0 0 -1\r\n"
		"    outer loop\r\n"
		"      vertex -1 -2 -3\r\n"
		"      vertex 4 5 6\r\n"
		"      vertex 7 8 9\r\n"
		"    endloop\r\n"
		"  endfacet\r\n"
		"endsolid cube\n";

static void test_stl_ascii() {
	const std::vector<uint8_t> d = bytes_of(ASCII_STL);
	StlResult r = parse_stl(d.data(), d.size());
	CHECK(r.ok);
	CHECK(!r.binary);
	CHECK(r.mesh.triangle_count() == 2);
	CHECK(r.mesh.vertex_count() == 6);
	CHECK(r.mesh.positions[3] == 1.5f && r.mesh.positions[7] == 2.5f);
	CHECK(r.mesh.positions[9] == -1.0f && r.mesh.positions[10] == -2.0f && r.mesh.positions[11] == -3.0f);
	CHECK(r.mesh.positions[15] == 7.0f && r.mesh.positions[17] == 9.0f);
	CHECK(r.mesh.indices.size() == 6 && r.mesh.indices[5] == 5);
	CHECK(r.mesh.warnings.empty());

	// Upper case keywords, leading BOM and blank lines.
	std::string up = "\xEF\xBB\xBF\n\nSOLID X\nFACET NORMAL 0 0 1\nOUTER LOOP\nVERTEX 0 0 0\nVERTEX 1 0 0\nVERTEX 0 1 0\nENDLOOP\nENDFACET\nENDSOLID X\n";
	std::vector<uint8_t> ud = bytes_of(up);
	r = parse_stl(ud.data(), ud.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1);

	// A solid name that looks like a keyword does not confuse the reader.
	std::string named = "solid vertex 1 2 3\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid vertex 1 2 3\n";
	std::vector<uint8_t> nd = bytes_of(named);
	r = parse_stl(nd.data(), nd.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1);

	// Two solids are merged, with a note.
	std::string two = std::string(ASCII_STL) + ASCII_STL;
	std::vector<uint8_t> td = bytes_of(two);
	r = parse_stl(td.data(), td.size());
	CHECK(r.ok && r.mesh.triangle_count() == 4);
	CHECK(r.mesh.warnings.size() == 1 && r.mesh.warnings[0].find("2 solids") != std::string::npos);

	// A facet with two vertices is dropped and reported; the good one stays.
	std::string part = "solid p\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nendloop\nendfacet\n"
					   "facet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid p\n";
	std::vector<uint8_t> pd2 = bytes_of(part);
	r = parse_stl(pd2.data(), pd2.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1);
	CHECK(r.mesh.positions.size() == 9);
	CHECK(r.mesh.warnings.size() == 1 && r.mesh.warnings[0].find("1 incomplete") != std::string::npos);

	// A facet that starts a new facet before it ends.
	std::string nested = "solid p\nfacet normal 0 0 1\nvertex 0 0 0\nfacet normal 0 0 1\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendfacet\nendsolid\n";
	std::vector<uint8_t> nsd = bytes_of(nested);
	r = parse_stl(nsd.data(), nsd.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1 && r.mesh.warnings.size() == 1);

	// An unfinished last facet.
	std::string cut = "solid p\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\nfacet normal 0 0 1\nvertex 0 0 0\n";
	std::vector<uint8_t> cd = bytes_of(cut);
	r = parse_stl(cd.data(), cd.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1 && r.mesh.warnings.size() == 1);

	// Errors.
	auto fails = [](const std::string &s, const char *needle) {
		const std::vector<uint8_t> v = bytes_of(s);
		StlResult res = parse_stl(v.data(), v.size());
		return !res.ok && res.error.find(needle) != std::string::npos;
	};
	CHECK(fails("solid e\nendsolid e\n", "no triangles"));
	CHECK(fails("solid e\nvertex 0 0 0\n", "outside of a facet"));
	CHECK(fails("solid e\nfacet normal 0 0 1\nvertex 0 0 x\n", "unreadable"));
	CHECK(fails("solid e\nfacet normal 0 0 1\nvertex 0 0\n", "unreadable"));
	CHECK(fails("solid e\nfacet normal 0 0 1\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nvertex 1 1 1\n", "more than three"));
	CHECK(fails("solid e\nfacet normal 0 0 1\nvertex 1e300 0 0\nvertex 1 0 0\nvertex 0 1 0\nendfacet\n", "too large"));
	CHECK(fails("solid e\nfacet normal 0 0 1\nvertex nan 0 0\n", "unreadable"));
	CHECK(fails("abc", "too small"));
	CHECK(fails("hello world, not an stl file", "not an STL"));
	CHECK(fails("", "too small"));

	// Triangle limit.
	StlLimits lim;
	lim.max_triangles = 1;
	StlResult limited = parse_stl(d.data(), d.size(), lim);
	CHECK(!limited.ok && limited.error.find("limit") != std::string::npos);
	lim.max_triangles = 2;
	CHECK(parse_stl(d.data(), d.size(), lim).ok);
	CHECK(parse_stl(nullptr, 100).error.find("too small") != std::string::npos);
}

static void test_stl_binary() {
	std::vector<Tri> tris = { { { 0, 0, 0, 1, 0, 0, 0, 1, 0 } }, { { 1, 2, 3, 4, 5, 6, 7, 8, 9.5f } } };
	std::vector<uint8_t> d = binary_stl(tris);
	StlResult r = parse_stl(d.data(), d.size());
	CHECK(r.ok && r.binary);
	CHECK(r.mesh.triangle_count() == 2);
	CHECK(r.mesh.positions[3] == 1.0f && r.mesh.positions[9] == 1.0f && r.mesh.positions[17] == 9.5f);
	CHECK(r.mesh.indices.size() == 6 && r.mesh.indices[3] == 3);
	CHECK(r.mesh.warnings.empty());

	// The header may start with "solid"; the exact size still makes it binary.
	std::vector<uint8_t> s = binary_stl(tris, "solid exported by some CAD tool");
	r = parse_stl(s.data(), s.size());
	CHECK(r.ok && r.binary && r.mesh.triangle_count() == 2);

	// Trailing bytes are reported.
	std::vector<uint8_t> trailing = d;
	trailing.push_back(0);
	trailing.push_back(0);
	r = parse_stl(trailing.data(), trailing.size());
	CHECK(r.ok && r.binary && r.mesh.triangle_count() == 2);
	CHECK(r.mesh.warnings.size() == 1 && r.mesh.warnings[0].find("2 unused bytes") != std::string::npos);

	// Cut short: only complete triangles are read.
	std::vector<uint8_t> cut(d.begin(), d.end() - 10);
	r = parse_stl(cut.data(), cut.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1);
	CHECK(r.mesh.warnings.size() == 1 && r.mesh.warnings[0].find("cut short") != std::string::npos);
	CHECK(r.mesh.warnings[0].find("announces 2") != std::string::npos && r.mesh.warnings[0].find("holds 1") != std::string::npos);

	// A huge declared count with little data does not allocate.
	std::vector<uint8_t> huge(84, 0);
	huge[80] = huge[81] = huge[82] = huge[83] = 0xFF;
	r = parse_stl(huge.data(), huge.size());
	CHECK(!r.ok && r.error.find("no triangles") != std::string::npos);
	std::vector<uint8_t> huge2 = huge;
	for (int i = 0; i < 50 * 3; i++) {
		huge2.push_back(0);
	}
	r = parse_stl(huge2.data(), huge2.size());
	CHECK(r.ok && r.mesh.triangle_count() == 3);
	CHECK(r.mesh.warnings.size() == 1);

	// Zero triangles.
	std::vector<uint8_t> none = binary_stl({});
	r = parse_stl(none.data(), none.size());
	CHECK(!r.ok && r.error.find("no triangles") != std::string::npos);

	// Non-finite coordinates.
	std::vector<Tri> nan_tris = { { { 0, 0, 0, 1, 0, 0, NAN, 1, 0 } } };
	std::vector<uint8_t> nd = binary_stl(nan_tris);
	r = parse_stl(nd.data(), nd.size());
	CHECK(!r.ok && r.error.find("Triangle 0") != std::string::npos);
	std::vector<Tri> inf_tris = { { { 0, 0, 0, 1, 0, 0, 0, 1, 0 } }, { { 0, 0, 0, 1, 0, INFINITY, 0, 1, 0 } } };
	nd = binary_stl(inf_tris);
	r = parse_stl(nd.data(), nd.size());
	CHECK(!r.ok && r.error.find("Triangle 1") != std::string::npos);
	// The last float of the last triangle is checked as well.
	std::vector<Tri> last_tris = { { { 0, 0, 0, 1, 0, 0, 0, 1, NAN } } };
	nd = binary_stl(last_tris);
	CHECK(!parse_stl(nd.data(), nd.size()).ok);
	std::vector<Tri> first_tris = { { { NAN, 0, 0, 1, 0, 0, 0, 1, 0 } } };
	nd = binary_stl(first_tris);
	CHECK(!parse_stl(nd.data(), nd.size()).ok);

	// Count limit.
	StlLimits lim;
	lim.max_triangles = 1;
	CHECK(!parse_stl(d.data(), d.size(), lim).ok);
	lim.max_triangles = 2;
	CHECK(parse_stl(d.data(), d.size(), lim).ok);

	// 83 bytes that do not start with "solid" are not an STL file; an 84-byte header with count 0 is an empty one.
	std::vector<uint8_t> small(83, 0x41);
	CHECK(!parse_stl(small.data(), small.size()).ok);
	std::vector<uint8_t> exactly84(84, 0x41);
	r = parse_stl(exactly84.data(), exactly84.size());
	CHECK(!r.ok);
	// Odd sizes that do not match the declared count are still read as binary.
	std::vector<uint8_t> odd = binary_stl(tris);
	odd[80] = 5; // declares 5, holds 2
	r = parse_stl(odd.data(), odd.size());
	CHECK(r.ok && r.mesh.triangle_count() == 2 && r.mesh.warnings.size() == 1);
}

// ---- PLY ----------------------------------------------------------------------------------------

static std::string ply_header(const std::string &format, const std::string &body) {
	return "ply\nformat " + format + " 1.0\ncomment made by tests\n" + body + "end_header\n";
}

static void test_ply_ascii() {
	std::string text = ply_header("ascii",
			"element vertex 4\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\nproperty float ny\nproperty float nz\n"
			"property uchar red\nproperty uchar green\nproperty uchar blue\nproperty uchar alpha\n"
			"element face 2\nproperty list uchar int vertex_indices\n");
	text += "0 0 0 0 0 1 255 0 0 255\n";
	text += "1 0 0 0 0 1 0 255 0 128\n";
	text += "1 1 0 0 0 1 0 0 255 255\n";
	text += "0 1 0 0 0 1 51 51 51 0\n";
	text += "3 0 1 2\n3 0 2 3\n";
	std::vector<uint8_t> d = bytes_of(text);
	PlyResult r = parse_ply(d.data(), d.size());
	CHECK(r.ok);
	CHECK(r.format == "ascii");
	CHECK(r.mesh.vertex_count() == 4 && r.mesh.triangle_count() == 2);
	CHECK(r.mesh.positions[3] == 1.0f && r.mesh.positions[7] == 1.0f);
	CHECK(r.mesh.normals.size() == 12 && r.mesh.normals[2] == 1.0f && r.mesh.normals[0] == 0.0f);
	CHECK(r.mesh.colors.size() == 16);
	CHECK_NEAR(r.mesh.colors[0], 1.0, 1e-6);
	CHECK_NEAR(r.mesh.colors[1], 0.0, 1e-6);
	CHECK_NEAR(r.mesh.colors[4 + 1], 1.0, 1e-6);
	CHECK_NEAR(r.mesh.colors[4 + 3], 128.0 / 255.0, 1e-6);
	CHECK_NEAR(r.mesh.colors[8 + 2], 1.0, 1e-6);
	CHECK_NEAR(r.mesh.colors[12], 0.2, 1e-6);
	CHECK_NEAR(r.mesh.colors[12 + 3], 0.0, 1e-6);
	CHECK(r.mesh.indices == std::vector<uint32_t>({ 0, 1, 2, 0, 2, 3 }));
	CHECK(r.mesh.warnings.empty());

	// CRLF header, short names r/g/b, float colors, no alpha, no normals.
	std::string crlf = "ply\r\nformat ascii 1.0\r\nelement vertex 3\r\nproperty double x\r\nproperty double y\r\nproperty double z\r\nproperty float r\r\nproperty float g\r\nproperty float b\r\n"
					   "element face 1\r\nproperty list uchar uint vertex_index\r\nend_header\r\n"
					   "0 0 0 1.0 0.5 0\r\n1 0 0 0 0 0\r\n0 1 0 0 0 1\r\n3 0 1 2\r\n";
	d = bytes_of(crlf);
	r = parse_ply(d.data(), d.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1 && r.mesh.normals.empty());
	CHECK(r.mesh.colors.size() == 12 && r.mesh.colors[1] == 0.5f && r.mesh.colors[3] == 1.0f);

	// Quad and pentagon are fanned; a 2-corner face is skipped; extra element and extra properties are skipped.
	std::string poly = ply_header("ascii",
			"element vertex 5\nproperty float x\nproperty float y\nproperty float z\nproperty float quality\n"
			"element face 3\nproperty list uchar int vertex_indices\nproperty int flags\n"
			"element edge 2\nproperty int a\nproperty int b\n");
	poly += "0 0 0 9\n1 0 0 9\n1 1 0 9\n0 1 0 9\n0.5 2 0 9\n";
	poly += "4 0 1 2 3 7\n2 0 1 8\n5 0 1 2 3 4 6\n";
	poly += "0 1\n1 2\n";
	d = bytes_of(poly);
	r = parse_ply(d.data(), d.size());
	CHECK(r.ok);
	CHECK(r.mesh.indices == std::vector<uint32_t>({ 0, 1, 2, 0, 2, 3, 0, 1, 2, 0, 2, 3, 0, 3, 4 }));
	CHECK(r.mesh.warnings.size() == 2);
	CHECK(r.mesh.warnings[0].find("1 face(s) with fewer than three") != std::string::npos);
	CHECK(r.mesh.warnings[1].find("2 polygon(s)") != std::string::npos);

	// Faces may come first and refer to vertices read later; list of other element is skipped.
	std::string reorder = "ply\nformat ascii 1.0\nelement face 1\nproperty list uchar int vertex_indices\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nend_header\n3 0 1 2\n0 0 0\n1 0 0\n0 1 0\n";
	d = bytes_of(reorder);
	r = parse_ply(d.data(), d.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1 && r.mesh.positions[3] == 1.0f);

	// A list property on another element is skipped value by value.
	std::string lists = ply_header("ascii",
			"element vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
			"element face 1\nproperty list uchar int vertex_indices\n"
			"element extra 2\nproperty list uchar float values\nproperty int tag\n");
	lists += "0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n2 0.5 0.25 7\n0 8\n";
	d = bytes_of(lists);
	r = parse_ply(d.data(), d.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1);

	// Comments and obj_info lines anywhere in the header, upper-case-free keywords.
	std::string cm = "ply\nformat ascii 1.0\nobj_info anything 1 2\nelement vertex 3\ncomment middle\nproperty float x\nproperty float y\nproperty float z\n\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0 1 0 0 0 1 0\n3 0 1 2\n";
	d = bytes_of(cm);
	r = parse_ply(d.data(), d.size());
	CHECK(r.ok && r.mesh.triangle_count() == 1);
}

static std::vector<uint8_t> binary_ply(bool little, bool with_color) {
	std::string hdr = ply_header(little ? "binary_little_endian" : "binary_big_endian",
			std::string("element vertex 4\nproperty float x\nproperty float y\nproperty float z\n") + (with_color ? "property uchar red\nproperty uchar green\nproperty uchar blue\n" : "") +
					"element face 2\nproperty list uchar int vertex_indices\nproperty ushort mark\n");
	std::vector<uint8_t> v = bytes_of(hdr);
	const float pos[4][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0.5f } };
	for (int i = 0; i < 4; i++) {
		for (int k = 0; k < 3; k++) {
			put_f32(v, pos[i][k], little);
		}
		if (with_color) {
			v.push_back((uint8_t)(i * 60));
			v.push_back(255);
			v.push_back((uint8_t)(255 - i * 60));
		}
	}
	const int faces[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
	for (int f = 0; f < 2; f++) {
		v.push_back(3);
		for (int k = 0; k < 3; k++) {
			put_u32(v, (uint32_t)faces[f][k], little);
		}
		put_u16(v, 4660, little);
	}
	return v;
}

static void test_ply_binary() {
	for (int e = 0; e < 2; e++) {
		const bool little = e == 0;
		std::vector<uint8_t> d = binary_ply(little, true);
		PlyResult r = parse_ply(d.data(), d.size());
		CHECK(r.ok);
		CHECK(r.format == (little ? "binary_little_endian" : "binary_big_endian"));
		CHECK(r.mesh.vertex_count() == 4 && r.mesh.triangle_count() == 2);
		CHECK(r.mesh.positions[3] == 1.0f && r.mesh.positions[11] == 0.5f);
		CHECK(r.mesh.indices == std::vector<uint32_t>({ 0, 1, 2, 0, 2, 3 }));
		CHECK_NEAR(r.mesh.colors[4], 60.0 / 255.0, 1e-6);
		CHECK_NEAR(r.mesh.colors[4 + 2], 195.0 / 255.0, 1e-6);
		CHECK(r.mesh.colors[3] == 1.0f);

		d = binary_ply(little, false);
		r = parse_ply(d.data(), d.size());
		CHECK(r.ok && r.mesh.colors.empty());

		// Every truncation of the file is rejected, never read out of bounds.
		for (size_t cut = 0; cut < d.size(); cut++) {
			PlyResult t = parse_ply(d.data(), cut);
			CHECK(!t.ok);
		}
	}

	// Mixed types: int16 positions, double normals, float colors, big endian, int8/uint16 lists.
	std::string hdr = ply_header("binary_big_endian",
			"element vertex 3\nproperty short x\nproperty short y\nproperty short z\nproperty double nx\nproperty double ny\nproperty double nz\nproperty float red\nproperty float green\nproperty float blue\nproperty ushort alpha\n"
			"element face 1\nproperty list char short vertex_indices\n");
	std::vector<uint8_t> v = bytes_of(hdr);
	const int16_t pos[3][3] = { { -5, 6, 7 }, { 8, -9, 10 }, { 11, 12, -13 } };
	for (int i = 0; i < 3; i++) {
		for (int k = 0; k < 3; k++) {
			put_u16(v, (uint16_t)pos[i][k], false);
		}
		put_f64(v, 0.0, false);
		put_f64(v, -1.0, false);
		put_f64(v, 0.0, false);
		put_f32(v, 0.25f, false);
		put_f32(v, 0.5f, false);
		put_f32(v, 1.0f, false);
		put_u16(v, 32768, false);
	}
	v.push_back(3);
	put_u16(v, 0, false);
	put_u16(v, 1, false);
	put_u16(v, 2, false);
	PlyResult r = parse_ply(v.data(), v.size());
	CHECK(r.ok);
	CHECK(r.mesh.positions[0] == -5.0f && r.mesh.positions[2] == 7.0f && r.mesh.positions[3] == 8.0f && r.mesh.positions[7] == 12.0f && r.mesh.positions[8] == -13.0f);
	CHECK(r.mesh.normals[1] == -1.0f && r.mesh.normals[0] == 0.0f);
	CHECK(r.mesh.colors[0] == 0.25f && r.mesh.colors[1] == 0.5f && r.mesh.colors[2] == 1.0f);
	CHECK_NEAR(r.mesh.colors[3], 32768.0 / 65535.0, 1e-6);
}

static void test_ply_errors() {
	auto fails = [](const std::string &s, const char *needle) {
		const std::vector<uint8_t> v = bytes_of(s);
		PlyResult res = parse_ply(v.data(), v.size());
		const bool good = !res.ok && res.error.find(needle) != std::string::npos;
		if (!good) {
			std::printf("  (got: ok=%d error=[%s], wanted [%s])\n", (int)res.ok, res.error.c_str(), needle);
		}
		return good;
	};
	const std::string vtx = "element vertex 3\nproperty float x\nproperty float y\nproperty float z\n";
	const std::string face = "element face 1\nproperty list uchar int vertex_indices\n";
	const std::string pts = "0 0 0\n1 0 0\n0 1 0\n";
	CHECK(fails("", "not a PLY"));
	CHECK(fails("plx\n", "not a PLY"));
	CHECK(fails("ply", "not a PLY"));
	CHECK(fails("ply\nformat ascii 1.0\n", "incomplete"));
	CHECK(fails("ply\n" + vtx + face + "end_header\n", "no format"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nend_header\n" + pts, "no faces"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nelement face 0\nproperty list uchar int vertex_indices\nend_header\n" + pts, "no faces"));
	CHECK(fails("ply\nformat ascii 1.0\n" + face + "end_header\n3 0 1 2\n", "no \"vertex\""));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\n" + face + "end_header\n0 0\n1 0\n0 1\n3 0 1 2\n", "no x, y, z"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + "element face 1\nproperty int flags\nend_header\n" + pts + "1\n", "no vertex_indices"));
	CHECK(fails("ply\nformat weird 1.0\n" + vtx + face + "end_header\n", "format line"));
	CHECK(fails("ply\nformat\n" + vtx + face + "end_header\n", "format line"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex x\nend_header\n", "element line"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex -3\nend_header\n", "element line"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex\nend_header\n", "element line"));
	CHECK(fails("ply\nformat ascii 1.0\nproperty float x\nend_header\n", "before any element"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 1\nproperty quad x\nend_header\n", "unsupported type"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 1\nproperty float\nend_header\n", "malformed"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 1\nproperty list float int x\nend_header\n", "unsupported type"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 1\nproperty list uchar quad x\nend_header\n", "unsupported type"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 1\nproperty list uchar\nend_header\n", "unsupported type"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 1\nproperty list uchar int a b\nend_header\n", "malformed"));
	CHECK(fails("ply\nformat ascii 1.0\nbogus line\nend_header\n", "unknown line"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n0 0 0\n1 0 0\n", "too short"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n0 0 0\n1 0 x\n0 1 0\n3 0 1 2\n", "ends early or is not a number"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "3 0 1 3\n", "does not exist"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "3 0 1 -1\n", "does not exist"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "3 0 1 1.5\n", "does not exist"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "-3 0 1 2\n", "invalid length"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "3.5 0 1 2\n", "invalid length"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "3 0 1\n", "ends early"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "2 0 1\n", "no usable faces"));
	CHECK(fails("ply\nformat ascii 1.0\n" + vtx + "element face 1\nproperty list uchar int vertex_indices\nelement extra 1\nproperty list uchar int junk\nend_header\n" + pts + "3 0 1 2\n9 1 2\n", "ends early"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n1 0 1e999\n0 1 0\n3 0 1 2\n", "not a number"));

	// Absurd counts are refused before allocating (binary and ASCII).
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 4000000000\nproperty float x\nproperty float y\nproperty float z\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n", "more vertices than the limit"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nelement face 4000000000\nproperty list uchar int vertex_indices\nend_header\n" + pts, "more faces than the limit"));
	CHECK(fails("ply\nformat ascii 1.0\nelement vertex 1000000\nproperty float x\nproperty float y\nproperty float z\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n3 0 0 0\n", "too short"));
	{
		std::vector<uint8_t> v = bytes_of("ply\nformat binary_little_endian 1.0\nelement vertex 1000000\nproperty float x\nproperty float y\nproperty float z\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n");
		for (int i = 0; i < 20; i++) {
			v.push_back(0);
		}
		PlyResult r = parse_ply(v.data(), v.size());
		CHECK(!r.ok && r.error.find("too short") != std::string::npos);
	}
	// A polygon with too many corners.
	{
		PlyLimits lim;
		lim.max_polygon_corners = 3;
		const std::string txt = "ply\nformat ascii 1.0\n" + vtx + "element face 1\nproperty list uchar int vertex_indices\nend_header\n" + pts + "4 0 1 2 0\n";
		const std::vector<uint8_t> v = bytes_of(txt);
		PlyResult r = parse_ply(v.data(), v.size(), lim);
		CHECK(!r.ok && r.error.find("4 corners") != std::string::npos);
		lim.max_polygon_corners = 4;
		CHECK(parse_ply(v.data(), v.size(), lim).ok);
	}
	// Vertex and face count limits are inclusive.
	{
		const std::string txt = "ply\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "3 0 1 2\n";
		const std::vector<uint8_t> v = bytes_of(txt);
		PlyLimits lim;
		lim.max_vertices = 3;
		lim.max_faces = 1;
		CHECK(parse_ply(v.data(), v.size(), lim).ok);
		lim.max_vertices = 2;
		CHECK(!parse_ply(v.data(), v.size(), lim).ok);
		lim.max_vertices = 3;
		lim.max_faces = 0;
		CHECK(!parse_ply(v.data(), v.size(), lim).ok);
	}
	CHECK(parse_ply(nullptr, 10).error.find("not a PLY") != std::string::npos);
}

// Random garbage after a valid header never crashes (run under ASan/UBSan).
static void test_ply_stl_fuzz() {
	uint32_t seed = 12345;
	auto rnd = [&seed]() {
		seed = seed * 1664525u + 1013904223u;
		return seed >> 8;
	};
	std::vector<uint8_t> base_ply = binary_ply(true, true);
	std::vector<uint8_t> base_stl = binary_stl({ { { 0, 0, 0, 1, 0, 0, 0, 1, 0 } }, { { 1, 2, 3, 4, 5, 6, 7, 8, 9 } } });
	std::vector<uint8_t> base_txt = bytes_of(ASCII_STL);
	for (int it = 0; it < 3000; it++) {
		for (const std::vector<uint8_t> *base : { &base_ply, &base_stl, &base_txt }) {
			std::vector<uint8_t> d = *base;
			const int flips = 1 + (int)(rnd() % 6);
			for (int k = 0; k < flips; k++) {
				d[rnd() % d.size()] = (uint8_t)rnd();
			}
			if (rnd() % 4 == 0) {
				d.resize(rnd() % (d.size() + 1));
			}
			PlyResult p = parse_ply(d.data(), d.size());
			if (p.ok) {
				std::string err;
				CHECK(validate_mesh(p.mesh, err));
			}
			StlResult s = parse_stl(d.data(), d.size());
			if (s.ok) {
				std::string err;
				CHECK(validate_mesh(s.mesh, err));
				CHECK(s.mesh.triangle_count() > 0);
			}
		}
	}
}

// Cases added after mutation testing showed that deliberately broken variants of the readers
// (type aliases, signed reads, boundary checks, error paths) were not noticed by the tests above.
static void test_reader_gaps() {
	// --- STL detection boundaries
	{
		const uint8_t four[4] = { 's', 'o', 'l', 'i' };
		StlResult r = parse_stl(four, 4);
		CHECK(!r.ok);
		CHECK_EQ_STR(r.error, "The file is too small to be an STL file.");
		const uint8_t five[5] = { 's', 'o', 'l', 'i', 'd' };
		r = parse_stl(five, 5);
		CHECK(!r.ok && r.error.find("no triangles") != std::string::npos);
		// Exactly 84 bytes, header text says "solid", declared triangle count 0: the size rule makes it binary.
		std::vector<uint8_t> h(84, 0);
		std::memcpy(h.data(), "solid x", 7);
		r = parse_stl(h.data(), h.size());
		CHECK(!r.ok && r.binary && r.error.find("no triangles") != std::string::npos);
	}

	auto run = [](const std::string &s) {
		const std::vector<uint8_t> v = bytes_of(s);
		return parse_ply(v.data(), v.size());
	};
	auto run_bytes = [](const std::vector<uint8_t> &v) { return parse_ply(v.data(), v.size()); };
	const std::string pts = "0 0 0\n1 0 0\n0 1 0\n";
	const std::string vtx = "element vertex 3\nproperty float x\nproperty float y\nproperty float z\n";
	const std::string face = "element face 1\nproperty list uchar int vertex_indices\n";

	// --- every accepted type name, including the sized aliases
	{
		PlyResult r = run(ply_header("ascii",
				"element vertex 3\nproperty float32 x\nproperty float64 y\nproperty float z\nproperty int8 a\nproperty uint8 b\nproperty int16 c\nproperty uint16 d\nproperty int32 e\nproperty uint32 f\nproperty double g\nproperty char h\nproperty uchar i\nproperty short j\nproperty ushort k\nproperty int l\nproperty uint m\n"
				"element face 1\nproperty list uint8 int32 vertex_indices\n") +
				"0 0 0 1 2 3 4 5 6 7 8 9 10 11 12 13\n1 0 0 1 2 3 4 5 6 7 8 9 10 11 12 13\n0 1 0 1 2 3 4 5 6 7 8 9 10 11 12 13\n3 0 1 2\n");
		CHECK(r.ok && r.mesh.triangle_count() == 1);
		CHECK(r.ok && r.mesh.positions[3] == 1.0f && r.mesh.positions[7] == 1.0f);
	}

	// --- signed integer reads, both byte orders: x = int -7, y = short -300, z = char -5
	for (int endian = 0; endian < 2; endian++) {
		const bool little = endian == 0;
		std::string hdr = ply_header(little ? "binary_little_endian" : "binary_big_endian",
				"element vertex 3\nproperty int x\nproperty short y\nproperty char z\nelement face 1\nproperty list uchar int vertex_indices\n");
		std::vector<uint8_t> v = bytes_of(hdr);
		for (int i = 0; i < 3; i++) {
			put_u32(v, (uint32_t)(int32_t)(-7 - i), little);
			put_u16(v, (uint16_t)(int16_t)(-300 - i), little);
			v.push_back((uint8_t)(int8_t)(-5 - i));
		}
		v.push_back(3);
		put_u32(v, 0, little);
		put_u32(v, 1, little);
		put_u32(v, 2, little);
		PlyResult r = run_bytes(v);
		CHECK(r.ok && r.mesh.vertex_count() == 3);
		if (r.ok && r.mesh.vertex_count() == 3) {
			for (int i = 0; i < 3; i++) {
				CHECK(r.mesh.positions[i * 3] == (float)(-7 - i));
				CHECK(r.mesh.positions[i * 3 + 1] == (float)(-300 - i));
				CHECK(r.mesh.positions[i * 3 + 2] == (float)(-5 - i));
			}
		}
	}

	// --- a list property that happens to be named "x" is not the coordinate
	{
		PlyResult r = run(ply_header("ascii", "element vertex 3\nproperty list uchar uchar x\nproperty float x\nproperty float y\nproperty float z\n" + face) +
				"0 1 2 3\n0 4 5 6\n0 7 8 9\n3 0 1 2\n");
		CHECK(r.ok);
		if (r.ok) {
			CHECK(r.mesh.positions[0] == 1.0f && r.mesh.positions[1] == 2.0f && r.mesh.positions[2] == 3.0f);
			CHECK(r.mesh.positions[3] == 4.0f && r.mesh.positions[8] == 9.0f);
		}
	}

	// --- header limits and magic line
	{
		std::string many = "ply\nformat ascii 1.0\n";
		for (int i = 0; i < 100001; i++) {
			many += "comment x\n";
		}
		many += vtx + face + "end_header\n" + pts + "3 0 1 2\n";
		PlyResult r = run(many);
		CHECK(!r.ok && r.error.find("incomplete") != std::string::npos);

		std::string fewer = "ply\nformat ascii 1.0\n";
		for (int i = 0; i < 50000; i++) {
			fewer += "comment x\n";
		}
		fewer += vtx + face + "end_header\n" + pts + "3 0 1 2\n";
		CHECK(run(fewer).ok);

		r = run("plyx\nformat ascii 1.0\n" + vtx + face + "end_header\n" + pts + "3 0 1 2\n");
		CHECK(!r.ok && r.error.find("not a PLY") != std::string::npos);

		r = run(ply_header("ascii", "bogus 1\n" + vtx + face) + pts + "3 0 1 2\n");
		CHECK_EQ_STR(r.error, "The PLY header has an unknown line starting with \"bogus\".");
	}

	// --- normals need all three components; colours may mix property types
	{
		PlyResult r = run(ply_header("ascii", "element vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\n" + face) +
				"0 0 0 1\n1 0 0 1\n0 1 0 1\n3 0 1 2\n");
		CHECK(r.ok && r.mesh.normals.empty());

		r = run(ply_header("ascii", "element vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty uchar red\nproperty ushort green\nproperty float blue\n" + face) +
				"0 0 0 255 65535 1\n1 0 0 255 65535 1\n0 1 0 255 65535 1\n3 0 1 2\n");
		CHECK(r.ok && r.mesh.colors.size() == 12);
		if (r.ok && r.mesh.colors.size() == 12) {
			CHECK_NEAR(r.mesh.colors[0], 1.0, 1e-6);
			CHECK_NEAR(r.mesh.colors[1], 1.0, 1e-6);
			CHECK_NEAR(r.mesh.colors[2], 1.0, 1e-6);
			CHECK_NEAR(r.mesh.colors[3], 1.0, 1e-6);
		}
	}

	// --- announced counts are checked against the data that is really left
	{
		// Binary: an element made only of empty lists needs one byte per record (the count), not the item size.
		std::vector<uint8_t> v = bytes_of(ply_header("binary_little_endian", vtx + face + "element tag 10\nproperty list uchar float w\n"));
		for (int i = 0; i < 9; i++) {
			put_f32(v, (float)(i % 2));
		}
		v.push_back(3);
		put_u32(v, 0);
		put_u32(v, 1);
		put_u32(v, 2);
		for (int i = 0; i < 10; i++) {
			v.push_back(0);
		}
		PlyResult r = run_bytes(v);
		CHECK(r.ok && r.mesh.triangle_count() == 1);

		// ASCII: the room left for the second element is measured from where the first one ended.
		r = run(ply_header("ascii", vtx + "element face 10\nproperty list uchar int vertex_indices\n") + pts + "3 0 1 2\n");
		CHECK(!r.ok && r.error.find("too short") != std::string::npos);

		// An absurd list length is rejected as such, before any face logic.
		r = run(ply_header("ascii", vtx + face) + pts + "2000000000 0 1 2\n");
		CHECK(!r.ok && r.error.find("invalid length") != std::string::npos);
	}

	// --- vertex index boundaries
	{
		PlyResult r = run(ply_header("ascii", vtx + face) + pts + "3 0 1 3\n");
		CHECK(!r.ok && r.error.find("refers to vertex 3") != std::string::npos);
		r = run(ply_header("ascii", vtx + face) + pts + "3 0 1 -1\n");
		CHECK(!r.ok && r.error.find("refers to vertex -1") != std::string::npos);
		r = run(ply_header("ascii", vtx + face) + pts + "3 0 1 2\n");
		CHECK(r.ok);
	}

	// --- a binary file with a NaN coordinate is refused by the final validation
	{
		std::vector<uint8_t> v = bytes_of(ply_header("binary_little_endian", vtx + face));
		put_f32(v, std::nanf(""));
		put_f32(v, 0);
		put_f32(v, 0);
		for (int i = 0; i < 6; i++) {
			put_f32(v, (float)(i % 2));
		}
		v.push_back(3);
		put_u32(v, 0);
		put_u32(v, 1);
		put_u32(v, 2);
		PlyResult r = run_bytes(v);
		CHECK(!r.ok && r.error.find("not a finite number") != std::string::npos);
	}
}

// Second batch from mutation testing: number-parsing limits, byte order of wide reads, normals
// with an x component, welding with per-vertex colours, and a read that must stay inside the buffer.
static void test_reader_gaps2() {
	auto pd = [](const std::string &t, double &out) { return parse_double(t.data(), t.data() + t.size(), out); };
	auto pi = [](const std::string &t, int64_t &out) { return parse_int64(t.data(), t.data() + t.size(), out); };
	double d = 0;
	CHECK(pd("1e308", d) && d == 1e308);
	CHECK(!pd("1e350", d)); // finite only after the multiplication, so the final check must refuse it
	CHECK(!pd("12345678901234567890e300", d));
	int64_t n = 0;
	CHECK(pi("9223372036854775807", n) && n == INT64_MAX);
	CHECK(!pi("19999999999999999999", n)); // would wrap around an unsigned 64-bit accumulator
	CHECK(!pi("-19999999999999999999", n));
	CHECK(!pi("18446744073709551616", n));

	{
		const std::string t = "ab\ncd";
		TextReader rd(t.data(), t.data() + t.size());
		CHECK(rd.remaining() == 5);
		rd.skip_line();
		CHECK(rd.remaining() == 2); // the newline is consumed with the line
		rd.skip_line();
		CHECK(rd.remaining() == 0);
	}

	// Wide reads in both byte orders.
	for (int endian = 0; endian < 2; endian++) {
		const bool little = endian == 0;
		std::vector<uint8_t> v;
		put_u16(v, 0x1234, little);
		CHECK(read_u16(v.data(), little) == 0x1234);
		std::vector<uint8_t> w;
		put_f64(w, 1024.125, little);
		put_f64(w, -2.25, little);
		CHECK(read_f64(w.data(), little) == 1024.125);
		CHECK(read_f64(w.data() + 8, little) == -2.25);

		// Through the PLY reader: double coordinates
		std::string hdr = ply_header(little ? "binary_little_endian" : "binary_big_endian",
				"element vertex 3\nproperty double x\nproperty double y\nproperty double z\nelement face 1\nproperty list uchar uchar vertex_indices\n");
		std::vector<uint8_t> f = bytes_of(hdr);
		const double pts[3][3] = { { 1.5, -2.25, 1024.125 }, { 3.0, 4.5, -8.0 }, { 0.5, 0.25, 0.125 } };
		for (int i = 0; i < 3; i++) {
			for (int k = 0; k < 3; k++) {
				put_f64(f, pts[i][k], little);
			}
		}
		f.push_back(3);
		f.push_back(0);
		f.push_back(1);
		f.push_back(2);
		PlyResult r = parse_ply(f.data(), f.size());
		CHECK(r.ok && r.mesh.vertex_count() == 3);
		if (r.ok && r.mesh.vertex_count() == 3) {
			for (int i = 0; i < 3; i++) {
				for (int k = 0; k < 3; k++) {
					CHECK(r.mesh.positions[i * 3 + k] == (float)pts[i][k]);
				}
			}
		}
	}

	// A triangle in the YZ plane faces +X (counter-clockwise seen from +X).
	{
		MeshData m;
		m.positions = { 0, 0, 0, 0, 1, 0, 0, 0, 1 };
		m.indices = { 0, 1, 2 };
		const MeshData flat = make_flat_shaded(m);
		CHECK(flat.normals.size() == 9);
		for (int k = 0; k < 3 && flat.normals.size() == 9; k++) {
			CHECK_NEAR(flat.normals[k * 3], 1.0, 1e-6);
			CHECK_NEAR(flat.normals[k * 3 + 1], 0.0, 1e-6);
			CHECK_NEAR(flat.normals[k * 3 + 2], 0.0, 1e-6);
		}
		MeshData sm = m;
		compute_smooth_normals(sm);
		CHECK(sm.normals.size() == 9);
		for (int k = 0; k < 3 && sm.normals.size() == 9; k++) {
			CHECK_NEAR(sm.normals[k * 3], 1.0, 1e-6);
			CHECK_NEAR(sm.normals[k * 3 + 1], 0.0, 1e-6);
			CHECK_NEAR(sm.normals[k * 3 + 2], 0.0, 1e-6);
		}
	}

	// Welding keeps each vertex's own colour.
	{
		MeshData m;
		m.positions = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
		m.colors = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1 };
		m.indices = { 0, 1, 2 };
		const MeshData w = weld_vertices(m);
		CHECK(w.vertex_count() == 3 && w.colors.size() == 12);
		if (w.colors.size() == 12) {
			for (int i = 0; i < 12; i++) {
				CHECK(w.colors[i] == m.colors[i]);
			}
		}
	}

	// Leading white space leaves only four bytes for "solid": the check must not read past the end.
	{
		const std::vector<uint8_t> v = bytes_of("   soli");
		StlResult r = parse_stl(v.data(), v.size());
		CHECK(!r.ok);
	}
}

int main() {
	test_parse_double();
	test_parse_int();
	test_text_reader();
	test_mesh_ops();
	test_stl_ascii();
	test_stl_binary();
	test_ply_ascii();
	test_ply_binary();
	test_ply_errors();
	test_reader_gaps();
	test_reader_gaps2();
	test_ply_stl_fuzz();
	return finish("test_mesh_stl_ply");
}
