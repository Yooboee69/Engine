/**************************************************************************/
/*  asset_sniffer.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent file format detection for the Import Hub. It looks at the file name and the
// first/last bytes of a file and answers two questions honestly: "what is this?" and "what can
// VOXEL ENGINE actually do with it?". No engine headers on purpose, so it is unit-testable.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace AssetBridge {

enum class SupportLevel {
	NATIVE, // The engine imports it as is (possibly via a sibling module).
	CONVERTIBLE, // The Import Hub converts it to engine scenes/materials.
	NEEDS_TOOL, // Works only with an external program installed (e.g. Blender).
	INSPECT_ONLY, // We can read/describe it, but not turn it into engine content.
	UNSUPPORTED, // Detected only. The advice says how to get the content in.
};

enum class FormatId {
	UNKNOWN,
	// Generic interchange formats.
	GLTF,
	GLB,
	FBX_BINARY,
	FBX_ASCII,
	OBJ,
	MTL,
	COLLADA,
	STL_ASCII,
	STL_BINARY,
	PLY,
	MAGICAVOXEL,
	IMAGE,
	AUDIO,
	// Blender.
	BLEND,
	// Unity.
	UNITY_PACKAGE,
	UNITY_SCENE,
	UNITY_PREFAB,
	UNITY_MATERIAL,
	UNITY_META,
	UNITY_YAML_ASSET, // .anim, .controller, .asset, .physicMaterial ... in text form
	UNITY_BINARY_ASSET, // a Unity asset extension without the text-YAML header
	UNITY_BUNDLE,
	UNITY_SCRIPT,
	// Unreal.
	UNREAL_PACKAGE,
	UNREAL_MAP,
	UNREAL_COMPANION, // .uexp / .ubulk / .uptnl
	UNREAL_PAK,
	UNREAL_IOSTORE_TOC,
	UNREAL_IOSTORE_CAS,
	// Others that are only detected.
	USD_ASCII,
	USD_CRATE,
	USDZ,
	AUTODESK_3DS,
	MAYA,
	MAX,
	C4D,
	SKETCHUP,
	FORMAT_COUNT
};

struct FormatInfo {
	FormatId id = FormatId::UNKNOWN;
	std::string key; // stable machine name, e.g. "unity_prefab"
	std::string display_name;
	std::string source_engine; // "Generic", "Unity", "Unreal", "Blender", ...
	SupportLevel support = SupportLevel::UNSUPPORTED;
	std::string advice;
};

inline const char *support_level_name(SupportLevel p_level) {
	switch (p_level) {
		case SupportLevel::NATIVE:
			return "Native";
		case SupportLevel::CONVERTIBLE:
			return "Converted";
		case SupportLevel::NEEDS_TOOL:
			return "Needs tool";
		case SupportLevel::INSPECT_ONLY:
			return "Inspect only";
		case SupportLevel::UNSUPPORTED:
			return "Not supported";
	}
	return "Not supported";
}

// What the Import Hub sees of a file. Head = first bytes (up to a few KiB are enough), tail = the
// last bytes (only needed for .pak files). size = the full file size in bytes.
struct Probe {
	std::string name; // file name or path; only the extension matters
	std::vector<uint8_t> head;
	std::vector<uint8_t> tail;
	uint64_t size = 0;
};

namespace Detail {

inline std::string lower(std::string s) {
	for (char &c : s) {
		if (c >= 'A' && c <= 'Z') {
			c = (char)(c - 'A' + 'a');
		}
	}
	return s;
}

inline std::string extension_of(const std::string &p_name) {
	const size_t slash = p_name.find_last_of("/\\");
	const size_t dot = p_name.find_last_of('.');
	if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
		return std::string();
	}
	return lower(p_name.substr(dot + 1));
}

inline bool head_has(const std::vector<uint8_t> &p_data, size_t p_offset, const char *p_text) {
	const size_t n = std::strlen(p_text);
	if (p_offset + n > p_data.size()) {
		return false;
	}
	return std::memcmp(p_data.data() + p_offset, p_text, n) == 0;
}

inline bool head_has_bytes(const std::vector<uint8_t> &p_data, size_t p_offset, const uint8_t *p_bytes, size_t p_count) {
	if (p_offset + p_count > p_data.size()) {
		return false;
	}
	return std::memcmp(p_data.data() + p_offset, p_bytes, p_count) == 0;
}

// Offset of the first byte that is not a UTF-8 byte order mark or whitespace.
inline size_t skip_bom_and_space(const std::vector<uint8_t> &p_data) {
	size_t i = 0;
	if (p_data.size() >= 3 && p_data[0] == 0xEF && p_data[1] == 0xBB && p_data[2] == 0xBF) {
		i = 3;
	}
	while (i < p_data.size() && (p_data[i] == ' ' || p_data[i] == '\t' || p_data[i] == '\r' || p_data[i] == '\n')) {
		i++;
	}
	return i;
}

inline bool text_has(const std::vector<uint8_t> &p_data, const char *p_text) {
	const size_t n = std::strlen(p_text);
	if (n == 0 || p_data.size() < n) {
		return false;
	}
	for (size_t i = 0; i + n <= p_data.size(); i++) {
		if (std::memcmp(p_data.data() + i, p_text, n) == 0) {
			return true;
		}
	}
	return false;
}

inline uint32_t read_u32le(const std::vector<uint8_t> &p_data, size_t p_offset) {
	return (uint32_t)p_data[p_offset] | ((uint32_t)p_data[p_offset + 1] << 8) | ((uint32_t)p_data[p_offset + 2] << 16) | ((uint32_t)p_data[p_offset + 3] << 24);
}

inline FormatInfo make(FormatId p_id, const char *p_key, const char *p_name, const char *p_engine, SupportLevel p_support, const char *p_advice) {
	FormatInfo f;
	f.id = p_id;
	f.key = p_key;
	f.display_name = p_name;
	f.source_engine = p_engine;
	f.support = p_support;
	f.advice = p_advice;
	return f;
}

} // namespace Detail

// The static description of a format (what the Hub shows). Never returns an empty key.
inline FormatInfo describe(FormatId p_id) {
	using Detail::make;
	const SupportLevel N = SupportLevel::NATIVE, C = SupportLevel::CONVERTIBLE, T = SupportLevel::NEEDS_TOOL, I = SupportLevel::INSPECT_ONLY, U = SupportLevel::UNSUPPORTED;
	switch (p_id) {
		case FormatId::GLTF:
			return make(p_id, "gltf", "glTF 2.0 (text)", "Generic", N, "Imported natively. glTF is the best interchange format: export from any tool as glTF/GLB when you can.");
		case FormatId::GLB:
			return make(p_id, "glb", "glTF 2.0 (binary)", "Generic", N, "Imported natively. Drop it into the project.");
		case FormatId::FBX_BINARY:
			return make(p_id, "fbx_binary", "FBX (binary)", "Generic", N, "Imported natively. Textures are looked up next to the file; copy them along with it.");
		case FormatId::FBX_ASCII:
			return make(p_id, "fbx_ascii", "FBX (ASCII)", "Generic", N, "Imported natively. Textures are looked up next to the file; copy them along with it.");
		case FormatId::OBJ:
			return make(p_id, "obj", "Wavefront OBJ", "Generic", N, "Imported natively. Keep the .mtl file and textures next to it.");
		case FormatId::MTL:
			return make(p_id, "mtl", "Wavefront material library", "Generic", N, "Companion of an .obj file. Keep it next to the .obj.");
		case FormatId::COLLADA:
			return make(p_id, "collada", "COLLADA", "Generic", N, "Imported natively.");
		case FormatId::STL_ASCII:
			return make(p_id, "stl_ascii", "STL (ASCII)", "Generic", N, "Imported by the extra_formats module (no materials or UVs in STL).");
		case FormatId::STL_BINARY:
			return make(p_id, "stl_binary", "STL (binary)", "Generic", N, "Imported by the extra_formats module (no materials or UVs in STL).");
		case FormatId::PLY:
			return make(p_id, "ply", "PLY", "Generic", N, "Imported by the extra_formats module (vertex colors are kept).");
		case FormatId::MAGICAVOXEL:
			return make(p_id, "magicavoxel", "MagicaVoxel .vox", "MagicaVoxel", N, "Imported by the extra_formats module as a colored voxel mesh.");
		case FormatId::IMAGE:
			return make(p_id, "image", "Image", "Generic", N, "Imported natively.");
		case FormatId::AUDIO:
			return make(p_id, "audio", "Audio", "Generic", N, "Imported natively (wav/ogg/mp3).");
		case FormatId::BLEND:
			return make(p_id, "blend", "Blender .blend", "Blender", T, "Needs Blender installed and its path set in Editor Settings > FileSystem > Import > Blender. Without Blender, open the file there and export glTF 2.0 (File > Export > glTF 2.0), or run exporters/blender_export_for_voxel_engine.py.");
		case FormatId::UNITY_PACKAGE:
			return make(p_id, "unity_package", "Unity package (.unitypackage)", "Unity", C, "Extracted into the project with Unity's folder layout. Text-serialized prefabs, scenes and materials are converted to .tscn/.tres; FBX/OBJ/PNG/audio import normally. C# scripts do not run.");
		case FormatId::UNITY_SCENE:
			return make(p_id, "unity_scene", "Unity scene (.unity)", "Unity", C, "Converted to a .tscn scene. Needs the matching .meta files (or the .unitypackage) so references resolve. Scripts and UI are not converted.");
		case FormatId::UNITY_PREFAB:
			return make(p_id, "unity_prefab", "Unity prefab (.prefab)", "Unity", C, "Converted to a .tscn scene. Needs the matching .meta files (or the .unitypackage) so references resolve. Scripts are not converted.");
		case FormatId::UNITY_MATERIAL:
			return make(p_id, "unity_material", "Unity material (.mat)", "Unity", C, "Converted to a StandardMaterial3D (.tres). Standard and URP/HDRP Lit properties are mapped; custom shaders are not.");
		case FormatId::UNITY_META:
			return make(p_id, "unity_meta", "Unity .meta file", "Unity", C, "Holds the GUID used to link Unity assets together. It is read to resolve references and is not imported by itself.");
		case FormatId::UNITY_YAML_ASSET:
			return make(p_id, "unity_yaml_asset", "Unity asset (text YAML)", "Unity", U, "Animation clips, animator controllers, ScriptableObjects and similar are not converted. Re-create them with the Animation Studio, or export animations from Unity as FBX/glTF.");
		case FormatId::UNITY_BINARY_ASSET:
			return make(p_id, "unity_binary_asset", "Unity asset (binary or unknown)", "Unity", I, "This file is not text YAML. In Unity set Edit > Project Settings > Editor > Asset Serialization to 'Force Text', reimport all assets and export the package again.");
		case FormatId::UNITY_BUNDLE:
			return make(p_id, "unity_bundle", "Unity AssetBundle", "Unity", I, "Compiled bundles cannot be converted here. Use the original Unity project, or export the content from Unity as .unitypackage/glTF. Only extract bundles you own or are licensed to use.");
		case FormatId::UNITY_SCRIPT:
			return make(p_id, "unity_script", "C# script", "Unity", U, "Unity scripts depend on the UnityEngine API and cannot run here. They are listed in the import report so you can port the logic by hand (or to GDScript).");
		case FormatId::UNREAL_PACKAGE:
			return make(p_id, "unreal_package", "Unreal asset (.uasset)", "Unreal", I, "The header can be inspected (engine version, asset class). Cooked meshes/textures are not converted: export them from the Unreal Editor as FBX/glTF/PNG (see exporters/unreal_export_selected.py).");
		case FormatId::UNREAL_MAP:
			return make(p_id, "unreal_map", "Unreal level (.umap)", "Unreal", I, "The header can be inspected. Levels are not converted: export the level geometry from the Unreal Editor (Datasmith, FBX or glTF).");
		case FormatId::UNREAL_COMPANION:
			return make(p_id, "unreal_companion", "Unreal asset data (.uexp/.ubulk)", "Unreal", I, "Data file that belongs to a .uasset. Keep it next to the .uasset; it is not imported by itself.");
		case FormatId::UNREAL_PAK:
			return make(p_id, "unreal_pak", "Unreal .pak archive", "Unreal", I, "Only the footer (format version, index location) is read. Content is not extracted: it may be encrypted/compressed and cooked. Use the Unreal Editor on the original project instead.");
		case FormatId::UNREAL_IOSTORE_TOC:
			return make(p_id, "unreal_utoc", "Unreal IoStore table (.utoc)", "Unreal", I, "Container index for a .ucas file. Not read. Use the Unreal Editor on the original project.");
		case FormatId::UNREAL_IOSTORE_CAS:
			return make(p_id, "unreal_ucas", "Unreal IoStore data (.ucas)", "Unreal", I, "Container data for a .utoc file. Not read. Use the Unreal Editor on the original project.");
		case FormatId::USD_ASCII:
			return make(p_id, "usd_ascii", "USD (ASCII)", "Pixar USD", U, "Not imported yet. Open it in Blender (or another DCC tool) and export glTF 2.0.");
		case FormatId::USD_CRATE:
			return make(p_id, "usd_crate", "USD (binary crate)", "Pixar USD", U, "Not imported yet. Open it in Blender (or another DCC tool) and export glTF 2.0.");
		case FormatId::USDZ:
			return make(p_id, "usdz", "USDZ", "Pixar USD", U, "Not imported yet. Open it in Blender (or another DCC tool) and export glTF 2.0.");
		case FormatId::AUTODESK_3DS:
			return make(p_id, "3ds", "Autodesk 3DS", "Autodesk", U, "Not imported. Convert it to FBX or glTF 2.0 with a 3D tool.");
		case FormatId::MAYA:
			return make(p_id, "maya", "Maya scene", "Autodesk", U, "Not imported. In Maya export FBX (or glTF with a plugin).");
		case FormatId::MAX:
			return make(p_id, "max", "3ds Max scene", "Autodesk", U, "Not imported. In 3ds Max export FBX (or glTF with a plugin).");
		case FormatId::C4D:
			return make(p_id, "c4d", "Cinema 4D scene", "Maxon", U, "Not imported. In Cinema 4D export FBX or glTF 2.0.");
		case FormatId::SKETCHUP:
			return make(p_id, "sketchup", "SketchUp model", "Trimble", U, "Not imported. In SketchUp export COLLADA (.dae) or use an FBX/glTF exporter.");
		case FormatId::UNKNOWN:
		case FormatId::FORMAT_COUNT:
			break;
	}
	return make(FormatId::UNKNOWN, "unknown", "Unknown file", "Unknown", U, "This file type is not recognized. If it is a 3D model, convert it to glTF 2.0 and import that.");
}

// Unity text asset extensions. A file with one of these and no "%YAML" header is binary-serialized.
inline bool is_unity_asset_extension(const std::string &p_ext) {
	static const char *const exts[] = { "unity", "prefab", "mat", "anim", "controller", "asset", "physicmaterial", "physicsmaterial2d", "overridecontroller", "mask", "flare", "lighting", "playable", "signal", "mixer", "cubemap", "rendertexture", "spriteatlas", "terrainlayer", "guiskin", "fontsettings", "brush", "preset", "inputactions", "shadergraph", "shadersubgraph", nullptr };
	for (int i = 0; exts[i]; i++) {
		if (p_ext == exts[i]) {
			return true;
		}
	}
	return false;
}

// Unreal PAK footer: magic E1 12 6F 5A (0x5A6F12E1 little endian) followed by a u32 version and
// the index offset/size. The footer length depends on the version, so the magic is searched for in
// the tail. Returns true and fills the outputs when a plausible footer is found.
struct PakFooter {
	uint32_t version = 0;
	int64_t index_offset = 0;
	int64_t index_size = 0;
};

inline bool find_pak_footer(const std::vector<uint8_t> &p_tail, uint64_t p_file_size, PakFooter &r_footer) {
	static const uint8_t magic[4] = { 0xE1, 0x12, 0x6F, 0x5A };
	if (p_tail.size() < 4 + 4 + 8 + 8) {
		return false;
	}
	// Search from the end, so a stray match inside older data is not preferred.
	for (size_t i = p_tail.size() - (4 + 4 + 8 + 8) + 1; i-- > 0;) {
		if (std::memcmp(p_tail.data() + i, magic, 4) != 0) {
			continue;
		}
		const uint32_t ver = Detail::read_u32le(p_tail, i + 4);
		if (ver == 0 || ver > 32) {
			continue;
		}
		int64_t off = 0, sz = 0;
		for (int b = 7; b >= 0; b--) {
			off = (off << 8) | p_tail[i + 8 + b];
			sz = (sz << 8) | p_tail[i + 16 + b];
		}
		if (off < 0 || sz < 0 || (uint64_t)off > p_file_size || (uint64_t)sz > p_file_size) {
			continue;
		}
		r_footer.version = ver;
		r_footer.index_offset = off;
		r_footer.index_size = sz;
		return true;
	}
	return false;
}

inline FormatInfo detect(const Probe &p_probe) {
	using namespace Detail;
	const std::string ext = extension_of(p_probe.name);
	const std::vector<uint8_t> &h = p_probe.head;
	const size_t t0 = skip_bom_and_space(h);

	// ---- Magic bytes first: they beat file names. ----
	if (head_has(h, 0, "glTF")) {
		return describe(FormatId::GLB);
	}
	if (head_has(h, 0, "Kaydara FBX Binary")) {
		return describe(FormatId::FBX_BINARY);
	}
	if (head_has(h, 0, "; FBX ") && ext == "fbx") {
		return describe(FormatId::FBX_ASCII);
	}
	if (head_has(h, 0, "UnityFS") || head_has(h, 0, "UnityWeb") || head_has(h, 0, "UnityRaw")) {
		return describe(FormatId::UNITY_BUNDLE);
	}
	if (head_has(h, 0, "VOX ")) {
		return describe(FormatId::MAGICAVOXEL);
	}
	if (head_has(h, 0, "PXR-USDC")) {
		return describe(FormatId::USD_CRATE);
	}
	{
		static const uint8_t uasset_magic[4] = { 0xC1, 0x83, 0x2A, 0x9E };
		if (head_has_bytes(h, 0, uasset_magic, 4)) {
			return describe(ext == "umap" ? FormatId::UNREAL_MAP : FormatId::UNREAL_PACKAGE);
		}
	}
	if (ext == "utoc" || head_has(h, 0, "-==--==--==--==-")) {
		return describe(FormatId::UNREAL_IOSTORE_TOC);
	}
	if (head_has(h, 0, "BLENDER") || (ext == "blend" && h.size() >= 2 && ((h[0] == 0x1F && h[1] == 0x8B) || (h.size() >= 4 && h[0] == 0x28 && h[1] == 0xB5 && h[2] == 0x2F && h[3] == 0xFD)))) {
		return describe(FormatId::BLEND);
	}
	if (ext == "pak") {
		PakFooter f;
		if (find_pak_footer(p_probe.tail, p_probe.size, f)) {
			return describe(FormatId::UNREAL_PAK);
		}
		FormatInfo bad = describe(FormatId::UNKNOWN);
		bad.advice = "The file ends like no known Unreal .pak footer (damaged, truncated or a different archive type).";
		return bad;
	}

	// ---- Unity text assets. ----
	const bool unity_yaml = head_has(h, t0, "%YAML") && text_has(h, "unity3d.com");
	if (ext == "meta" && (head_has(h, t0, "fileFormatVersion") || head_has(h, t0, "guid:"))) {
		return describe(FormatId::UNITY_META);
	}
	if (ext == "unitypackage" && h.size() >= 2 && h[0] == 0x1F && h[1] == 0x8B) {
		return describe(FormatId::UNITY_PACKAGE);
	}
	if (ext == "cs") {
		return describe(FormatId::UNITY_SCRIPT);
	}
	if (is_unity_asset_extension(ext)) {
		if (!unity_yaml) {
			return describe(FormatId::UNITY_BINARY_ASSET);
		}
		if (ext == "unity") {
			return describe(FormatId::UNITY_SCENE);
		}
		if (ext == "prefab") {
			return describe(FormatId::UNITY_PREFAB);
		}
		if (ext == "mat") {
			return describe(FormatId::UNITY_MATERIAL);
		}
		return describe(FormatId::UNITY_YAML_ASSET);
	}

	// ---- Text and extension based formats. ----
	if (ext == "gltf") {
		return describe(FormatId::GLTF);
	}
	if (ext == "glb") {
		return describe(FormatId::GLB); // damaged magic still gets the glTF advice
	}
	if (ext == "fbx") {
		return describe(FormatId::FBX_BINARY);
	}
	if (ext == "obj") {
		return describe(FormatId::OBJ);
	}
	if (ext == "mtl") {
		return describe(FormatId::MTL);
	}
	if (ext == "dae" || (head_has(h, t0, "<?xml") && text_has(h, "<COLLADA"))) {
		return describe(FormatId::COLLADA);
	}
	if (ext == "stl") {
		// Binary STL: 80 byte header, u32 triangle count, 50 bytes per triangle. Some binary files
		// start with "solid", so the size check decides.
		if (h.size() >= 84 && p_probe.size > 0) {
			const uint64_t count = read_u32le(h, 80);
			if (84 + count * 50 == p_probe.size) {
				return describe(FormatId::STL_BINARY);
			}
		}
		return describe(head_has(h, t0, "solid") ? FormatId::STL_ASCII : FormatId::STL_BINARY);
	}
	if (ext == "ply" || head_has(h, 0, "ply\n") || head_has(h, 0, "ply\r\n")) {
		return describe(FormatId::PLY);
	}
	if (ext == "vox") {
		return describe(FormatId::MAGICAVOXEL);
	}
	if (ext == "usda" || head_has(h, t0, "#usda")) {
		return describe(FormatId::USD_ASCII);
	}
	if (ext == "usdc") {
		return describe(FormatId::USD_CRATE);
	}
	if (ext == "usd") {
		return describe(FormatId::USD_ASCII); // binary crates were handled by magic above
	}
	if (ext == "usdz") {
		return describe(FormatId::USDZ);
	}
	if (ext == "3ds" && h.size() >= 2 && h[0] == 0x4D && h[1] == 0x4D) {
		return describe(FormatId::AUTODESK_3DS);
	}
	if (ext == "ma" || ext == "mb") {
		return describe(FormatId::MAYA);
	}
	if (ext == "max") {
		return describe(FormatId::MAX);
	}
	if (ext == "c4d") {
		return describe(FormatId::C4D);
	}
	if (ext == "skp") {
		return describe(FormatId::SKETCHUP);
	}
	if (ext == "uasset" || ext == "umap") {
		FormatInfo bad = describe(ext == "umap" ? FormatId::UNREAL_MAP : FormatId::UNREAL_PACKAGE);
		bad.support = SupportLevel::UNSUPPORTED;
		bad.advice = "The file does not start with the Unreal package signature (damaged, or a different file type).";
		return bad;
	}
	if (ext == "uexp" || ext == "ubulk" || ext == "uptnl") {
		return describe(FormatId::UNREAL_COMPANION);
	}
	if (ext == "ucas") {
		return describe(FormatId::UNREAL_IOSTORE_CAS);
	}
	if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "tga" || ext == "exr" || ext == "hdr" || ext == "svg" || ext == "dds" || ext == "ktx" || ext == "ktx2") {
		return describe(FormatId::IMAGE);
	}
	if (ext == "wav" || ext == "ogg" || ext == "mp3") {
		return describe(FormatId::AUDIO);
	}
	return describe(FormatId::UNKNOWN);
}

} // namespace AssetBridge
