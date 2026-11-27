/**************************************************************************/
/*  unreal_package_core.h                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// BEST-EFFORT inspection of an Unreal Engine .uasset / .umap header. It reads the package summary,
// the name table and the import table and reports which asset classes the package refers to
// (StaticMesh, Texture2D, ...). It does NOT read or convert the asset data itself (cooked data
// lives in .uexp / .ubulk and uses engine-version-specific layouts), so nothing here turns an
// Unreal asset into an engine asset.
//
// The layout follows the publicly known FPackageFileSummary of UE4 and UE5. It was written from that
// knowledge, NOT checked against real files (none were available while writing it), and the tests
// use synthetic packages built to the same layout. Treat the output as a hint. Everything is
// bounds-checked and the parser returns "valid = false" with a reason instead of guessing.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace AssetBridge {

struct UnrealInfo {
	bool valid = false;
	std::string error;

	int32_t legacy_version = 0;
	int32_t ue4_version = 0;
	int32_t ue5_version = 0; // 0 when the package has no UE5 version
	uint32_t package_flags = 0;
	std::string folder_name;
	int32_t total_header_size = 0;
	int32_t name_count = 0;
	int32_t import_count = 0;
	int32_t export_count = 0;

	bool filter_editor_only = false; // set in cooked packages
	bool unversioned_properties = false;
	bool contains_map = false;

	std::vector<std::string> names; // the first names of the table (capped)
	std::vector<std::string> class_hints; // asset classes the package refers to, most specific first
	std::vector<std::string> warnings;
};

namespace UnrealDetail {

static const uint32_t PACKAGE_TAG = 0x9E2A83C1u;
static const uint32_t PKG_CONTAINS_MAP = 0x00020000u;
static const uint32_t PKG_UNVERSIONED_PROPERTIES = 0x00002000u;
static const uint32_t PKG_FILTER_EDITOR_ONLY = 0x80000000u;
static const int32_t MAX_TABLE_ENTRIES = 2000000;
static const size_t MAX_NAMES_KEPT = 64;

// Bounds-checked little-endian reader.
class Reader {
	const uint8_t *data;
	size_t size;
	size_t pos = 0;

public:
	bool ok = true;

	Reader(const uint8_t *p_data, size_t p_size, size_t p_pos = 0) :
			data(p_data), size(p_size), pos(p_pos) {
		if (pos > size) {
			ok = false;
		}
	}
	size_t tell() const { return pos; }
	size_t remaining() const { return ok ? size - pos : 0; }
	bool seek(uint64_t p_pos) {
		if (p_pos > size) {
			ok = false;
			return false;
		}
		pos = (size_t)p_pos;
		return true;
	}
	bool skip(uint64_t p_count) {
		if (!ok || p_count > size - pos) {
			ok = false;
			return false;
		}
		pos += (size_t)p_count;
		return true;
	}
	uint32_t u32() {
		if (!ok || size - pos < 4) {
			ok = false;
			return 0;
		}
		const uint32_t v = (uint32_t)data[pos] | ((uint32_t)data[pos + 1] << 8) | ((uint32_t)data[pos + 2] << 16) | ((uint32_t)data[pos + 3] << 24);
		pos += 4;
		return v;
	}
	int32_t i32() { return (int32_t)u32(); }
	uint16_t u16() {
		if (!ok || size - pos < 2) {
			ok = false;
			return 0;
		}
		const uint16_t v = (uint16_t)(data[pos] | (data[pos + 1] << 8));
		pos += 2;
		return v;
	}
	// FString: int32 length; > 0 ANSI bytes incl. NUL, < 0 UTF-16 code units incl. NUL.
	std::string fstring(size_t p_max_chars = 4096) {
		const int32_t len = i32();
		if (!ok) {
			return std::string();
		}
		if (len == 0) {
			return std::string();
		}
		if (len > 0) {
			if ((size_t)len > p_max_chars || (size_t)len > size - pos) {
				ok = false;
				return std::string();
			}
			std::string s((const char *)data + pos, (size_t)len);
			pos += (size_t)len;
			while (!s.empty() && s.back() == '\0') {
				s.pop_back();
			}
			return s;
		}
		const int64_t units = -(int64_t)len;
		if ((size_t)units > p_max_chars || (size_t)units * 2 > size - pos) {
			ok = false;
			return std::string();
		}
		std::string s;
		for (int64_t i = 0; i < units; i++) {
			const uint16_t c = (uint16_t)(data[pos] | (data[pos + 1] << 8));
			pos += 2;
			if (c == 0) {
				continue;
			}
			if (c < 0x80) {
				s += (char)c;
			} else if (c < 0x800) {
				s += (char)(0xC0 | (c >> 6));
				s += (char)(0x80 | (c & 0x3F));
			} else {
				s += (char)(0xE0 | (c >> 12));
				s += (char)(0x80 | ((c >> 6) & 0x3F));
				s += (char)(0x80 | (c & 0x3F));
			}
		}
		return s;
	}
};

struct ImportEntry {
	int32_t class_package = -1;
	int32_t class_name = -1;
	int32_t outer = 0;
	int32_t object_name = -1;
};

// Asset classes worth reporting, most specific first.
inline const std::vector<std::string> &known_classes() {
	static const std::vector<std::string> v = {
		"SkeletalMesh", "StaticMesh", "Texture2D", "TextureCube", "TextureRenderTarget2D", "VolumeTexture",
		"MaterialInstanceConstant", "MaterialInstanceDynamic", "MaterialFunction", "MaterialParameterCollection", "Material",
		"AnimSequence", "AnimMontage", "BlendSpace", "BlendSpace1D", "AnimBlueprint", "Skeleton", "PhysicsAsset",
		"SoundWave", "SoundCue", "World", "LevelSequence", "NiagaraSystem", "NiagaraEmitter", "ParticleSystem",
		"DataTable", "CurveFloat", "CurveTable", "WidgetBlueprint", "Blueprint", "GeometryCache", "Landscape", "LandscapeLayerInfoObject"
	};
	return v;
}

} // namespace UnrealDetail

inline UnrealInfo inspect_unreal_package(const uint8_t *p_data, size_t p_size) {
	using namespace UnrealDetail;
	UnrealInfo info;
	Reader r(p_data, p_size);

	const uint32_t tag = r.u32();
	if (!r.ok || tag != PACKAGE_TAG) {
		info.error = "Not an Unreal package (missing the 0x9E2A83C1 tag).";
		return info;
	}
	info.legacy_version = r.i32();
	if (!r.ok || info.legacy_version >= 0 || info.legacy_version < -20) {
		info.error = "Unsupported or unreadable legacy file version (" + std::to_string(info.legacy_version) + ").";
		return info;
	}
	if (info.legacy_version != -4) {
		r.i32(); // LegacyUE3Version
	}
	info.ue4_version = r.i32();
	if (info.legacy_version <= -8) {
		info.ue5_version = r.i32();
	}
	r.i32(); // FileVersionLicenseeUE4
	if (info.legacy_version <= -2) {
		const int32_t custom_count = r.i32();
		if (!r.ok || custom_count < 0 || custom_count > 4096) {
			info.error = "Unreadable custom version table.";
			return info;
		}
		if (!r.skip((uint64_t)custom_count * 20)) { // 16 byte GUID + int32 version each
			info.error = "The custom version table runs past the end of the data.";
			return info;
		}
	}
	info.total_header_size = r.i32();
	info.folder_name = r.fstring();
	info.package_flags = r.u32();
	info.name_count = r.i32();
	const int32_t name_offset = r.i32();
	if (info.ue5_version >= 1008) {
		r.i32(); // SoftObjectPathsCount
		r.i32(); // SoftObjectPathsOffset
	}
	info.filter_editor_only = (info.package_flags & PKG_FILTER_EDITOR_ONLY) != 0;
	info.unversioned_properties = (info.package_flags & PKG_UNVERSIONED_PROPERTIES) != 0;
	info.contains_map = (info.package_flags & PKG_CONTAINS_MAP) != 0;
	if (!info.filter_editor_only && info.ue4_version >= 516) {
		r.fstring(); // LocalizationId
	}
	if (info.ue4_version >= 459) {
		r.i32(); // GatherableTextDataCount
		r.i32(); // GatherableTextDataOffset
	}
	info.export_count = r.i32();
	r.i32(); // ExportOffset
	info.import_count = r.i32();
	const int32_t import_offset = r.i32();
	if (!r.ok) {
		info.error = "The package summary is truncated.";
		return info;
	}
	if (info.name_count < 0 || info.name_count > MAX_TABLE_ENTRIES || info.import_count < 0 || info.import_count > MAX_TABLE_ENTRIES || info.export_count < 0 || info.export_count > MAX_TABLE_ENTRIES) {
		info.error = "The package summary has implausible table sizes; it is probably not a standard Unreal package.";
		return info;
	}
	if (info.total_header_size < 0 || (info.total_header_size > 0 && (size_t)info.total_header_size < 32)) {
		info.error = "Implausible header size.";
		return info;
	}

	info.valid = true;
	if (info.unversioned_properties) {
		info.warnings.push_back("The package uses unversioned properties; its asset data cannot be read without the matching engine version's type information.");
	}
	if (info.ue4_version < 504 && info.ue4_version != 0) {
		info.warnings.push_back("Old package version; the name table may be read incorrectly.");
	}
	if (info.total_header_size > 0 && (size_t)info.total_header_size > p_size) {
		info.warnings.push_back("Only the first " + std::to_string(p_size) + " bytes were provided; the header is " + std::to_string(info.total_header_size) + " bytes, so some tables may be missing.");
	}

	// Name table.
	std::vector<std::string> names;
	if (info.name_count > 0) {
		if (name_offset <= 0 || !r.seek((uint64_t)name_offset)) {
			info.warnings.push_back("The name table lies outside the provided data.");
		} else {
			const bool hashes = info.ue4_version >= 504;
			names.reserve((size_t)std::min<int32_t>(info.name_count, 100000));
			for (int32_t i = 0; i < info.name_count; i++) {
				std::string n = r.fstring();
				if (hashes) {
					r.u16();
					r.u16();
				}
				if (!r.ok) {
					info.warnings.push_back("The name table is truncated or malformed after " + std::to_string(names.size()) + " names.");
					break;
				}
				names.push_back(n);
			}
		}
	}
	for (size_t i = 0; i < names.size() && i < MAX_NAMES_KEPT; i++) {
		info.names.push_back(names[i]);
	}

	// Import table. The entry size depends on the version, so the plausible sizes are tried and the
	// one whose every entry points at valid names wins.
	std::set<std::string> classes;
	if (info.import_count > 0 && !names.empty() && import_offset > 0) {
		// Cooked packages (FilterEditorOnly) leave out the PackageName of each import (28 bytes; 32 with
		// the UE5 "optional" flag); editor packages include it (36; 40). The likelier pair goes first.
		static const int cooked_strides[4] = { 28, 32, 36, 40 };
		static const int editor_strides[4] = { 36, 40, 28, 32 };
		const int *strides = info.filter_editor_only ? cooked_strides : editor_strides;
		bool decoded = false;
		for (int s = 0; s < 4 && !decoded; s++) {
			const uint64_t stride = (uint64_t)strides[s];
			const uint64_t total = stride * (uint64_t)info.import_count;
			if ((uint64_t)import_offset + total > p_size) {
				continue;
			}
			std::vector<ImportEntry> entries;
			entries.reserve((size_t)info.import_count);
			Reader ir(p_data, p_size, (size_t)import_offset);
			bool plausible = true;
			for (int32_t i = 0; i < info.import_count && plausible; i++) {
				const size_t start = ir.tell();
				ImportEntry e;
				e.class_package = ir.i32();
				const int32_t cp_num = ir.i32();
				e.class_name = ir.i32();
				const int32_t cn_num = ir.i32();
				e.outer = ir.i32();
				e.object_name = ir.i32();
				const int32_t on_num = ir.i32();
				const int32_t count = (int32_t)names.size();
				plausible = ir.ok && e.class_package >= 0 && e.class_package < count && e.class_name >= 0 && e.class_name < count && e.object_name >= 0 && e.object_name < count && cp_num >= 0 && cp_num < 100000 && cn_num >= 0 && cn_num < 100000 && on_num >= 0 && on_num < 10000000 && e.outer >= -info.import_count && e.outer <= info.export_count;
				if (plausible) {
					entries.push_back(e);
					ir.seek(start + (size_t)stride);
				}
			}
			if (!plausible) {
				continue;
			}
			decoded = true;
			for (const ImportEntry &e : entries) {
				if (names[(size_t)e.class_name] == "Class" && names[(size_t)e.class_package].rfind("/Script/", 0) == 0) {
					classes.insert(names[(size_t)e.object_name]);
				}
			}
		}
		if (!decoded) {
			info.warnings.push_back("The import table could not be decoded with any known entry size; class hints come from the name table only.");
		}
	}
	// Fallback / supplement: known class names that appear in the name table.
	std::set<std::string> in_names(names.begin(), names.end());
	for (const std::string &k : known_classes()) {
		if (classes.count(k) || (classes.empty() && in_names.count(k))) {
			info.class_hints.push_back(k);
		}
	}
	if (info.contains_map && std::find(info.class_hints.begin(), info.class_hints.end(), "World") == info.class_hints.end()) {
		info.class_hints.push_back("World");
	}
	return info;
}

inline UnrealInfo inspect_unreal_package(const std::vector<uint8_t> &p_data) {
	return inspect_unreal_package(p_data.data(), p_data.size());
}

// What to do with an asset of this class (plain advice, shown in the report).
inline std::string unreal_class_advice(const std::string &p_class) {
	if (p_class == "StaticMesh" || p_class == "SkeletalMesh") {
		return "Export it from the Unreal Editor as FBX or glTF (right-click the asset > Asset Actions > Export), then import that file here.";
	}
	if (p_class == "Texture2D" || p_class == "TextureCube" || p_class == "VolumeTexture") {
		return "Export it from the Unreal Editor as PNG / TGA / EXR, then import that image here.";
	}
	if (p_class.rfind("Material", 0) == 0) {
		return "Materials are node graphs and cannot be converted. Export the textures and rebuild the material, or bake it in Unreal first.";
	}
	if (p_class.rfind("Anim", 0) == 0 || p_class == "BlendSpace" || p_class == "BlendSpace1D" || p_class == "Skeleton") {
		return "Export animations with their skeletal mesh as FBX from the Unreal Editor.";
	}
	if (p_class == "SoundWave" || p_class == "SoundCue") {
		return "Export the sound as WAV from the Unreal Editor.";
	}
	if (p_class == "World") {
		return "Levels are not converted. Export the level geometry (Datasmith, FBX or glTF) from the Unreal Editor.";
	}
	if (p_class == "Blueprint" || p_class == "WidgetBlueprint") {
		return "Blueprints are visual scripts and cannot be converted.";
	}
	return "Not convertible. Export it from the Unreal Editor in an interchange format if one exists.";
}

} // namespace AssetBridge
