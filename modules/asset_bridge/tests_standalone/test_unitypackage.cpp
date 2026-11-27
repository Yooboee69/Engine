/**************************************************************************/
/*  test_unitypackage.cpp                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone test (no engine needed), from modules/asset_bridge:
//   g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -DHAVE_ZLIB -I. -Itests_standalone
//       tests_standalone/test_unitypackage.cpp -lz -o t && ./t
// (-DHAVE_ZLIB / -lz only enable the real-gzip checks; without them those are skipped.)
//
// The fixtures were written by Python's tarfile (see gen_fixture.py), an independent tar writer.

#include "fixture_unitypackage.h"
#include "test_util.h"
#include "unitypackage_core.h"

#ifdef HAVE_ZLIB
#include <zlib.h>
#endif

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using namespace AssetBridge;

static bool has_warning(const std::vector<std::string> &p_warnings, const std::string &p_part) {
	for (const std::string &w : p_warnings) {
		if (w.find(p_part) != std::string::npos) {
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------
// Test-side tar writer (used for hostile archives; the happy paths use the Python fixtures).

struct TarEntry {
	TarEntry() {}
	TarEntry(const std::string &p_name, const std::string &p_data) :
			name(p_name), data(p_data) {}
	std::string name;
	std::string data;
	char type = '0';
	bool bad_checksum = false;
	int64_t size_override = -1; // written into the header instead of data.size()
	bool base256_size = false;
	std::string prefix; // ustar prefix field
	std::string size_raw; // exact bytes for the 12-byte size field (overrides the number)
	bool checksum_space_nul = false; // write the checksum terminator as " \0" instead of "\0 "
};

static void put_octal(uint8_t *p_dst, size_t p_len, uint64_t p_value) {
	// p_len - 1 digits then NUL
	for (size_t i = 0; i + 1 < p_len; i++) {
		p_dst[p_len - 2 - i] = (uint8_t)('0' + (p_value & 7));
		p_value >>= 3;
	}
	p_dst[p_len - 1] = 0;
}

static std::vector<uint8_t> make_tar(const std::vector<TarEntry> &p_entries, bool p_terminate = true) {
	std::vector<uint8_t> tar;
	for (const TarEntry &e : p_entries) {
		uint8_t h[512];
		std::memset(h, 0, sizeof(h));
		std::memcpy(h, e.name.data(), std::min<size_t>(e.name.size(), 100));
		std::memcpy(h + 345, e.prefix.data(), std::min<size_t>(e.prefix.size(), 155));
		put_octal(h + 100, 8, 0644);
		put_octal(h + 108, 8, 0);
		put_octal(h + 116, 8, 0);
		const uint64_t size = e.size_override >= 0 ? (uint64_t)e.size_override : e.data.size();
		if (e.base256_size) {
			h[124] = 0x80;
			for (int i = 0; i < 8; i++) {
				h[135 - i] = (uint8_t)(size >> (8 * i));
			}
		} else {
			put_octal(h + 124, 12, size);
		}
		if (!e.size_raw.empty()) {
			std::memset(h + 124, 0, 12);
			std::memcpy(h + 124, e.size_raw.data(), std::min<size_t>(e.size_raw.size(), 12));
		}
		put_octal(h + 136, 12, 0);
		h[156] = (uint8_t)e.type;
		std::memcpy(h + 257, "ustar", 5);
		std::memcpy(h + 263, "00", 2);
		std::memset(h + 148, ' ', 8);
		uint64_t sum = 0;
		for (int i = 0; i < 512; i++) {
			sum += h[i];
		}
		if (e.bad_checksum) {
			sum += 7;
		}
		put_octal(h + 148, 7, sum);
		if (e.checksum_space_nul) {
			h[154] = ' ';
			h[155] = 0;
		} else {
			h[154] = 0;
			h[155] = ' ';
		}
		tar.insert(tar.end(), h, h + 512);
		tar.insert(tar.end(), e.data.begin(), e.data.end());
		tar.resize((tar.size() + 511) / 512 * 512, 0);
	}
	if (p_terminate) {
		tar.resize(tar.size() + 1024, 0);
	}
	return tar;
}

static const char *G1 = "11111111111111111111111111111111";
static const char *G2 = "22222222222222222222222222222222";
static const char *G3 = "33333333333333333333333333333333";

static std::vector<TarEntry> asset(const std::string &p_guid, const std::string &p_path, const std::string &p_data = "x", bool p_with_meta = true) {
	std::vector<TarEntry> v;
	v.push_back({ p_guid + "/asset", p_data });
	if (p_with_meta) {
		v.push_back({ p_guid + "/asset.meta", "guid: " + p_guid + "\n" });
	}
	v.push_back({ p_guid + "/pathname", p_path });
	return v;
}

static std::vector<TarEntry> cat(std::vector<TarEntry> a, const std::vector<TarEntry> &b) {
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

static std::vector<uint8_t> bytes_of(const unsigned char *p_data, size_t p_size) {
	return std::vector<uint8_t>(p_data, p_data + p_size);
}

// ---------------------------------------------------------------------------------------------

static void check_python_fixture(const PackageContents &c, const char *p_label) {
	std::printf("  fixture: %s\n", p_label);
	CHECK(c.error.empty());
	CHECK(c.assets.size() == 5);
	if (c.assets.size() != 5) {
		return;
	}
	const std::string long_path = std::string(FIXTURE_LONG_DIR) + "/rock.png";
	CHECK_EQ_STR(c.assets[0].path, "Assets/Models");
	CHECK(c.assets[0].is_folder);
	CHECK(!c.assets[0].has_data);
	CHECK_EQ_STR(c.assets[0].guid, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
	CHECK_EQ_STR(c.assets[0].meta, "foldermeta");

	CHECK_EQ_STR(c.assets[1].path, "Assets/Models/Caf\xc3\xa9.fbx");
	CHECK_EQ_STR(c.assets[1].guid, "cccccccccccccccccccccccccccccccc");
	CHECK(c.assets[1].has_data && c.assets[1].data_size == 4);
	CHECK(c.assets[1].has_data && std::memcmp(c.data_of(c.assets[1]), "CAFE", 4) == 0);

	CHECK_EQ_STR(c.assets[2].path, "Assets/Models/tree.fbx");
	CHECK_EQ_STR(c.assets[2].guid, "0123456789abcdef0123456789abcdef");
	CHECK(!c.assets[2].is_folder);
	CHECK(c.assets[2].data_size == 768);
	if (c.assets[2].has_data && c.assets[2].data_size == 768) {
		bool same = true;
		const uint8_t *d = c.data_of(c.assets[2]);
		for (int i = 0; i < 768; i++) {
			same = same && d[i] == (uint8_t)(i % 256);
		}
		CHECK(same);
	}
	CHECK_EQ_STR(c.assets[2].meta, "fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcdef\n");

	CHECK_EQ_STR(c.assets[3].path, long_path); // longer than the 100 bytes of a plain tar name
	CHECK(long_path.size() > 100);
	CHECK_EQ_STR(c.assets[3].guid, "fedcba9876543210fedcba9876543210");
	CHECK(c.assets[3].data_size == 3 && std::memcmp(c.data_of(c.assets[3]), "PNG", 3) == 0);
	CHECK_EQ_STR(c.assets[3].meta, "meta2");

	CHECK_EQ_STR(c.assets[4].path, "Assets/Upper.txt");
	CHECK_EQ_STR(c.assets[4].guid, "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"); // upper-case directory name is normalised
	CHECK(c.assets[4].data_size == 5 && std::memcmp(c.data_of(c.assets[4]), "UPPER", 5) == 0);
	CHECK(c.assets[4].meta.empty());

	CHECK(has_warning(c.warnings, "1 archive entry did not look like Unity package content"));
	CHECK(c.warnings.size() == 1);
}

#ifdef HAVE_ZLIB
static bool zlib_gunzip(const uint8_t *p_in, size_t p_size, uint64_t p_max_out, std::vector<uint8_t> &r_out, std::string &r_error) {
	z_stream s;
	std::memset(&s, 0, sizeof(s));
	if (inflateInit2(&s, 16 + MAX_WBITS) != Z_OK) {
		r_error = "inflateInit2 failed";
		return false;
	}
	s.next_in = const_cast<Bytef *>(p_in);
	s.avail_in = (uInt)p_size;
	uint8_t buf[4096];
	int rc = Z_OK;
	while (rc == Z_OK) {
		s.next_out = buf;
		s.avail_out = sizeof(buf);
		rc = inflate(&s, Z_NO_FLUSH);
		if (rc != Z_OK && rc != Z_STREAM_END) {
			break;
		}
		r_out.insert(r_out.end(), buf, buf + (sizeof(buf) - s.avail_out));
		if (r_out.size() > p_max_out) {
			inflateEnd(&s);
			r_error = "output too large";
			return false;
		}
	}
	inflateEnd(&s);
	if (rc != Z_STREAM_END) {
		r_error = "inflate error " + std::to_string(rc);
		return false;
	}
	return true;
}
#endif

static void test_sanitize() {
	std::string out;
	bool changed = false;
	CHECK(sanitize_relative_path("Assets/a/b.png", out, changed) && out == "Assets/a/b.png" && !changed);
	CHECK(sanitize_relative_path("Assets\\a\\b.png", out, changed) && out == "Assets/a/b.png");
	CHECK(sanitize_relative_path("./Assets//a/./b.png", out, changed) && out == "Assets/a/b.png");
	CHECK(!sanitize_relative_path("", out, changed));
	CHECK(!sanitize_relative_path("/etc/passwd", out, changed));
	CHECK(!sanitize_relative_path("\\windows\\x", out, changed));
	CHECK(!sanitize_relative_path("C:\\x", out, changed));
	CHECK(!sanitize_relative_path("c:/x", out, changed));
	CHECK(!sanitize_relative_path("../x", out, changed));
	CHECK(!sanitize_relative_path("Assets/../../x", out, changed));
	CHECK(!sanitize_relative_path("Assets/..", out, changed));
	CHECK(!sanitize_relative_path("a\\..\\b", out, changed));
	CHECK(!sanitize_relative_path("Assets/a\x01" "b", out, changed));
	CHECK(!sanitize_relative_path(std::string("a/b\0c", 5), out, changed));
	CHECK(!sanitize_relative_path("a/b\x7f", out, changed));
	CHECK(!sanitize_relative_path("a\x1f" "b", out, changed));
	CHECK(sanitize_relative_path("a b", out, changed) && out == "a b"); // 0x20 is allowed
	CHECK(!sanitize_relative_path(std::string(1025, 'a'), out, changed));
	CHECK(sanitize_relative_path(std::string(1024, 'a'), out, changed));
	CHECK(!sanitize_relative_path("/", out, changed));
	CHECK(!sanitize_relative_path("./", out, changed));
	CHECK(sanitize_relative_path("Assets/a:b*c?d\"e<f>g|h.txt", out, changed) && out == "Assets/a_b_c_d_e_f_g_h.txt" && changed);
	CHECK(sanitize_relative_path("Assets/name.. ", out, changed) && out == "Assets/name" && changed);
	CHECK(!sanitize_relative_path("Assets/. ", out, changed)); // part becomes empty
	CHECK(sanitize_relative_path("a..b/c", out, changed) && out == "a..b/c"); // ".." inside a name is fine
	CHECK(sanitize_relative_path("Assets/Caf\xc3\xa9.fbx", out, changed) && out == "Assets/Caf\xc3\xa9.fbx");
	CHECK(!sanitize_relative_path("x:y", out, changed)); // colon at index 1 looks like a drive letter
	CHECK(sanitize_relative_path("xx:y", out, changed) && out == "xx_y" && changed); // any other colon is only renamed
}

static void test_fixtures() {
	check_python_fixture(read_unitypackage_tar(bytes_of(FIX_PAX_TAR, FIX_PAX_TAR_SIZE)), "PAX tar");
	check_python_fixture(read_unitypackage_tar(bytes_of(FIX_GNU_TAR, FIX_GNU_TAR_SIZE)), "GNU tar");
	// Without a decompressor a gzip file is refused, not misread.
	PackageContents c = read_unitypackage(bytes_of(FIX_PAX_TGZ, FIX_PAX_TGZ_SIZE), GunzipFn());
	CHECK(!c.error.empty() && c.assets.empty());
	// An uncompressed tar passed to read_unitypackage works without a decompressor.
	c = read_unitypackage(bytes_of(FIX_PAX_TAR, FIX_PAX_TAR_SIZE), GunzipFn());
	check_python_fixture(c, "plain tar via read_unitypackage");
#ifdef HAVE_ZLIB
	c = read_unitypackage(bytes_of(FIX_PAX_TGZ, FIX_PAX_TGZ_SIZE), zlib_gunzip);
	check_python_fixture(c, "gzip + PAX tar via zlib");
	// Corrupt gzip body.
	std::vector<uint8_t> bad = bytes_of(FIX_PAX_TGZ, FIX_PAX_TGZ_SIZE);
	bad[bad.size() / 2] ^= 0xFF;
	bad[bad.size() / 2 + 1] ^= 0xFF;
	c = read_unitypackage(bad, zlib_gunzip);
	CHECK(!c.error.empty());
	CHECK(c.assets.empty());
	// Size cap is passed to the decompressor: a limit below the real size fails cleanly.
	PackageLimits tiny;
	tiny.max_total_bytes = 1000;
	c = read_unitypackage(bytes_of(FIX_PAX_TGZ, FIX_PAX_TGZ_SIZE), zlib_gunzip, tiny);
	CHECK(!c.error.empty());
	CHECK(c.error.find("decompress") != std::string::npos); // refused by the decompressor limit, not later by the tar parser
	// Truncated gzip.
	std::vector<uint8_t> cut = bytes_of(FIX_PAX_TGZ, FIX_PAX_TGZ_SIZE);
	cut.resize(cut.size() / 2);
	c = read_unitypackage(cut, zlib_gunzip);
	CHECK(!c.error.empty());
#else
	std::printf("  (zlib checks skipped)\n");
#endif
}

static void test_hostile() {
	// Unsafe pathnames are skipped with a warning; the good one survives.
	{
		std::vector<TarEntry> e = asset(G1, "Assets/ok.png");
		e = cat(e, asset(G2, "../../evil.txt"));
		e = cat(e, asset(G3, "/etc/passwd"));
		e = cat(e, asset("44444444444444444444444444444444", "C:\\Windows\\x.dll"));
		e = cat(e, asset("55555555555555555555555555555555", ""));
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty());
		CHECK(c.assets.size() == 1);
		CHECK(c.assets.size() == 1 && c.assets[0].path == "Assets/ok.png");
		int unsafe = 0;
		for (const std::string &w : c.warnings) {
			if (w.find("unsafe or empty pathname") != std::string::npos) {
				unsafe++;
			}
		}
		CHECK(unsafe == 4);
	}
	// Backslashes and odd characters are repaired and reported.
	{
		PackageContents c = read_unitypackage_tar(make_tar(asset(G1, "Assets\\sub\\a:b.png\r\n00")));
		CHECK(c.assets.size() == 1);
		CHECK(c.assets.size() == 1 && c.assets[0].path == "Assets/sub/a_b.png");
		CHECK(has_warning(c.warnings, "not allowed in file names"));
	}
	// Missing pathname.
	{
		std::vector<TarEntry> e;
		e.push_back({ std::string(G1) + "/asset", "data" });
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.assets.empty() && c.error.empty());
		CHECK(has_warning(c.warnings, "has no pathname"));
	}
	// Names that are not "<guid>/<file>" are ignored; "<guid>/../x" is unsafe.
	{
		std::vector<TarEntry> e = asset(G1, "Assets/ok.png");
		e.push_back({ "../x/asset", "boo" });
		e.push_back({ "not-a-guid/asset", "boo" });
		e.push_back({ std::string(G2) + "/../asset", "boo" });
		e.push_back({ std::string(G2) + "/sub/asset", "boo" });
		e.push_back({ "plain.txt", "boo" });
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1);
		CHECK(has_warning(c.warnings, "unsafe name"));
		CHECK(has_warning(c.warnings, "did not look like Unity package content"));
	}
	// ustar prefix field: "<prefix>/<name>" is the real name.
	{
		std::vector<TarEntry> e;
		e.push_back({ "asset", "pfx" });
		e.back().prefix = G1;
		e.push_back({ "pathname", "Assets/prefixed.bin" });
		e.back().prefix = G1;
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1);
		CHECK(c.assets.size() == 1 && c.assets[0].guid == G1 && c.assets[0].data_size == 3);
	}
	// A valid GNU base-256 size field is understood (not only rejected when huge).
	{
		std::vector<TarEntry> e = asset(G1, "Assets/b256.bin", "abc");
		e[0].base256_size = true;
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1);
		CHECK(c.assets.size() == 1 && c.assets[0].data_size == 3 && std::memcmp(c.data_of(c.assets[0]), "abc", 3) == 0);
	}
	// Leading "./" is accepted.
	{
		std::vector<TarEntry> e;
		for (TarEntry t : asset(G1, "Assets/dot.png")) {
			t.name = "./" + t.name;
			e.push_back(t);
		}
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1);
	}
	// Duplicate paths ignoring case.
	{
		PackageContents c = read_unitypackage_tar(make_tar(cat(asset(G1, "Assets/Tex.png"), asset(G2, "Assets/tex.PNG"))));
		CHECK(c.assets.size() == 2);
		CHECK(has_warning(c.warnings, "same path"));
	}
	// Links and devices are skipped and reported; directories are silent.
	{
		std::vector<TarEntry> e = asset(G1, "Assets/ok.png");
		TarEntry link;
		link.name = std::string(G2) + "/asset";
		link.type = '2';
		e.push_back(link);
		TarEntry dir;
		dir.name = std::string(G3) + "/";
		dir.type = '5';
		e.push_back(dir);
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1);
		CHECK(has_warning(c.warnings, "1 archive entry of an unsupported kind"));
		CHECK(c.warnings.size() == 1);
		TarEntry link2 = link;
		link2.name = std::string(G3) + "/pathname";
		e.push_back(link2);
		c = read_unitypackage_tar(make_tar(e));
		CHECK(has_warning(c.warnings, "2 archive entries of an unsupported kind"));
	}
	// Empty input, only zero blocks, missing terminator.
	{
		PackageContents c = read_unitypackage_tar(std::vector<uint8_t>());
		CHECK(c.error.empty() && c.assets.empty());
		c = read_unitypackage_tar(std::vector<uint8_t>(1024, 0));
		CHECK(c.error.empty() && c.assets.empty());
		c = read_unitypackage_tar(make_tar(asset(G1, "Assets/a.png"), false));
		CHECK(c.error.empty() && c.assets.size() == 1);
	}
	// Corruption: bad checksum, truncated header, truncated data, lying size, junk.
	{
		std::vector<TarEntry> e = asset(G1, "Assets/a.png");
		e[0].bad_checksum = true;
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(!c.error.empty() && c.assets.empty());
		CHECK(c.error.find("checksum") != std::string::npos);

		std::vector<uint8_t> good = make_tar(asset(G1, "Assets/a.png", std::string(2000, 'z')));
		std::vector<uint8_t> cut(good.begin(), good.begin() + 512 + 700); // header + part of the data
		c = read_unitypackage_tar(cut);
		CHECK(!c.error.empty() && c.assets.empty());
		CHECK(c.error.find("truncated") != std::string::npos);
		std::vector<uint8_t> partial(good.begin(), good.begin() + 300); // partial header
		c = read_unitypackage_tar(partial);
		CHECK(!c.error.empty());

		e = asset(G1, "Assets/a.png", "tiny");
		e[0].size_override = 100000; // claims far more than exists
		c = read_unitypackage_tar(make_tar(e));
		CHECK(!c.error.empty() && c.assets.empty());
		e[0].size_override = (int64_t)0x7FFFFFFFFFFFFFFFLL;
		e[0].base256_size = true;
		c = read_unitypackage_tar(make_tar(e));
		CHECK(!c.error.empty() && c.assets.empty());

		std::vector<uint8_t> junk(2048, 0x41);
		c = read_unitypackage_tar(junk);
		CHECK(!c.error.empty());
	}
	// Size field details: negative base-256 and non-octal digits are refused; a checksum terminated
	// with space + NUL (written by some tools) is accepted.
	{
		std::vector<TarEntry> e = asset(G1, "Assets/a.png", "abcde");
		e[0].size_raw = std::string("\xC0\0\0\0\0\0\0\0\0\0\0\x05", 12); // sign bit set, value 5
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(!c.error.empty() && c.assets.empty());
		e = asset(G1, "Assets/a.png", "abcde");
		e[0].size_raw = std::string("00000000008\0", 12); // '8' is not an octal digit
		c = read_unitypackage_tar(make_tar(e));
		CHECK(!c.error.empty() && c.assets.empty());
		e = asset(G1, "Assets/a.png", "abcde");
		e[0].size_raw = std::string("\x80\0\0\0\0\0\0\0\0\0\0\x05", 12); // positive base-256 5
		c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1 && c.assets[0].data_size == 5);
		e = asset(G1, "Assets/a.png", "abcde");
		for (TarEntry &t : e) {
			t.checksum_space_nul = true;
		}
		c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1);
	}
	// Special records (GNU long name / link, pax extended and global headers) are skipped without
	// affecting the entries around them.
	{
		std::vector<TarEntry> e;
		TarEntry g;
		g.name = "pax_global_header";
		g.type = 'g';
		g.data = "52 comment=made by a test\n";
		e.push_back(g);
		TarEntry lname;
		lname.name = "././@LongLink";
		lname.type = 'L';
		lname.data = std::string(300, 'n');
		e.push_back(lname);
		TarEntry lk;
		lk.name = "././@LongLink";
		lk.type = 'K';
		lk.data = std::string(20, 'k');
		e.push_back(lk);
		TarEntry px;
		px.name = "PaxHeader/x";
		px.type = 'x';
		px.data = "30 path=Assets/not/used.png\n";
		e.push_back(px);
		e = cat(e, asset(G1, "Assets/real.png", "data"));
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() && c.assets.size() == 1);
		CHECK(c.assets.size() == 1 && c.assets[0].path == "Assets/real.png");
		CHECK(c.warnings.empty());
	}
	// Limits.
	{
		PackageLimits lim;
		lim.max_file_bytes = 20; // the 12-byte pathname fits; the .meta is left out so only the data size matters
		PackageContents c = read_unitypackage_tar(make_tar(asset(G1, "Assets/a.png", std::string(21, 'a'), false)), lim);
		CHECK(!c.error.empty() && c.assets.empty());
		CHECK(c.error.find("larger") != std::string::npos);
		c = read_unitypackage_tar(make_tar(asset(G1, "Assets/a.png", std::string(20, 'a'), false)), lim);
		CHECK(c.error.empty() && c.assets.size() == 1);

		PackageLimits many;
		many.max_entries = 5;
		std::vector<TarEntry> e;
		for (int i = 0; i < 3; i++) {
			e = cat(e, asset(std::string(32, (char)('a' + i)), "Assets/f" + std::to_string(i)));
		}
		c = read_unitypackage_tar(make_tar(e), many); // 9 entries
		CHECK(!c.error.empty() && c.assets.empty());
		many.max_entries = 9;
		c = read_unitypackage_tar(make_tar(e), many);
		CHECK(c.error.empty() && c.assets.size() == 3);

		PackageLimits total;
		total.max_total_bytes = 100;
		e = cat(asset(G1, "Assets/a", std::string(60, 'a'), false), asset(G2, "Assets/b", std::string(60, 'b'), false));
		c = read_unitypackage_tar(make_tar(e), total);
		CHECK(!c.error.empty() && c.assets.empty());
		// Each asset: 60 data bytes + the 8-byte pathname "Assets/a" / "Assets/b" = 136 in all; the limit is inclusive.
		total.max_total_bytes = 136;
		c = read_unitypackage_tar(make_tar(e), total);
		CHECK(c.error.empty() && c.assets.size() == 2);
		total.max_total_bytes = 135;
		c = read_unitypackage_tar(make_tar(e), total);
		CHECK(!c.error.empty() && c.assets.empty());
		total.max_total_bytes = 10000;
		c = read_unitypackage_tar(make_tar(e), total);
		CHECK(c.error.empty() && c.assets.size() == 2);
	}
	// Last entry without block padding is tolerated.
	{
		std::vector<uint8_t> t = make_tar(asset(G1, "Assets/a.png", "abc"), false);
		// drop the zero padding after the last entry's data
		t.resize(t.size() - (512 - 12)); // the pathname "Assets/a.png" is 12 bytes; drop its 500 bytes of padding
		PackageContents c = read_unitypackage_tar(t);
		CHECK(c.error.empty() && c.assets.size() == 1);
		CHECK(c.assets.size() == 1 && c.assets[0].path == "Assets/a.png");
	}
}

// Fuzz: random headers with valid checksums and random sizes/types, plus byte flips of a real archive.
static uint64_t g_rng = 0x1234567887654321ULL;
static uint32_t rnd() {
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (uint32_t)(g_rng >> 16);
}

static void test_fuzz() {
	const std::vector<uint8_t> base = bytes_of(FIX_PAX_TAR, FIX_PAX_TAR_SIZE);
	for (int i = 0; i < 400; i++) {
		std::vector<uint8_t> t = base;
		const int flips = 1 + (int)(rnd() % 6);
		for (int f = 0; f < flips; f++) {
			t[rnd() % t.size()] ^= (uint8_t)(1u << (rnd() % 8));
		}
		if (rnd() % 4 == 0) {
			t.resize(rnd() % t.size());
		}
		PackageContents c = read_unitypackage_tar(t);
		CHECK(c.error.empty() || c.assets.empty());
		for (const PackageAsset &a : c.assets) {
			CHECK(!a.has_data || a.data_offset + a.data_size <= c.tar.size());
		}
	}
	const char types[] = { '0', '5', 'L', 'K', 'x', 'g', '2', 0, 'Z' };
	for (int i = 0; i < 400; i++) {
		std::vector<TarEntry> e;
		const int n = 1 + (int)(rnd() % 6);
		for (int k = 0; k < n; k++) {
			TarEntry t;
			const int kind = (int)(rnd() % 4);
			t.name = kind == 0 ? std::string(G1) + "/asset" : (kind == 1 ? std::string(G1) + "/pathname" : (kind == 2 ? std::string(G2) + "/asset.meta" : "junk" + std::to_string(rnd())));
			t.data = std::string(rnd() % 700, (char)('a' + rnd() % 26));
			if (kind == 1 && rnd() % 2) {
				t.data = "Assets/f" + std::to_string(rnd() % 3);
			}
			t.type = types[rnd() % sizeof(types)];
			if (rnd() % 5 == 0) {
				t.size_override = (int64_t)(rnd() % 5000);
			}
			if (rnd() % 7 == 0) {
				t.base256_size = true;
				t.size_override = (int64_t)(((uint64_t)rnd() * (uint64_t)rnd()) >> 2);
			}
			e.push_back(t);
		}
		PackageContents c = read_unitypackage_tar(make_tar(e));
		CHECK(c.error.empty() || c.assets.empty());
		for (const PackageAsset &a : c.assets) {
			CHECK(!a.has_data || a.data_offset + a.data_size <= c.tar.size());
			std::string out;
			bool ch;
			CHECK(sanitize_relative_path(a.path, out, ch) && out == a.path); // every accepted path is already clean
			CHECK(a.path.rfind("../", 0) != 0 && a.path.find("/../") == std::string::npos && a.path != ".." && a.path[0] != '/');
		}
	}
}

int main() {
	test_sanitize();
	test_fixtures();
	test_hostile();
	test_fuzz();
	return finish("test_unitypackage");
}
