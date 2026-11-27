/**************************************************************************/
/*  test_unreal_package.cpp                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone test (no engine needed), from modules/asset_bridge:
//   g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I. -Itests_standalone tests_standalone/test_unreal_package.cpp -o t && ./t
//
// IMPORTANT LIMIT: no real .uasset files were available. The packages below are built by a writer
// in this file that follows the same layout the parser assumes. The tests therefore prove that the
// parser is self-consistent, bounds-safe and reports problems; they do NOT prove that it matches
// what Unreal Engine really writes.

#include "test_util.h"
#include "unreal_package_core.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace AssetBridge;

struct Buf {
	std::vector<uint8_t> b;
	void u32(uint32_t v) {
		for (int i = 0; i < 4; i++) {
			b.push_back((uint8_t)(v >> (8 * i)));
		}
	}
	void i32(int32_t v) { u32((uint32_t)v); }
	void u16(uint16_t v) {
		b.push_back((uint8_t)v);
		b.push_back((uint8_t)(v >> 8));
	}
	void fstr(const std::string &s, bool utf16 = false) {
		if (s.empty()) {
			i32(0);
		} else if (!utf16) {
			i32((int32_t)s.size() + 1);
			b.insert(b.end(), s.begin(), s.end());
			b.push_back(0);
		} else {
			i32(-((int32_t)s.size() + 1));
			for (char c : s) {
				u16((uint16_t)(uint8_t)c);
			}
			u16(0);
		}
	}
	void patch(size_t at, int32_t v) {
		for (int i = 0; i < 4; i++) {
			b[at + i] = (uint8_t)((uint32_t)v >> (8 * i));
		}
	}
};

struct Imp {
	int cp, cn, outer, on;
};

struct Spec {
	int legacy = -7;
	int ue4 = 522;
	int ue5 = 0;
	uint32_t flags = 0x80000000u; // cooked
	std::string folder = "/Game";
	std::vector<std::string> names;
	std::vector<Imp> imports;
	int exports = 1;
	bool utf16_names = false;
	int import_extra = 0; // bytes after the 28 of each import entry: 0, 4, 8 or 12
	int custom_versions = 2;
	bool omit_import_table = false;
};

static std::vector<uint8_t> build(const Spec &s) {
	Buf b;
	b.u32(0x9E2A83C1u);
	b.i32(s.legacy);
	if (s.legacy != -4) {
		b.i32(864); // UE3 version
	}
	b.i32(s.ue4);
	if (s.legacy <= -8) {
		b.i32(s.ue5);
	}
	b.i32(0); // licensee
	if (s.legacy <= -2) {
		b.i32(s.custom_versions);
		for (int i = 0; i < s.custom_versions; i++) {
			for (int k = 0; k < 16; k++) {
				b.b.push_back((uint8_t)(i * 16 + k));
			}
			b.i32(i + 1);
		}
	}
	const size_t total_at = b.b.size();
	b.i32(0); // total header size (patched)
	b.fstr(s.folder);
	b.u32(s.flags);
	b.i32((int32_t)s.names.size());
	const size_t name_off_at = b.b.size();
	b.i32(0);
	if (s.ue5 >= 1008) {
		b.i32(0);
		b.i32(0);
	}
	if (!(s.flags & 0x80000000u) && s.ue4 >= 516) {
		b.fstr("LOCALIZATION-ID");
	}
	if (s.ue4 >= 459) {
		b.i32(0);
		b.i32(0);
	}
	b.i32(s.exports);
	b.i32(0); // export offset (not read)
	b.i32(s.omit_import_table ? 0 : (int32_t)s.imports.size());
	const size_t import_off_at = b.b.size();
	b.i32(0);
	b.i32(0); // depends offset
	while (b.b.size() < 64) {
		b.b.push_back(0);
	}
	b.patch(name_off_at, (int32_t)b.b.size());
	for (const std::string &n : s.names) {
		b.fstr(n, s.utf16_names);
		if (s.ue4 >= 504) {
			b.u16(0x1234);
			b.u16(0x5678);
		}
	}
	if (!s.omit_import_table) {
		b.patch(import_off_at, (int32_t)b.b.size());
		for (const Imp &im : s.imports) {
			b.i32(im.cp);
			b.i32(0);
			b.i32(im.cn);
			b.i32(0);
			b.i32(im.outer);
			b.i32(im.on);
			b.i32(0);
			for (int k = 0; k < s.import_extra; k += 4) {
				b.i32(0); // PackageName / optional flag
			}
		}
	}
	b.patch(total_at, (int32_t)b.b.size());
	for (int i = 0; i < 40; i++) { // stand-in for the export table and payload
		b.b.push_back((uint8_t)i);
	}
	return b.b;
}

static bool has(const std::vector<std::string> &v, const std::string &x) {
	for (const std::string &s : v) {
		if (s == x) {
			return true;
		}
	}
	return false;
}

static bool has_part(const std::vector<std::string> &v, const std::string &x) {
	for (const std::string &s : v) {
		if (s.find(x) != std::string::npos) {
			return true;
		}
	}
	return false;
}

// names: 0 /Script/CoreUObject, 1 Class, 2 /Script/Engine, 3 StaticMesh, 4 Texture2D, 5 Package, 6 Default
static Spec base_spec() {
	Spec s;
	s.names = { "/Script/CoreUObject", "Class", "/Script/Engine", "StaticMesh", "Texture2D", "Package", "Default" };
	s.imports = {
		{ 0, 5, 0, 2 }, // /Script/Engine package
		{ 0, 1, -1, 3 }, // class StaticMesh (outer = import 0)
		{ 0, 1, -1, 4 }, // class Texture2D
		{ 0, 1, -1, 6 }, // "Default" is a class import but not a known asset class
	};
	return s;
}

static void test_cooked_ue4() {
	Spec s = base_spec();
	std::vector<uint8_t> d = build(s);
	UnrealInfo i = inspect_unreal_package(d);
	CHECK(i.valid);
	CHECK(i.error.empty());
	CHECK(i.legacy_version == -7);
	CHECK(i.ue4_version == 522);
	CHECK(i.ue5_version == 0);
	CHECK(i.filter_editor_only);
	CHECK(!i.unversioned_properties);
	CHECK(!i.contains_map);
	CHECK_EQ_STR(i.folder_name, "/Game");
	CHECK(i.name_count == 7);
	CHECK(i.import_count == 4);
	CHECK(i.export_count == 1);
	CHECK(i.total_header_size == (int32_t)d.size() - 40);
	CHECK(i.names.size() == 7);
	CHECK_EQ_STR(i.names[0], "/Script/CoreUObject");
	CHECK_EQ_STR(i.names[3], "StaticMesh");
	CHECK(i.class_hints.size() == 2);
	if (i.class_hints.size() == 2) {
		CHECK_EQ_STR(i.class_hints[0], "StaticMesh"); // known-class priority order, not table order
		CHECK_EQ_STR(i.class_hints[1], "Texture2D");
	}
	CHECK(i.warnings.empty());

	// A class name that only appears in the name table is not reported when real class imports exist.
	{
		Spec extra = base_spec();
		extra.names.push_back("Material");
		UnrealInfo ei = inspect_unreal_package(build(extra));
		CHECK(ei.valid && ei.name_count == 8);
		CHECK(ei.class_hints.size() == 2 && !has(ei.class_hints, "Material"));
	}

	// Texture first in the table, same priority-ordered result.
	s.imports = { { 0, 1, -1, 4 }, { 0, 1, -1, 3 } };
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.class_hints.size() == 2);
	CHECK(i.class_hints.size() == 2 && i.class_hints[0] == "StaticMesh");

	// Only imports whose class is "Class" in a /Script package count; a non-class import does not.
	s.imports = { { 0, 5, 0, 3 } }; // ClassName is "Package", not "Class"
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.class_hints.empty() == false); // falls back to the name table (no usable class import)
	s = base_spec();
	s.names[0] = "/Game/Stuff"; // class package is not under /Script/
	s.imports = { { 0, 1, -1, 3 } };
	i = inspect_unreal_package(build(s));
	CHECK(i.valid);
	CHECK(has(i.class_hints, "StaticMesh")); // via the fallback only
}

static void test_variants() {
	// Editor (non-cooked) UE4 package: localization id + PackageName in imports (36 byte entries).
	Spec s = base_spec();
	s.flags = 0;
	s.import_extra = 8;
	UnrealInfo i = inspect_unreal_package(build(s));
	CHECK(i.valid);
	CHECK(!i.filter_editor_only);
	CHECK(i.class_hints.size() == 2 && i.class_hints[0] == "StaticMesh");
	CHECK(i.warnings.empty());
	// Editor package with an extra "optional" flag (40 byte entries).
	s.import_extra = 12;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.class_hints.size() == 2);
	// Cooked with the optional flag (32 byte entries).
	s = base_spec();
	s.import_extra = 4;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.class_hints.size() == 2);
	CHECK(i.warnings.empty());

	// UE5 header: legacy -8, UE5 version, soft object path table.
	s = base_spec();
	s.legacy = -8;
	s.ue5 = 1010;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid);
	CHECK(i.ue5_version == 1010);
	CHECK(i.legacy_version == -8);
	CHECK(i.class_hints.size() == 2);
	CHECK(i.name_count == 7 && i.import_count == 4);
	// UE5 below the soft-object-path version: no extra fields.
	s.ue5 = 1000;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.ue5_version == 1000 && i.class_hints.size() == 2);
	CHECK(i.name_count == 7 && i.import_count == 4 && i.export_count == 1); // fields after the version-gated ones line up
	CHECK(i.warnings.empty());

	// Legacy -4 has no UE3 version field.
	s = base_spec();
	s.legacy = -4;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.ue4_version == 522 && i.name_count == 7);
	// Legacy -1 has no custom version table.
	s = base_spec();
	s.legacy = -1;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.name_count == 7 && i.class_hints.size() == 2);

	// UTF-16 names.
	s = base_spec();
	s.utf16_names = true;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.class_hints.size() == 2);
	CHECK(i.names.size() == 7 && i.names[3] == "StaticMesh");

	// Names without hashes (old versions) and old-version warning.
	s = base_spec();
	s.ue4 = 500;
	s.flags = 0x80000000u;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid);
	CHECK(has_part(i.warnings, "Old package version"));
	CHECK(i.names.size() == 7 && i.names[6] == "Default");

	// Map flag adds World; unversioned flag warns.
	s = base_spec();
	s.flags = 0x80000000u | 0x00020000u | 0x00002000u;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.contains_map && i.unversioned_properties);
	CHECK(has(i.class_hints, "World"));
	CHECK(has_part(i.warnings, "unversioned properties"));
	CHECK(i.class_hints.size() == 3);
	// A map that already lists World is not duplicated.
	s.names.push_back("World");
	s.imports.push_back({ 0, 1, -1, 7 });
	i = inspect_unreal_package(build(s));
	int worlds = 0;
	for (const std::string &h : i.class_hints) {
		worlds += h == "World";
	}
	CHECK(worlds == 1);

	// No import table: hints come from the name table.
	s = base_spec();
	s.omit_import_table = true;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.import_count == 0);
	CHECK(i.class_hints.size() == 2);
	// Name table without any known class.
	s = base_spec();
	s.names = { "A", "B", "C", "D", "E", "F", "G" };
	s.omit_import_table = true;
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.class_hints.empty());

	// Name list is capped for display only.
	s = base_spec();
	for (int k = 0; k < 200; k++) {
		s.names.push_back("N" + std::to_string(k));
	}
	i = inspect_unreal_package(build(s));
	CHECK(i.valid && i.name_count == 207 && i.names.size() == 64);
	CHECK(i.class_hints.size() == 2);
}

static void test_bad_input() {
	UnrealInfo i = inspect_unreal_package(std::vector<uint8_t>());
	CHECK(!i.valid && !i.error.empty());
	i = inspect_unreal_package(std::vector<uint8_t>(100, 0x41));
	CHECK(!i.valid && i.error.find("tag") != std::string::npos);

	std::vector<uint8_t> good = build(base_spec());
	// Wrong tag.
	std::vector<uint8_t> d = good;
	d[0] ^= 1;
	i = inspect_unreal_package(d);
	CHECK(!i.valid);
	// Positive legacy version.
	d = good;
	d[4] = 3;
	d[5] = d[6] = d[7] = 0;
	i = inspect_unreal_package(d);
	CHECK(!i.valid && i.error.find("legacy") != std::string::npos);
	// Absurd table counts: the name count lives after folder name; set via a fresh spec with huge names count by patching.
	Spec s = base_spec();
	d = build(s);
	// find the name count: it is 7 (little endian) right after folder name/flags; patch the first occurrence after offset 40.
	size_t at = 0;
	for (size_t k = 40; k + 4 <= d.size(); k++) {
		if (d[k] == 7 && d[k + 1] == 0 && d[k + 2] == 0 && d[k + 3] == 0) {
			at = k;
			break;
		}
	}
	CHECK(at != 0);
	if (at) {
		std::vector<uint8_t> huge = d;
		huge[at + 3] = 0x7F; // 0x7F000007 entries
		i = inspect_unreal_package(huge);
		CHECK(!i.valid && i.error.find("implausible") != std::string::npos);
		std::vector<uint8_t> neg = d;
		neg[at + 3] = 0xFF; // negative
		i = inspect_unreal_package(neg);
		CHECK(!i.valid);
		std::vector<uint8_t> many = d; // plausible count (1,000,000) but the data holds far fewer names
		many[at] = 0x40;
		many[at + 1] = 0x42;
		many[at + 2] = 0x0F;
		many[at + 3] = 0x00;
		i = inspect_unreal_package(many);
		CHECK(i.valid);
		CHECK(has_part(i.warnings, "name table"));
		CHECK(i.names.size() <= 64);
	}
	// Header size field: values below 32 are implausible, 32 itself is accepted.
	{
		std::vector<uint8_t> t = good;
		t[64] = 10;
		t[65] = t[66] = t[67] = 0; // total header size lives at byte 64 for this layout
		i = inspect_unreal_package(t);
		CHECK(!i.valid && i.error.find("header size") != std::string::npos);
		t[64] = 31;
		i = inspect_unreal_package(t);
		CHECK(!i.valid);
		t[64] = 32;
		i = inspect_unreal_package(t);
		CHECK(i.valid);
		t[64] = t[65] = t[66] = t[67] = 0; // zero means "unknown": accepted
		i = inspect_unreal_package(t);
		CHECK(i.valid);
	}
	// Import entries whose outer index is out of range are not a decodable table.
	{
		Spec o = base_spec();
		o.imports = { { 0, 1, 100, 3 } }; // outer 100 > export count
		i = inspect_unreal_package(build(o));
		CHECK(i.valid && has_part(i.warnings, "import table could not be decoded"));
		CHECK(i.class_hints.size() == 2); // fallback to the name table
		o.imports = { { 0, 1, -100, 3 } }; // outer -100 < -import count
		i = inspect_unreal_package(build(o));
		CHECK(has_part(i.warnings, "import table could not be decoded"));
		o.imports = { { 0, 1, 1, 3 } }; // outer 1 == export count: allowed
		i = inspect_unreal_package(build(o));
		CHECK(i.warnings.empty() && i.class_hints.size() == 1);
	}
	// Name table offset beyond the data.
	{
		std::vector<uint8_t> t = good;
		// Summary fields end at byte 114 and the name table starts at 118; 116 bytes hold the whole
		// summary but not the table. (70 bytes would cut the summary itself: that is an error.)
		const std::vector<uint8_t> part(t.begin(), t.begin() + 116);
		i = inspect_unreal_package(part);
		CHECK(i.valid);
		CHECK(i.names.empty());
		CHECK(has_part(i.warnings, "outside the provided data"));
		CHECK(has_part(i.warnings, "Only the first"));
		const std::vector<uint8_t> too_short(t.begin(), t.begin() + 70);
		i = inspect_unreal_package(too_short);
		CHECK(!i.valid && i.error.find("truncated") != std::string::npos);
	}
	// Huge FString length in the folder name.
	{
		Buf b;
		b.u32(0x9E2A83C1u);
		b.i32(-7);
		b.i32(864);
		b.i32(522);
		b.i32(0);
		b.i32(0); // no custom versions
		b.i32(100);
		b.i32(0x7FFFFFFF); // folder name length
		for (int k = 0; k < 64; k++) {
			b.b.push_back(0);
		}
		i = inspect_unreal_package(b.b);
		CHECK(!i.valid);
		b.b.resize(30); // folder length still huge but now also truncated
		i = inspect_unreal_package(b.b);
		CHECK(!i.valid);
	}
	// Custom version count too large / runs past the end.
	{
		Buf b;
		b.u32(0x9E2A83C1u);
		b.i32(-7);
		b.i32(864);
		b.i32(522);
		b.i32(0);
		b.i32(100000);
		i = inspect_unreal_package(b.b);
		CHECK(!i.valid && i.error.find("custom version") != std::string::npos);
		Buf c;
		c.u32(0x9E2A83C1u);
		c.i32(-7);
		c.i32(864);
		c.i32(522);
		c.i32(0);
		c.i32(50); // 50 * 20 bytes claimed, almost nothing follows
		c.i32(0);
		i = inspect_unreal_package(c.b);
		CHECK(!i.valid && i.error.find("custom version") != std::string::npos);
	}
	// Garbage import table (not decodable with any stride): warning, hints from names.
	{
		Spec g = base_spec();
		std::vector<uint8_t> data = build(g);
		// scribble over the import table: it starts after the name table; overwrite the last 4*28 bytes before payload (40 bytes)
		const size_t end = data.size() - 40;
		for (size_t k = end - 4 * 28; k < end; k++) {
			data[k] = 0xEE;
		}
		i = inspect_unreal_package(data);
		CHECK(i.valid);
		CHECK(has_part(i.warnings, "import table could not be decoded"));
		CHECK(i.class_hints.size() == 2);
	}
}

static uint64_t g_rng = 0xCAFEBABEDEADBEEFULL;
static uint32_t rnd() {
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (uint32_t)(g_rng >> 16);
}

static void test_fuzz() {
	Spec specs[3];
	specs[0] = base_spec();
	specs[1] = base_spec();
	specs[1].flags = 0;
	specs[1].import_extra = 8;
	specs[2] = base_spec();
	specs[2].legacy = -8;
	specs[2].ue5 = 1010;
	specs[2].utf16_names = true;
	for (int sp = 0; sp < 3; sp++) {
		const std::vector<uint8_t> good = build(specs[sp]);
		// Every prefix.
		for (size_t n = 0; n <= good.size(); n++) {
			UnrealInfo i = inspect_unreal_package(good.data(), n);
			CHECK(i.valid || !i.error.empty());
			CHECK(i.names.size() <= 64);
		}
		// Random corruption.
		for (int k = 0; k < 600; k++) {
			std::vector<uint8_t> d = good;
			const int flips = 1 + (int)(rnd() % 5);
			for (int f = 0; f < flips; f++) {
				d[rnd() % d.size()] = (uint8_t)rnd();
			}
			UnrealInfo i = inspect_unreal_package(d);
			CHECK(i.valid || !i.error.empty());
			CHECK(i.names.size() <= 64);
		}
	}
	// Pure noise with a valid tag.
	for (int k = 0; k < 300; k++) {
		std::vector<uint8_t> d(64 + rnd() % 400);
		for (uint8_t &b : d) {
			b = (uint8_t)rnd();
		}
		d[0] = 0xC1;
		d[1] = 0x83;
		d[2] = 0x2A;
		d[3] = 0x9E;
		UnrealInfo i = inspect_unreal_package(d);
		CHECK(i.valid || !i.error.empty());
	}
}

static void test_advice() {
	CHECK(unreal_class_advice("StaticMesh").find("FBX or glTF") != std::string::npos);
	CHECK(unreal_class_advice("SkeletalMesh").find("FBX or glTF") != std::string::npos);
	CHECK(unreal_class_advice("Texture2D").find("PNG") != std::string::npos);
	CHECK(unreal_class_advice("MaterialInstanceConstant").find("cannot be converted") != std::string::npos);
	CHECK(unreal_class_advice("AnimSequence").find("FBX") != std::string::npos);
	CHECK(unreal_class_advice("Skeleton").find("FBX") != std::string::npos);
	CHECK(unreal_class_advice("SoundWave").find("WAV") != std::string::npos);
	CHECK(unreal_class_advice("World").find("Levels") != std::string::npos);
	CHECK(unreal_class_advice("Blueprint").find("visual scripts") != std::string::npos);
	CHECK(unreal_class_advice("TextureCube").find("PNG") != std::string::npos);
	CHECK(unreal_class_advice("VolumeTexture").find("PNG") != std::string::npos);
	CHECK(unreal_class_advice("SoundCue").find("WAV") != std::string::npos);
	CHECK(unreal_class_advice("MaterialFunction").find("cannot be converted") != std::string::npos);
	CHECK(unreal_class_advice("AnimMontage").find("FBX") != std::string::npos);
	CHECK(unreal_class_advice("BlendSpace1D").find("FBX") != std::string::npos);
	CHECK(unreal_class_advice("WidgetBlueprint").find("visual scripts") != std::string::npos);
	CHECK(unreal_class_advice("NiagaraSystem").find("Not convertible") != std::string::npos);
	// Every class the inspector can report has advice that is not the generic fallback, except the ones deliberately generic.
	int generic = 0;
	for (const std::string &c : UnrealDetail::known_classes()) {
		if (unreal_class_advice(c).find("Not convertible") != std::string::npos) {
			generic++;
		}
	}
	CHECK(generic > 0 && generic < (int)UnrealDetail::known_classes().size());
}

int main() {
	test_cooked_ue4();
	test_variants();
	test_bad_input();
	test_fuzz();
	test_advice();
	return finish("test_unreal_package");
}
