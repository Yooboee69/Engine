/**************************************************************************/
/*  test_import_plan.cpp                                                  */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone test (no engine needed), from modules/asset_bridge:
//   g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I. -Itests_standalone tests_standalone/test_import_plan.cpp -o t && ./t

#include "import_plan.h"
#include "test_util.h"

#include <set>
#include <string>
#include <vector>

using namespace AssetBridge;

static const char *GA = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static const char *GB = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
static const char *GC = "cccccccccccccccccccccccccccccccc";
static const char *GD = "dddddddddddddddddddddddddddddddd";
static const char *GE = "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee";

static PlanInput input(const std::string &p_path, const std::string &p_content, const std::string &p_guid = std::string()) {
	PlanInput in;
	in.path = p_path;
	in.guid = p_guid;
	in.probe.name = p_path;
	in.probe.size = p_content.size();
	const size_t n = std::min<size_t>(p_content.size(), 4096);
	in.probe.head.assign(p_content.begin(), p_content.begin() + n);
	in.probe.tail.assign(p_content.end() - n, p_content.end());
	return in;
}

static bool contains(const std::string &s, const std::string &part) {
	return s.find(part) != std::string::npos;
}

static bool has_warning(const std::vector<std::string> &w, const std::string &part) {
	for (const std::string &x : w) {
		if (contains(x, part)) {
			return true;
		}
	}
	return false;
}

static const PlanItem *find_item(const ImportPlan &p, const std::string &source) {
	for (const PlanItem &i : p.items) {
		if (i.source == source) {
			return &i;
		}
	}
	return nullptr;
}

static const std::string YAML_HEAD = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
static const std::string MAT_TEXT = YAML_HEAD +
		"--- !u!21 &2100000\nMaterial:\n  serializedVersion: 6\n  m_Name: Bark\n  m_Shader: {fileID: 46, guid: 0000000000000000f000000000000000, type: 0}\n  m_ShaderKeywords: \n  m_SavedProperties:\n    serializedVersion: 3\n"
		"    m_TexEnvs:\n    - _MainTex:\n        m_Texture: {fileID: 2800000, guid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, type: 3}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
		"    m_Floats:\n    - _Glossiness: 0.5\n    - _Metallic: 0\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n";
static const std::string PREFAB_TEXT = YAML_HEAD +
		"--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n  m_Name: Tree\n  m_IsActive: 1\n"
		"--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 1, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
		"--- !u!33 &102\nMeshFilter:\n  m_GameObject: {fileID: 100}\n  m_Mesh: {fileID: 4300000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 3}\n"
		"--- !u!23 &103\nMeshRenderer:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Materials:\n  - {fileID: 2100000, guid: cccccccccccccccccccccccccccccccc, type: 2}\n"
		"--- !u!114 &104\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n";

static void test_meta_guid() {
	CHECK_EQ_STR(parse_meta_guid("fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcdef\nMonoImporter:\n"), "0123456789abcdef0123456789abcdef");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789ABCDEF0123456789ABCDEF\r\n"), "0123456789abcdef0123456789abcdef");
	CHECK_EQ_STR(parse_meta_guid("guid:0123456789abcdef0123456789abcdef"), "0123456789abcdef0123456789abcdef");
	CHECK_EQ_STR(parse_meta_guid("  guid:   0123456789abcdef0123456789abcdef  \n"), "0123456789abcdef0123456789abcdef");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcde\n"), ""); // 31 chars
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcdeg\n"), ""); // not hex
	CHECK_EQ_STR(parse_meta_guid("fileFormatVersion: 2\n"), "");
	CHECK_EQ_STR(parse_meta_guid(""), "");
	CHECK_EQ_STR(parse_meta_guid("notguid: 0123456789abcdef0123456789abcdef\n"), "");
	// The first guid line wins; a malformed first one is not skipped over.
	CHECK_EQ_STR(parse_meta_guid("guid: bad\nguid: 0123456789abcdef0123456789abcdef\n"), "");
}

static void test_project_plan() {
	std::vector<PlanInput> in;
	in.push_back(input("Assets/Models/tree.fbx", std::string("Kaydara FBX Binary  \0\x1a\0", 23) + std::string(100, 'x'), GA));
	in.push_back(input("Assets/Models/tree.fbx.meta", "fileFormatVersion: 2\nguid: " + std::string(GA) + "\n"));
	in.push_back(input("Assets/Textures/bark.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(64, 0), GB));
	in.push_back(input("Assets/Materials/Bark.mat", MAT_TEXT, GC));
	in.push_back(input("Assets/Prefabs/Tree.prefab", PREFAB_TEXT, GD));
	in.push_back(input("Assets/Scenes/Main.unity", PREFAB_TEXT, GE));
	in.push_back(input("Assets/Scripts/Move.cs", "using UnityEngine;\npublic class Move : MonoBehaviour {}\n"));
	in.push_back(input("Assets/Data/stuff.asset", YAML_HEAD + "--- !u!114 &11400000\nMonoBehaviour:\n  m_Name: stuff\n"));
	in.push_back(input("Assets/Mystery.bin", std::string(50, 'q')));
	PlanOptions opt;
	ImportPlan plan = build_plan(in, opt);
	CHECK(plan.meta_files == 1);
	CHECK(plan.items.size() == 8);
	CHECK(plan.warnings.empty());

	const PlanItem *fbx = find_item(plan, "Assets/Models/tree.fbx");
	CHECK(fbx && fbx->action == PlanAction::COPY && fbx->target == "Assets/Models/tree.fbx" && fbx->guid == GA);
	const PlanItem *png = find_item(plan, "Assets/Textures/bark.png");
	CHECK(png && png->action == PlanAction::COPY && png->target == "Assets/Textures/bark.png");
	const PlanItem *mat = find_item(plan, "Assets/Materials/Bark.mat");
	CHECK(mat && mat->action == PlanAction::CONVERT_MATERIAL && mat->target == "Assets/Materials/Bark.tres");
	const PlanItem *prefab = find_item(plan, "Assets/Prefabs/Tree.prefab");
	CHECK(prefab && prefab->action == PlanAction::CONVERT_SCENE && prefab->target == "Assets/Prefabs/Tree.tscn");
	const PlanItem *scene = find_item(plan, "Assets/Scenes/Main.unity");
	CHECK(scene && scene->action == PlanAction::CONVERT_SCENE && scene->target == "Assets/Scenes/Main.tscn");
	const PlanItem *cs = find_item(plan, "Assets/Scripts/Move.cs");
	CHECK(cs && cs->action == PlanAction::REPORT_ONLY && cs->target.empty() && !cs->note.empty());
	CHECK(cs && cs->format.id == FormatId::UNITY_SCRIPT);
	const PlanItem *asset = find_item(plan, "Assets/Data/stuff.asset");
	CHECK(asset && asset->action == PlanAction::REPORT_ONLY && asset->target.empty());
	const PlanItem *mystery = find_item(plan, "Assets/Mystery.bin");
	CHECK(mystery && mystery->action == PlanAction::REPORT_ONLY && mystery->format.id == FormatId::UNKNOWN);
	CHECK(find_item(plan, "Assets/Models/tree.fbx.meta") == nullptr);

	// Sorted by source path.
	for (size_t i = 1; i < plan.items.size(); i++) {
		CHECK(plan.items[i - 1].source < plan.items[i].source);
	}

	// GUID map: copied and converted files only, pointing at what the Hub will write.
	CHECK(plan.assets.size() == 5);
	CHECK_EQ_STR(plan.assets[GA], "res://imported/Assets/Models/tree.fbx");
	CHECK_EQ_STR(plan.assets[GB], "res://imported/Assets/Textures/bark.png");
	CHECK_EQ_STR(plan.assets[GC], "res://imported/Assets/Materials/Bark.tres");
	CHECK_EQ_STR(plan.assets[GD], "res://imported/Assets/Prefabs/Tree.tscn");
	CHECK_EQ_STR(plan.assets[GE], "res://imported/Assets/Scenes/Main.tscn");
	CHECK_EQ_STR(summarize_plan(plan), "2 file(s) to copy, 1 material(s) and 2 scene/prefab(s) to convert, 3 listed but not imported (1 .meta file(s) read for references).");

	// Running the conversions with that map.
	ConvertOutput m = convert_item(*mat, MAT_TEXT, plan.assets, opt);
	CHECK(m.ok);
	CHECK_EQ_STR(m.text,
			"[gd_resource type=\"StandardMaterial3D\" format=3]\n"
			"\n"
			"[ext_resource type=\"Texture2D\" path=\"res://imported/Assets/Textures/bark.png\" id=\"1_tex\"]\n"
			"\n"
			"[resource]\n"
			"resource_name = \"Bark\"\n"
			"albedo_color = Color(1, 1, 1, 1)\n"
			"albedo_texture = ExtResource(\"1_tex\")\n"
			"metallic = 0\n"
			"roughness = 0.5\n");
	CHECK(m.warnings.empty());

	ConvertOutput p = convert_item(*prefab, PREFAB_TEXT, plan.assets, opt);
	CHECK(p.ok);
	// Tree: X mirror -> position (-1,0,0). The model is instanced as a whole (its sub-mesh choice is not honoured).
	CHECK_EQ_STR(p.text,
			"[gd_scene format=3]\n"
			"\n"
			"[ext_resource type=\"PackedScene\" path=\"res://imported/Assets/Models/tree.fbx\" id=\"1_scn\"]\n"
			"\n"
			"[node name=\"Tree\" parent=\".\" instance=ExtResource(\"1_scn\")]\n"
			"transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, -1, 0, 0)\n");
	CHECK(has_warning(p.warnings, "instanced as a whole"));
	CHECK(has_warning(p.warnings, "1 MonoBehaviour component not converted."));
	CHECK(has_warning(p.warnings, "Materials assigned in Unity to instanced models"));
	CHECK(!has_warning(p.warnings, "components not converted"));
}

static void test_options_and_collisions() {
	std::vector<PlanInput> in;
	in.push_back(input("Assets/a.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GA));
	PlanOptions opt;
	opt.root = "my pack/sub";
	ImportPlan plan = build_plan(in, opt);
	CHECK_EQ_STR(plan.assets[GA], "res://my pack/sub/Assets/a.png");
	CHECK_EQ_STR(plan.root, "my pack/sub");
	opt.root = "";
	plan = build_plan(in, opt);
	CHECK_EQ_STR(plan.assets[GA], "res://Assets/a.png");
	CHECK_EQ_STR(plan.root, "");
	CHECK(plan.warnings.empty());
	opt.root = "../outside";
	plan = build_plan(in, opt);
	CHECK_EQ_STR(plan.assets[GA], "res://imported/Assets/a.png");
	CHECK_EQ_STR(plan.root, "imported");
	CHECK(has_warning(plan.warnings, "not usable"));
	opt.root = "/abs";
	plan = build_plan(in, opt);
	CHECK_EQ_STR(plan.root, "imported");
	CHECK(has_warning(plan.warnings, "not usable"));
	opt.root = "pack:v2";
	plan = build_plan(in, opt);
	CHECK_EQ_STR(plan.assets[GA], "res://pack_v2/Assets/a.png");
	CHECK_EQ_STR(plan.root, "pack_v2");
	CHECK(plan.warnings.empty());

	// Names that collide ignoring case; converted names that collide.
	in.clear();
	in.push_back(input("Assets/Tex.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GA));
	in.push_back(input("Assets/tex.PNG", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GB));
	in.push_back(input("Assets/Tree.prefab", PREFAB_TEXT, GC));
	in.push_back(input("Assets/Tree.unity", PREFAB_TEXT, GD));
	opt = PlanOptions();
	plan = build_plan(in, opt);
	const PlanItem *t1 = find_item(plan, "Assets/Tex.png");
	const PlanItem *t2 = find_item(plan, "Assets/tex.PNG");
	CHECK(t1 && t2);
	CHECK(t1 && t1->target == "Assets/Tex.png");
	CHECK(t2 && t2->target == "Assets/tex_2.PNG");
	CHECK(has_warning(plan.warnings, "renamed to Assets/tex_2.PNG"));
	const PlanItem *pf = find_item(plan, "Assets/Tree.prefab");
	const PlanItem *un = find_item(plan, "Assets/Tree.unity");
	CHECK(pf && pf->target == "Assets/Tree.tscn");
	CHECK(un && un->target == "Assets/Tree_2.tscn");
	CHECK(has_warning(plan.warnings, "already taken"));
	CHECK_EQ_STR(plan.assets[GD], "res://imported/Assets/Tree_2.tscn");

	// Copies take their names before conversions: a copied Tree.tscn.png-like name never loses to a conversion.
	in.clear();
	in.push_back(input("Assets/Zed.mat", MAT_TEXT, GA));
	in.push_back(input("Assets/Zed.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GB));
	plan = build_plan(in, PlanOptions());
	CHECK(find_item(plan, "Assets/Zed.png")->target == "Assets/Zed.png");
	CHECK(find_item(plan, "Assets/Zed.mat")->target == "Assets/Zed.tres");

	// Same GUID twice: first one wins, warning.
	in.clear();
	in.push_back(input("Assets/a.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GA));
	in.push_back(input("Assets/b.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GA));
	plan = build_plan(in, PlanOptions());
	CHECK(plan.assets.size() == 1);
	CHECK_EQ_STR(plan.assets[GA], "res://imported/Assets/a.png");
	CHECK(has_warning(plan.warnings, "share the GUID"));

	// Files without a GUID are still planned but not in the map. Unsafe paths are skipped.
	in.clear();
	in.push_back(input("Assets/noguid.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0)));
	in.push_back(input("../evil.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GB));
	in.push_back(input("/abs/evil.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GC));
	plan = build_plan(in, PlanOptions());
	CHECK(plan.items.size() == 1);
	CHECK(plan.assets.empty());
	CHECK(has_warning(plan.warnings, "unsafe path"));

	// Empty input.
	plan = build_plan(std::vector<PlanInput>(), PlanOptions());
	CHECK(plan.items.empty() && plan.assets.empty() && plan.meta_files == 0);
	CHECK_EQ_STR(summarize_plan(plan), "0 file(s) to copy, 0 material(s) and 0 scene/prefab(s) to convert, 0 listed but not imported.");

	// Blender files are copied (they need Blender, the report says so).
	in.clear();
	in.push_back(input("Assets/rock.blend", "BLENDER-v300" + std::string(32, 0), GA));
	plan = build_plan(in, PlanOptions());
	CHECK(plan.items.size() == 1 && plan.items[0].action == PlanAction::COPY && plan.items[0].format.support == SupportLevel::NEEDS_TOOL);
}

static void test_convert_errors() {
	PlanOptions opt;
	AssetMap none;
	PlanItem mat;
	mat.source = "Assets/x.mat";
	mat.action = PlanAction::CONVERT_MATERIAL;
	ConvertOutput o = convert_item(mat, YAML_HEAD + "--- !u!1 &5\nGameObject:\n  m_Name: X\n", none, opt);
	CHECK(!o.ok && o.error.find("No Material") != std::string::npos);
	o = convert_item(mat, "", none, opt);
	CHECK(!o.ok);
	PlanItem scene;
	scene.source = "Assets/Level 1.unity";
	scene.action = PlanAction::CONVERT_SCENE;
	o = convert_item(scene, "", none, opt);
	CHECK(!o.ok && o.error.find("no readable") != std::string::npos);
	PlanItem rep;
	rep.action = PlanAction::REPORT_ONLY;
	o = convert_item(rep, MAT_TEXT, none, opt);
	CHECK(!o.ok && o.error.find("not converted") != std::string::npos);
	PlanItem cp;
	cp.action = PlanAction::COPY;
	o = convert_item(cp, MAT_TEXT, none, opt);
	CHECK(!o.ok);

	// A scene's root node is named after the file (without extension); plural wording of unsupported components.
	const std::string two = YAML_HEAD +
			"--- !u!1 &1\nGameObject:\n  m_Component:\n  - component: {fileID: 2}\n  - component: {fileID: 3}\n  - component: {fileID: 4}\n  m_Name: A\n  m_IsActive: 1\n"
			"--- !u!4 &2\nTransform:\n  m_GameObject: {fileID: 1}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
			"--- !u!114 &3\nMonoBehaviour:\n  m_GameObject: {fileID: 1}\n"
			"--- !u!114 &4\nMonoBehaviour:\n  m_GameObject: {fileID: 1}\n"
			"--- !u!1 &10\nGameObject:\n  m_Component:\n  - component: {fileID: 11}\n  m_Name: B\n  m_IsActive: 1\n"
			"--- !u!4 &11\nTransform:\n  m_GameObject: {fileID: 10}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n";
	o = convert_item(scene, two, none, opt);
	CHECK(o.ok);
	CHECK(contains(o.text, "[node name=\"Level 1\" type=\"Node3D\"]\n"));
	CHECK(has_warning(o.warnings, "2 MonoBehaviour components not converted."));

	// Axis option reaches the converter: Z mirror flips z, X mirror flips x.
	const std::string moved = YAML_HEAD +
			"--- !u!1 &1\nGameObject:\n  m_Component:\n  - component: {fileID: 2}\n  m_Name: M\n  m_IsActive: 1\n"
			"--- !u!4 &2\nTransform:\n  m_GameObject: {fileID: 1}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 1, y: 2, z: 3}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n";
	opt.axis = AxisMode::FLIP_Z;
	o = convert_item(scene, moved, none, opt);
	CHECK(contains(o.text, "1, 2, -3)"));
	opt.axis = AxisMode::FLIP_X;
	o = convert_item(scene, moved, none, opt);
	CHECK(contains(o.text, "-1, 2, 3)"));
	opt.axis = AxisMode::NONE;
	o = convert_item(scene, moved, none, opt);
	CHECK(contains(o.text, "1, 2, 3)"));

	// YAML problems become warnings and the conversion still runs when something usable remains.
	o = convert_item(mat, MAT_TEXT + "  bad: [1, 2}\n", none, opt);
	CHECK(o.ok);
}

static void test_describe_unreal() {
	UnrealInfo bad;
	bad.error = "oops";
	CHECK_EQ_STR(describe_unreal(bad), "Could not read the Unreal header: oops");
	UnrealInfo i;
	i.valid = true;
	i.ue4_version = 522;
	i.filter_editor_only = true;
	i.class_hints = { "StaticMesh", "Texture2D" };
	std::string s = describe_unreal(i);
	CHECK(contains(s, "Unreal Engine 4 package (file version 522, cooked)"));
	CHECK(contains(s, "Contains: StaticMesh, Texture2D."));
	CHECK(contains(s, "FBX or glTF"));
	i.ue5_version = 1010;
	i.filter_editor_only = false;
	s = describe_unreal(i);
	CHECK(contains(s, "Unreal Engine 5 package (file version 522 / UE5 1010, editor)"));
	i.class_hints.clear();
	s = describe_unreal(i);
	CHECK(contains(s, "could not be determined"));
}


// Cases added after mutation testing showed these behaviours were not pinned down.
static void test_helpers_and_details() {
	const std::string G32 = "0123456789abcdef0123456789abcdef";
	// .meta parsing: tabs, key must be exactly "guid:", length must be exactly 32.
	CHECK_EQ_STR(parse_meta_guid("\tguid: " + G32 + "\n"), G32);
	CHECK_EQ_STR(parse_meta_guid(" \t guid: " + G32 + "\n"), G32);
	CHECK_EQ_STR(parse_meta_guid("guid:\t" + G32 + "\n"), G32);
	CHECK_EQ_STR(parse_meta_guid("guid: " + G32 + "\t\n"), G32);
	CHECK_EQ_STR(parse_meta_guid("guid: " + G32 + " \t \r\n"), G32);
	CHECK_EQ_STR(parse_meta_guid("guidance: nothing here\nguid: " + G32 + "\n"), G32);
	CHECK_EQ_STR(parse_meta_guid("guid : " + G32 + "\n"), "");
	CHECK_EQ_STR(parse_meta_guid("guid: " + G32 + "0\n"), ""); // 33 characters
	CHECK_EQ_STR(parse_meta_guid("guid: " + G32.substr(0, 31) + "\n"), "");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcdeF\n"), G32.substr(0, 31) + "f");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcdeG\n"), "");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcde/\n"), "");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcde:\n"), "");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcde`\n"), "");
	CHECK_EQ_STR(parse_meta_guid("guid: 0123456789abcdef0123456789abcde@\n"), "");

	// Path helpers.
	CHECK_EQ_STR(PlanDetail::replace_extension("Assets/a.mat", ".tres"), "Assets/a.tres");
	CHECK_EQ_STR(PlanDetail::replace_extension("Assets/noext", ".tres"), "Assets/noext.tres");
	CHECK_EQ_STR(PlanDetail::replace_extension("noext", ".tres"), "noext.tres");
	CHECK_EQ_STR(PlanDetail::replace_extension("my.dir/noext", ".tres"), "my.dir/noext.tres");
	CHECK_EQ_STR(PlanDetail::replace_extension("a/b.c.d", ".x"), "a/b.c.x");
	CHECK_EQ_STR(PlanDetail::stem_of("Assets/Tree.prefab"), "Tree");
	CHECK_EQ_STR(PlanDetail::stem_of("Tree.prefab"), "Tree");
	CHECK_EQ_STR(PlanDetail::stem_of("a/b.c.d"), "b.c");
	CHECK_EQ_STR(PlanDetail::stem_of("a/noext"), "noext");
	CHECK_EQ_STR(PlanDetail::stem_of(".prefab"), ".prefab");
	CHECK_EQ_STR(PlanDetail::stem_of("a/.hidden"), ".hidden");
	CHECK_EQ_STR(PlanDetail::lower_text("AZaz09_-/"), "azaz09_-/");
	CHECK_EQ_STR(PlanDetail::lower_text("ABCDEFGHIJKLMNOPQRSTUVWXYZ"), "abcdefghijklmnopqrstuvwxyz");

	std::set<std::string> used;
	bool changed = true;
	CHECK_EQ_STR(PlanDetail::make_unique_path("Assets/Tex.png", used, changed), "Assets/Tex.png");
	CHECK(!changed);
	CHECK_EQ_STR(PlanDetail::make_unique_path("Assets/tex.PNG", used, changed), "Assets/tex_2.PNG");
	CHECK(changed);
	CHECK_EQ_STR(PlanDetail::make_unique_path("ASSETS/TEX.png", used, changed), "ASSETS/TEX_3.png");
	CHECK_EQ_STR(PlanDetail::make_unique_path("Z/Z.png", used, changed), "Z/Z.png");
	CHECK_EQ_STR(PlanDetail::make_unique_path("z/z.png", used, changed), "z/z_2.png");
	CHECK_EQ_STR(PlanDetail::make_unique_path("a.d/File", used, changed), "a.d/File");
	CHECK_EQ_STR(PlanDetail::make_unique_path("a.d/file", used, changed), "a.d/file_2"); // the dot is in the folder name
	CHECK(changed);
	CHECK_EQ_STR(PlanDetail::make_unique_path("a.d/file", used, changed), "a.d/file_3");

	// A report-only file with a GUID (a script) is not put in the GUID map; a file whose path needed
	// cleaning keeps its original source path and gets the cleaned target.
	std::vector<PlanInput> in;
	in.push_back(input("Assets/Move.cs", "using UnityEngine;\npublic class Move : MonoBehaviour {}\n", GA));
	in.push_back(input("Assets/we:ird.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0), GB));
	ImportPlan plan = build_plan(in, PlanOptions());
	CHECK(plan.items.size() == 2);
	CHECK(plan.assets.count(GA) == 0);
	CHECK(plan.assets.size() == 1);
	const PlanItem *weird = find_item(plan, "Assets/we:ird.png");
	CHECK(weird && weird->target == "Assets/we_ird.png");
	CHECK(find_item(plan, "Assets/Move.cs") != nullptr);
	CHECK_EQ_STR(plan.assets[GB], "res://imported/Assets/we_ird.png");

	// Colliding copies produce exactly one warning each; so do colliding conversions.
	in.clear();
	in.push_back(input("Assets/A.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0)));
	in.push_back(input("Assets/a.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0)));
	plan = build_plan(in, PlanOptions());
	CHECK(plan.warnings.size() == 1);
	CHECK(has_warning(plan.warnings, "Two files map to Assets/a.png; one was renamed to Assets/a_2.png."));
	in.clear();
	in.push_back(input("Assets/Tree.png", std::string("\x89PNG\r\n\x1a\n", 8) + std::string(16, 0)));
	in.push_back(input("Assets/Tree.tscn", std::string("[gd_scene format=3]\n")));
	in.push_back(input("Assets/Tree.prefab", PREFAB_TEXT));
	in.push_back(input("Assets/Tree.unity", PREFAB_TEXT));
	plan = build_plan(in, PlanOptions());
	int renamed_conv = 0;
	for (const std::string &w : plan.warnings) {
		if (contains(w, "was already taken")) {
			renamed_conv++;
		}
	}
	CHECK(renamed_conv >= 1);

	// describe_unreal prints the UE5 version whenever it is above zero.
	UnrealInfo info;
	info.valid = true;
	info.ue4_version = 522;
	info.ue5_version = 1;
	CHECK(contains(describe_unreal(info), "file version 522 / UE5 1"));
	info.ue5_version = 0;
	CHECK(!contains(describe_unreal(info), "UE5"));
	CHECK(contains(describe_unreal(info), "Unreal Engine 4 package"));
	info.ue5_version = 1000;
	CHECK(contains(describe_unreal(info), "Unreal Engine 5 package"));
}

static void test_convert_warnings() {
	PlanOptions opt;
	AssetMap none;
	PlanItem mat;
	mat.source = "Assets/x.mat";
	mat.action = PlanAction::CONVERT_MATERIAL;
	PlanItem scene;
	scene.source = "Assets/s.unity";
	scene.action = PlanAction::CONVERT_SCENE;

	// Material warnings from the reader, from the writer, and from the YAML parser all reach the caller.
	const std::string custom = YAML_HEAD + "--- !u!21 &2100000\nMaterial:\n  m_Name: M\n  m_Shader: {fileID: 4800000, guid: 1234567890abcdef1234567890abcdef, type: 3}\n  m_SavedProperties:\n    m_TexEnvs: []\n    m_Floats: []\n    m_Colors: []\n";
	ConvertOutput o = convert_item(mat, custom, none, opt);
	CHECK(o.ok && has_warning(o.warnings, "custom or Shader Graph shader"));
	CHECK(has_warning(o.warnings, "none of the usual colour or texture properties"));
	o = convert_item(mat, MAT_TEXT, none, opt); // the texture's GUID is not in the map
	CHECK(o.ok && has_warning(o.warnings, "is not among the imported files"));
	o = convert_item(mat, custom + "  bad: [1, 2}\n", none, opt);
	CHECK(o.ok && has_warning(o.warnings, "YAML: line "));
	CHECK(has_warning(o.warnings, "YAML: line 11: unexpected character in flow sequence"));

	// Scene warnings from the converter and from the writer; the YAML prefix also applies to scenes.
	const std::string head = YAML_HEAD +
			"--- !u!1 &1\nGameObject:\n  m_Component:\n  - component: {fileID: 2}\n  - component: {fileID: 3}\n  m_Name: Q\n  m_IsActive: 1\n"
			"--- !u!4 &2\nTransform:\n  m_GameObject: {fileID: 1}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n";
	const std::string nomesh = head + "--- !u!33 &3\nMeshFilter:\n  m_GameObject: {fileID: 1}\n  m_Mesh: {fileID: 0}\n";
	o = convert_item(scene, nomesh, none, opt);
	CHECK(o.ok && has_warning(o.warnings, "\"Q\": the mesh filter has no mesh."));
	const std::string unknown_model = head + "--- !u!33 &3\nMeshFilter:\n  m_GameObject: {fileID: 1}\n  m_Mesh: {fileID: 4300000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 3}\n";
	o = convert_item(scene, unknown_model, none, opt);
	CHECK(o.ok && has_warning(o.warnings, "was not imported; an empty node was written"));
	o = convert_item(scene, nomesh + "  bad: [1, 2}\n", none, opt);
	CHECK(o.ok && has_warning(o.warnings, "YAML: line "));

	// The axis option reaches the scene writer: the quad's back face is flipped for X mirroring and kept for Z mirroring.
	const std::string quad = head + "--- !u!33 &3\nMeshFilter:\n  m_GameObject: {fileID: 1}\n  m_Mesh: {fileID: 10210, guid: 0000000000000000e000000000000000, type: 0}\n";
	opt.axis = AxisMode::FLIP_X;
	o = convert_item(scene, quad, none, opt);
	CHECK(o.ok && contains(o.text, "flip_faces = true"));
	opt.axis = AxisMode::FLIP_Z;
	o = convert_item(scene, quad, none, opt);
	CHECK(o.ok && !contains(o.text, "flip_faces"));
	opt.axis = AxisMode::NONE;
	o = convert_item(scene, quad, none, opt);
	CHECK(o.ok && contains(o.text, "flip_faces = true"));

	// A scene with two root objects gets a synthetic root named after the file; node names cannot hold dots, so they become underscores.
	const std::string two_roots = head +
			"--- !u!1 &10\nGameObject:\n  m_Component:\n  - component: {fileID: 11}\n  m_Name: B\n  m_IsActive: 1\n"
			"--- !u!4 &11\nTransform:\n  m_GameObject: {fileID: 10}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n";
	scene.source = "Assets/.prefab";
	o = convert_item(scene, two_roots, none, opt);
	CHECK(o.ok && contains(o.text, "[node name=\"_prefab\" type=\"Node3D\"]\n"));
	scene.source = "Assets/Level.v2.unity";
	o = convert_item(scene, two_roots, none, opt);
	CHECK(o.ok && contains(o.text, "[node name=\"Level_v2\" type=\"Node3D\"]\n"));
}

int main() {
	test_meta_guid();
	test_project_plan();
	test_options_and_collisions();
	test_convert_errors();
	test_describe_unreal();
	test_helpers_and_details();
	test_convert_warnings();
	return finish("test_import_plan");
}
