#include "../asset_sniffer.h"
#include "test_util.h"

using namespace AssetBridge;

static Probe probe(const std::string &p_name, const std::string &p_head, uint64_t p_size = 0, const std::vector<uint8_t> &p_tail = {}) {
	Probe p;
	p.name = p_name;
	p.head.assign(p_head.begin(), p_head.end());
	p.size = p_size ? p_size : p_head.size();
	p.tail = p_tail;
	return p;
}

static std::string bytes(std::initializer_list<int> p_list) {
	std::string s;
	for (int b : p_list) {
		s.push_back((char)b);
	}
	return s;
}

int main() {
	// Generic formats.
	CHECK(detect(probe("a/b/Model.GLB", "glTF\x02\x00\x00\x00")).id == FormatId::GLB);
	CHECK(detect(probe("scene.gltf", "{\"asset\":{\"version\":\"2.0\"}}")).id == FormatId::GLTF);
	CHECK(detect(probe("x.fbx", std::string("Kaydara FBX Binary  \0\x1a\0", 23))).id == FormatId::FBX_BINARY);
	CHECK(detect(probe("x.fbx", "; FBX 7.4.0 project file\n")).id == FormatId::FBX_ASCII);
	CHECK(detect(probe("x.obj", "# Blender\nv 0 0 0\n")).id == FormatId::OBJ);
	CHECK(detect(probe("x.dae", "<?xml version=\"1.0\"?><COLLADA>")).id == FormatId::COLLADA);
	CHECK(detect(probe("x.ply", "ply\nformat ascii 1.0\n")).id == FormatId::PLY);
	CHECK(detect(probe("hero.vox", "VOX \x96\x00\x00\x00")).id == FormatId::MAGICAVOXEL);
	CHECK(detect(probe("t.PNG", "\x89PNG")).id == FormatId::IMAGE);
	CHECK(detect(probe("s.ogg", "OggS")).id == FormatId::AUDIO);
	CHECK(detect(probe("a.glb", "glTF")).support == SupportLevel::NATIVE);

	// STL: ASCII vs binary, including a binary file whose header starts with "solid".
	CHECK(detect(probe("a.stl", "solid cube\nfacet normal 0 0 1\n", 500)).id == FormatId::STL_ASCII);
	{
		std::string head(84, ' ');
		head.replace(0, 5, "solid");
		head[80] = 2; // two triangles
		head[81] = head[82] = head[83] = 0;
		CHECK(detect(probe("b.stl", head, 84 + 2 * 50)).id == FormatId::STL_BINARY);
		CHECK(detect(probe("b.stl", head, 84 + 2 * 50 + 7)).id == FormatId::STL_ASCII); // size mismatch: treated as text
	}

	// Blender.
	CHECK(detect(probe("m.blend", "BLENDER-v300RENDH")).id == FormatId::BLEND);
	CHECK(detect(probe("m.blend", bytes({ 0x1F, 0x8B, 8, 0 }))).id == FormatId::BLEND);
	CHECK(detect(probe("m.blend", "BLENDER")).support == SupportLevel::NEEDS_TOOL);

	// Unity.
	const std::string yaml = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1 &1\nGameObject:\n";
	CHECK(detect(probe("Assets/A.prefab", yaml)).id == FormatId::UNITY_PREFAB);
	CHECK(detect(probe("Assets/S.unity", yaml)).id == FormatId::UNITY_SCENE);
	CHECK(detect(probe("Assets/M.mat", yaml)).id == FormatId::UNITY_MATERIAL);
	CHECK(detect(probe("Assets/C.anim", yaml)).id == FormatId::UNITY_YAML_ASSET);
	CHECK(detect(probe("Assets/A.prefab", yaml)).support == SupportLevel::CONVERTIBLE);
	CHECK(detect(probe("Assets/Bin.prefab", "\x01\x02garbage")).id == FormatId::UNITY_BINARY_ASSET);
	CHECK(detect(probe("Assets/Bin.prefab", "\x01\x02garbage")).support == SupportLevel::INSPECT_ONLY);
	CHECK(detect(probe("Assets/A.fbx.meta", "fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcdef\n")).id == FormatId::UNITY_META);
	CHECK(detect(probe("pack.unitypackage", bytes({ 0x1F, 0x8B, 8 }))).id == FormatId::UNITY_PACKAGE);
	CHECK(detect(probe("pack.unitypackage", "not gzip")).id == FormatId::UNKNOWN); // wrong magic is not trusted by name
	CHECK(detect(probe("bundle.unity3d", "UnityFS\0\x00\x00", 100)).id == FormatId::UNITY_BUNDLE);
	CHECK(detect(probe("Player.cs", "using UnityEngine;")).id == FormatId::UNITY_SCRIPT);
	CHECK(detect(probe("Player.cs", "using UnityEngine;")).support == SupportLevel::UNSUPPORTED);

	// Unreal.
	CHECK(detect(probe("SM_Rock.uasset", bytes({ 0xC1, 0x83, 0x2A, 0x9E, 0xF9, 0xFF, 0xFF, 0xFF }))).id == FormatId::UNREAL_PACKAGE);
	CHECK(detect(probe("L_Main.umap", bytes({ 0xC1, 0x83, 0x2A, 0x9E }))).id == FormatId::UNREAL_MAP);
	CHECK(detect(probe("SM_Rock.uasset", "RIFFxxxx")).support == SupportLevel::UNSUPPORTED); // wrong magic
	CHECK(detect(probe("SM_Rock.uasset", bytes({ 0xC1, 0x83, 0x2A, 0x9E }))).support == SupportLevel::INSPECT_ONLY);
	CHECK(detect(probe("SM_Rock.uexp", "xx")).id == FormatId::UNREAL_COMPANION);
	CHECK(detect(probe("pakchunk0.utoc", "-==--==--==--==-")).id == FormatId::UNREAL_IOSTORE_TOC);
	CHECK(detect(probe("pakchunk0.ucas", "xx")).id == FormatId::UNREAL_IOSTORE_CAS);
	{
		// Build a pak tail: 30 bytes junk, magic, version 8, index offset 100, size 40, hash.
		std::vector<uint8_t> tail(30, 0x11);
		const uint8_t foot[] = { 0xE1, 0x12, 0x6F, 0x5A, 8, 0, 0, 0, 100, 0, 0, 0, 0, 0, 0, 0, 40, 0, 0, 0, 0, 0, 0, 0 };
		tail.insert(tail.end(), foot, foot + sizeof(foot));
		tail.insert(tail.end(), 20, 0x22);
		const FormatInfo f = detect(probe("pakchunk0-WindowsNoEditor.pak", "head", 4096, tail));
		CHECK(f.id == FormatId::UNREAL_PAK);
		PakFooter pf;
		CHECK(find_pak_footer(tail, 4096, pf));
		CHECK(pf.version == 8);
		CHECK(pf.index_offset == 100);
		CHECK(pf.index_size == 40);
		CHECK(!find_pak_footer(tail, 50, pf)); // index points past the end of a 50 byte file
		CHECK(detect(probe("x.pak", "head", 4096, std::vector<uint8_t>(64, 0))).id == FormatId::UNKNOWN);
	}

	// Detect-only formats and unknowns.
	CHECK(detect(probe("a.usda", "#usda 1.0\n")).id == FormatId::USD_ASCII);
	CHECK(detect(probe("a.usd", "PXR-USDC\x00")).id == FormatId::USD_CRATE);
	CHECK(detect(probe("a.usdz", "PK\x03\x04")).id == FormatId::USDZ);
	CHECK(detect(probe("a.skp", "x")).id == FormatId::SKETCHUP);
	CHECK(detect(probe("a.c4d", "x")).id == FormatId::C4D);
	CHECK(detect(probe("a.max", "x")).id == FormatId::MAX);
	CHECK(detect(probe("a.ma", "//Maya ASCII 2023")).id == FormatId::MAYA);
	CHECK(detect(probe("a.3ds", bytes({ 0x4D, 0x4D, 1, 2 }))).id == FormatId::AUTODESK_3DS);
	CHECK(detect(probe("README", "hello")).id == FormatId::UNKNOWN);
	CHECK(detect(probe("", "")).id == FormatId::UNKNOWN);
	CHECK(detect(probe("dir.v2/file", "x")).id == FormatId::UNKNOWN); // dot belongs to the folder, not the file

	// Magic bytes beat misleading or missing file names.
	CHECK(detect(probe("renamed.dat", "glTF\x02\x00\x00\x00")).id == FormatId::GLB);
	CHECK(detect(probe("renamed.dat", std::string("Kaydara FBX Binary  \0\x1a\0", 23))).id == FormatId::FBX_BINARY);
	CHECK(detect(probe("notes.txt", "; FBX 7.4.0 project file\n")).id == FormatId::UNKNOWN); // ASCII FBX is trusted only with .fbx
	CHECK(detect(probe("b.unity3d", "UnityWeb\0")).id == FormatId::UNITY_BUNDLE);
	CHECK(detect(probe("b.unity3d", "UnityRaw\0")).id == FormatId::UNITY_BUNDLE);
	CHECK(detect(probe("b.dat", "UnityFS\0")).id == FormatId::UNITY_BUNDLE);
	CHECK(detect(probe("renamed.dat", "VOX \x96\x00\x00\x00")).id == FormatId::MAGICAVOXEL);
	CHECK(detect(probe("renamed.dat", "PXR-USDC\x00")).id == FormatId::USD_CRATE);
	CHECK(detect(probe("renamed.dat", bytes({ 0xC1, 0x83, 0x2A, 0x9E }))).id == FormatId::UNREAL_PACKAGE);
	CHECK(detect(probe("renamed.bin", "-==--==--==--==-")).id == FormatId::UNREAL_IOSTORE_TOC);
	CHECK(detect(probe("renamed.bin", "BLENDER-v300")).id == FormatId::BLEND);
	CHECK(detect(probe("m.blend", bytes({ 0x28, 0xB5, 0x2F, 0xFD, 0 }))).id == FormatId::BLEND); // zstd-compressed
	CHECK(detect(probe("m.blend", bytes({ 0x28, 0xB6, 0x2F, 0xFD, 0 }))).id != FormatId::BLEND);
	CHECK(detect(probe("m.blend", bytes({ 0x1F, 0x8C, 8 }))).id != FormatId::BLEND);
	CHECK(detect(probe("m.blend", "junk")).id != FormatId::BLEND);
	CHECK(detect(probe("pack.unitypackage", bytes({ 0x1F, 0x8C, 8 }))).id == FormatId::UNKNOWN);

	// Other text formats found by content when the extension says nothing.
	CHECK(detect(probe("model.xml", "<?xml version=\"1.0\"?>\n<COLLADA xmlns=\"http://www.collada.org/2005/11/COLLADASchema\">")).id == FormatId::COLLADA);
	CHECK(detect(probe("model.xml", "<?xml version=\"1.0\"?>\n<other/>")).id == FormatId::UNKNOWN);
	CHECK(detect(probe("mesh.dat", "ply\nformat ascii 1.0\n")).id == FormatId::PLY);
	CHECK(detect(probe("mesh.dat", "ply\r\nformat ascii 1.0\r\n")).id == FormatId::PLY);
	CHECK(detect(probe("mesh.dat", "plyx")).id == FormatId::UNKNOWN);
	CHECK(detect(probe("scene.txt", "#usda 1.0\n")).id == FormatId::USD_ASCII);
	CHECK(detect(probe("scene.txt", "#usdb 1.0\n")).id == FormatId::UNKNOWN);
	CHECK(detect(probe("scene.txt", "  \n\n#usda 1.0\n")).id == FormatId::USD_ASCII); // leading blank space is skipped
	CHECK(detect(probe("a.usdc", "x")).id == FormatId::USD_CRATE);
	CHECK(detect(probe("a.mb", "FOR4")).id == FormatId::MAYA);
	CHECK(detect(probe("a.3ds", bytes({ 0x4D, 0x4E }))).id == FormatId::UNKNOWN);
	CHECK(detect(probe("a.3ds", bytes({ 0x4D }))).id == FormatId::UNKNOWN);

	// Byte order marks and leading whitespace in Unity text files.
	{
		const std::string bom = bytes({ 0xEF, 0xBB, 0xBF });
		CHECK(detect(probe("Assets/A.prefab", bom + yaml)).id == FormatId::UNITY_PREFAB);
		CHECK(detect(probe("Assets/A.prefab", "\n\n" + yaml)).id == FormatId::UNITY_PREFAB);
		CHECK(detect(probe("Assets/A.fbx.meta", bom + "fileFormatVersion: 2\n")).id == FormatId::UNITY_META);
		CHECK(detect(probe("Assets/A.png.meta", "guid: 0123456789abcdef0123456789abcdef\n")).id == FormatId::UNITY_META);
		CHECK(detect(probe("Assets/A.png.meta", "something else\n")).id == FormatId::UNKNOWN);
		// "%YAML" alone is not enough: it has to be Unity's tag line.
		CHECK(detect(probe("Assets/A.prefab", "%YAML 1.1\n--- !u!1 &1\n")).id == FormatId::UNITY_BINARY_ASSET);
		CHECK(detect(probe("Assets/A.prefab", "%YAML 1.1\n%TAG !u! tag:unity3d.org,2011:\n")).id == FormatId::UNITY_BINARY_ASSET);
	}

	// Every Unity asset extension: text form is YAML asset (or its specific kind), binary form is flagged.
	{
		static const char *const exts[] = { "unity", "prefab", "mat", "anim", "controller", "asset", "physicMaterial", "physicsMaterial2D", "overrideController", "mask", "flare", "lighting", "playable", "signal", "mixer", "cubemap", "renderTexture", "spriteatlas", "terrainlayer", "guiskin", "fontsettings", "brush", "preset", "inputactions", "shadergraph", "shadersubgraph" };
		for (const char *e : exts) {
			const std::string name = std::string("Assets/X.") + e;
			const FormatInfo text = detect(probe(name, yaml));
			const FormatInfo bin = detect(probe(name, "\x01\x02\x03 binary"));
			CHECK(text.source_engine == "Unity" && text.id != FormatId::UNITY_BINARY_ASSET && text.id != FormatId::UNKNOWN);
			CHECK(bin.id == FormatId::UNITY_BINARY_ASSET);
		}
	}

	// Extension lists of the plain formats.
	{
		static const char *const images[] = { "png", "jpg", "jpeg", "webp", "bmp", "tga", "exr", "hdr", "svg", "dds", "ktx", "ktx2" };
		for (const char *e : images) {
			CHECK(detect(probe(std::string("a.") + e, "x")).id == FormatId::IMAGE);
		}
		static const char *const audio[] = { "wav", "ogg", "mp3" };
		for (const char *e : audio) {
			CHECK(detect(probe(std::string("a.") + e, "x")).id == FormatId::AUDIO);
		}
		static const char *const unreal_companions[] = { "uexp", "ubulk", "uptnl" };
		for (const char *e : unreal_companions) {
			CHECK(detect(probe(std::string("a.") + e, "x")).id == FormatId::UNREAL_COMPANION);
		}
		CHECK(detect(probe("a.GLTF", "{}")).id == FormatId::GLTF); // extensions are case-insensitive
		CHECK(detect(probe("a.mtl", "newmtl x")).id == FormatId::MTL);
	}

	// Support levels are what the README promises.
	CHECK(detect(probe("a.obj", "v 0 0 0")).support == SupportLevel::NATIVE);
	CHECK(detect(probe("a.fbx", std::string("Kaydara FBX Binary  \0", 20))).support == SupportLevel::NATIVE);
	CHECK(detect(probe("a.dae", "<COLLADA>")).support == SupportLevel::NATIVE);
	CHECK(detect(probe("pack.unitypackage", bytes({ 0x1F, 0x8B, 8 }))).support == SupportLevel::CONVERTIBLE);
	CHECK(detect(probe("bundle.unity3d", "UnityFS\0", 100)).support == SupportLevel::INSPECT_ONLY || detect(probe("bundle.unity3d", "UnityFS\0", 100)).support == SupportLevel::UNSUPPORTED);
	CHECK(detect(probe("a.usda", "#usda 1.0")).support != SupportLevel::NATIVE);
	CHECK(std::string(support_level_name(SupportLevel::NATIVE)) == "Native");
	CHECK(std::string(support_level_name(SupportLevel::CONVERTIBLE)) == "Converted");
	CHECK(std::string(support_level_name(SupportLevel::NEEDS_TOOL)) == "Needs tool");
	CHECK(std::string(support_level_name(SupportLevel::INSPECT_ONLY)) == "Inspect only");
	CHECK(std::string(support_level_name(SupportLevel::UNSUPPORTED)) == "Not supported");
	CHECK(detect(probe("a.uasset", "RIFFxxxx")).id == FormatId::UNREAL_PACKAGE && detect(probe("a.umap", "RIFFxxxx")).id == FormatId::UNREAL_MAP);

	// STL binary-size rule with an exact boundary.
	{
		std::string head(84, 0);
		head[80] = 3;
		CHECK(detect(probe("c.stl", head, 84 + 3 * 50)).id == FormatId::STL_BINARY);
		CHECK(detect(probe("c.stl", head, 84 + 3 * 50 + 1)).id == FormatId::STL_BINARY); // no "solid": binary either way
		std::string solid = head;
		solid.replace(0, 5, "solid");
		CHECK(detect(probe("c.stl", solid, 84 + 3 * 50)).id == FormatId::STL_BINARY);
		CHECK(detect(probe("c.stl", solid, 84 + 3 * 51)).id == FormatId::STL_ASCII);
	}

	// PAK footer details.
	{
		auto make_tail = [](uint32_t p_version, uint64_t p_off, uint64_t p_size, size_t p_junk_before, size_t p_junk_after) {
			std::vector<uint8_t> t(p_junk_before, 0x11);
			const uint8_t magic[4] = { 0xE1, 0x12, 0x6F, 0x5A };
			t.insert(t.end(), magic, magic + 4);
			for (int b = 0; b < 4; b++) {
				t.push_back((uint8_t)(p_version >> (8 * b)));
			}
			for (int b = 0; b < 8; b++) {
				t.push_back((uint8_t)(p_off >> (8 * b)));
			}
			for (int b = 0; b < 8; b++) {
				t.push_back((uint8_t)(p_size >> (8 * b)));
			}
			t.insert(t.end(), p_junk_after, 0x22);
			return t;
		};
		PakFooter f;
		// The footer is exactly the 24 bytes of the tail: found at the very start of the tail.
		CHECK(find_pak_footer(make_tail(8, 100, 40, 0, 0), 4096, f) && f.version == 8);
		std::vector<uint8_t> shorter = make_tail(8, 100, 40, 0, 0);
		shorter.pop_back();
		CHECK(!find_pak_footer(shorter, 4096, f)); // too short
		// Footer at the last possible position of the search.
		CHECK(find_pak_footer(make_tail(11, 7, 9, 5, 20), 4096, f) && f.version == 11 && f.index_offset == 7 && f.index_size == 9);
		// Version limits.
		CHECK(!find_pak_footer(make_tail(0, 100, 40, 4, 0), 4096, f));
		CHECK(find_pak_footer(make_tail(1, 100, 40, 4, 0), 4096, f));
		CHECK(find_pak_footer(make_tail(32, 100, 40, 4, 0), 4096, f));
		CHECK(!find_pak_footer(make_tail(33, 100, 40, 4, 0), 4096, f));
		// Offset and size must fit in the file, each on its own.
		CHECK(find_pak_footer(make_tail(8, 4096, 0, 4, 0), 4096, f));
		CHECK(!find_pak_footer(make_tail(8, 4097, 0, 4, 0), 4096, f));
		CHECK(!find_pak_footer(make_tail(8, 0, 4097, 4, 0), 4096, f));
		CHECK(!find_pak_footer(make_tail(8, 100, 5000, 4, 0), 4096, f));
		CHECK(!find_pak_footer(make_tail(8, 0x8000000000000000ull, 40, 4, 0), 4096, f)); // negative offset
		// Two footers: the later one wins (an old one inside the data must not be preferred).
		{
			std::vector<uint8_t> a = make_tail(8, 10, 20, 0, 3);
			const std::vector<uint8_t> b = make_tail(9, 30, 40, 0, 0);
			a.insert(a.end(), b.begin(), b.end());
			CHECK(find_pak_footer(a, 4096, f) && f.version == 9 && f.index_offset == 30);
		}
		// Little-endian offsets use all eight bytes.
		CHECK(find_pak_footer(make_tail(8, 0x0102030405ull, 0x0A0B0Cull, 0, 0), 0x0102030405ull + 100, f) && f.index_offset == 0x0102030405ll && f.index_size == 0x0A0B0Cll);
	}

	// Every format has a stable key and advice; keys are unique.
	for (int i = 0; i < (int)FormatId::FORMAT_COUNT; i++) {
		const FormatInfo f = describe((FormatId)i);
		CHECK(!f.key.empty());
		CHECK(!f.advice.empty());
		for (int j = 0; j < i; j++) {
			CHECK(f.key != describe((FormatId)j).key);
		}
	}

	// Garbage never crashes.
	for (int n = 0; n < 200; n++) {
		Probe p;
		p.name = "f" + std::to_string(n) + (n % 3 == 0 ? ".stl" : n % 3 == 1 ? ".pak" : ".prefab");
		for (int k = 0; k < n; k++) {
			p.head.push_back((uint8_t)(k * 37 + n));
		}
		p.tail = p.head;
		p.size = (uint64_t)n * 3;
		(void)detect(p);
	}
	return finish("test_sniffer");
}
