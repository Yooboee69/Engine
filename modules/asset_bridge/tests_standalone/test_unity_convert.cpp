/**************************************************************************/
/*  test_unity_convert.cpp                                                */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone test (no engine needed), from modules/asset_bridge:
//   g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I. -Itests_standalone tests_standalone/test_unity_convert.cpp -o t && ./t
//
// Expected texts below were derived by hand (rotation matrices, mirror rules, engine defaults),
// not copied from the program's output.

#include "godot_text_writer.h"
#include "test_util.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace AssetBridge;

static const char *HEAD = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
static const char *GUID_A = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static const char *GUID_B = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
static const char *GUID_C = "cccccccccccccccccccccccccccccccc";
static const char *GUID_D = "dddddddddddddddddddddddddddddddd";

static std::vector<UnityYaml::Document> parse_docs(const std::string &p_body) {
	UnityYaml::ParseResult r = UnityYaml::parse(std::string(HEAD) + p_body);
	CHECK(r.errors.empty());
	for (const std::string &e : r.errors) {
		std::printf("  parse error: %s\n", e.c_str());
	}
	return r.docs;
}

static bool has_warning(const std::vector<std::string> &p_warnings, const std::string &p_part) {
	for (const std::string &w : p_warnings) {
		if (w.find(p_part) != std::string::npos) {
			return true;
		}
	}
	return false;
}

static bool contains(const std::string &p_text, const std::string &p_part) {
	return p_text.find(p_part) != std::string::npos;
}

// ---------------------------------------------------------------------------------------------
// Deterministic pseudo random numbers
static uint64_t g_rng = 0x9E3779B97F4A7C15ULL;
static double rnd() {
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (double)(g_rng >> 11) / (double)(1ULL << 53) * 2.0 - 1.0;
}

static bool near_vec(const Vec3 &a, const Vec3 &b, double eps = 1e-9) {
	return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps && std::fabs(a.z - b.z) <= eps;
}

static void test_math() {
	const AxisMode modes[3] = { AxisMode::FLIP_X, AxisMode::FLIP_Z, AxisMode::NONE };
	for (int i = 0; i < 300; i++) {
		const Quat q = normalized(Quat{ rnd(), rnd(), rnd(), rnd() });
		const Vec3 v{ rnd() * 5, rnd() * 5, rnd() * 5 };
		for (AxisMode mode : modes) {
			// A mirrored scene must rotate a mirrored vector exactly like the original rotated the original.
			const Vec3 expected = convert_position(rotate_vector(q, v), mode);
			const Vec3 got = rotate_vector(convert_rotation(q, mode), convert_position(v, mode));
			CHECK(near_vec(expected, got));
			// Lights and cameras: Unity forward (+Z) mapped through the mirror must equal Godot forward (-Z).
			const Vec3 unity_forward = rotate_vector(q, Vec3{ 0, 0, 1 });
			const Vec3 godot_forward = rotate_vector(convert_forward_rotation(q, mode), Vec3{ 0, 0, -1 });
			CHECK(near_vec(convert_position(unity_forward, mode), godot_forward));
			// The Godot rotation is a proper rotation: orthonormal, determinant +1.
			const Mat3 m = quat_to_matrix(convert_forward_rotation(q, mode));
			const double det = m.m[0][0] * (m.m[1][1] * m.m[2][2] - m.m[1][2] * m.m[2][1]) - m.m[0][1] * (m.m[1][0] * m.m[2][2] - m.m[1][2] * m.m[2][0]) + m.m[0][2] * (m.m[1][0] * m.m[2][1] - m.m[1][1] * m.m[2][0]);
			CHECK_NEAR(det, 1.0, 1e-9);
		}
		// The matrix agrees with the vector rotation.
		const Mat3 m = quat_to_matrix(q);
		const Vec3 mv{ m.m[0][0] * v.x + m.m[0][1] * v.y + m.m[0][2] * v.z, m.m[1][0] * v.x + m.m[1][1] * v.y + m.m[1][2] * v.z, m.m[2][0] * v.x + m.m[2][1] * v.y + m.m[2][2] * v.z };
		CHECK(near_vec(mv, rotate_vector(q, v)));
	}

	// Fixed cases.
	const double s = std::sqrt(0.5);
	const Quat y90{ 0, s, 0, s };
	const Quat y180 = quat_mul(y90, y90);
	CHECK_NEAR(y180.y, 1.0, 1e-12);
	CHECK_NEAR(y180.w, 0.0, 1e-12);
	CHECK(near_vec(rotate_vector(y90, Vec3{ 0, 0, 1 }), Vec3{ 1, 0, 0 }, 1e-12)); // +Z turned 90 degrees about +Y gives +X
	// Position mirrors.
	CHECK(near_vec(convert_position(Vec3{ 1, 2, 3 }, AxisMode::FLIP_X), Vec3{ -1, 2, 3 }, 0));
	CHECK(near_vec(convert_position(Vec3{ 1, 2, 3 }, AxisMode::FLIP_Z), Vec3{ 1, 2, -3 }, 0));
	CHECK(near_vec(convert_position(Vec3{ 1, 2, 3 }, AxisMode::NONE), Vec3{ 1, 2, 3 }, 0));
	// Scale goes on the columns of the basis.
	const Quat z90{ 0, 0, s, s };
	const Mat3 b = basis_from_trs(z90, Vec3{ 2, 3, 4 });
	CHECK_NEAR(b.m[1][0], 2.0, 1e-12); // column 0 is scaled by x scale 2: rotated X axis is +Y
	CHECK_NEAR(b.m[0][1], -3.0, 1e-12); // column 1 scaled by 3: rotated Y axis is -X
	CHECK_NEAR(b.m[2][2], 4.0, 1e-12);
	// The matrix of a non-unit quaternion is the matrix of its normalised form.
	const Mat3 scaled = quat_to_matrix(Quat{ 0, 0, 0, 2 });
	CHECK_NEAR(scaled.m[0][0], 1.0, 1e-12);
	CHECK_NEAR(scaled.m[1][1], 1.0, 1e-12);
	CHECK_NEAR(scaled.m[0][1], 0.0, 1e-12);
	const Mat3 y90m = quat_to_matrix(Quat{ 0, 3, 0, 3 });
	CHECK_NEAR(y90m.m[0][2], 1.0, 1e-12);
	CHECK_NEAR(y90m.m[2][0], -1.0, 1e-12);
	CHECK_NEAR(y90m.m[1][1], 1.0, 1e-12);
	CHECK_NEAR(y90m.m[0][0], 0.0, 1e-12);
	// Missing components take the default; a non-map takes the whole default.
	{
		std::vector<UnityYaml::Document> d = parse_docs("--- !u!4 &1\nTransform:\n  a: {x: 2}\n  b: {x: 2, y: 3}\n  c: 5\n  d: {y: 3}\n");
		const UnityYaml::Node &body = d[0].body;
		const Vec3 with_def = read_vec3(body.at("a"), Vec3{ 7, 8, 9 });
		CHECK(with_def.x == 2 && with_def.y == 8 && with_def.z == 9);
		const Vec3 without = read_vec3(body.at("a"));
		CHECK(without.x == 2 && without.y == 0 && without.z == 0);
		const Vec3 two = read_vec3(body.at("b"), Vec3{ 1, 1, 1 });
		CHECK(two.x == 2 && two.y == 3 && two.z == 1);
		const Vec3 nonmap = read_vec3(body.at("c"), Vec3{ 4, 5, 6 });
		CHECK(nonmap.x == 4 && nonmap.y == 5 && nonmap.z == 6);
		const Vec3 only_y = read_vec3(body.at("d"), Vec3{ 7, 8, 9 });
		CHECK(only_y.x == 7 && only_y.y == 3 && only_y.z == 9);
		const Vec3 absent = read_vec3(body.at("zzz"), Vec3{ 4, 5, 6 });
		CHECK(absent.z == 6);
	}
	// A zero quaternion falls back to identity instead of dividing by zero.
	const Mat3 id = quat_to_matrix(Quat{ 0, 0, 0, 0 });
	CHECK_NEAR(id.m[0][0], 1.0, 0);
	CHECK_NEAR(id.m[1][1], 1.0, 0);
}

static void test_format() {
	CHECK_EQ_STR(fmt_num(0), "0");
	CHECK_EQ_STR(fmt_num(-0.0), "0");
	CHECK_EQ_STR(fmt_num(1), "1");
	CHECK_EQ_STR(fmt_num(-2.5), "-2.5");
	CHECK_EQ_STR(fmt_num(0.1 + 0.2), "0.3");
	CHECK_EQ_STR(fmt_num(1e-9), "0");
	CHECK_EQ_STR(fmt_num(-1e-9), "0");
	CHECK_EQ_STR(fmt_num(100), "100");
	CHECK_EQ_STR(fmt_num(0.000001), "0.000001");
	CHECK_EQ_STR(fmt_num(NAN), "0");
	CHECK_EQ_STR(fmt_num(INFINITY), "0");
	CHECK_EQ_STR(fmt_num(1e30), "1000000000000000");
	CHECK_EQ_STR(quote_text("a\"b\\c\nd"), "\"a\\\"b\\\\c\\nd\"");
	CHECK_EQ_STR(quote_text("a\tb"), "\"a\\tb\"");
	CHECK_EQ_STR(quote_text(std::string("a") + char(1) + "b"), "\"a b\"");
	CHECK_EQ_STR(quote_text("plain"), "\"plain\"");
	CHECK_EQ_STR(transform_text(Vec3(), Quat(), Vec3{ 1, 1, 1 }), "");
	CHECK_EQ_STR(transform_text(Vec3{ 1, 0, 0 }, Quat(), Vec3{ 1, 1, 1 }), "Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0)");
	CHECK_EQ_STR(transform_text(Vec3(), Quat(), Vec3{ 2, 3, 4 }), "Transform3D(2, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0)");

	CHECK_EQ_STR(sanitize_node_name("A.B"), "A_B");
	CHECK_EQ_STR(sanitize_node_name("a:b@c/d\"e%f"), "a_b_c_d_e_f");
	CHECK_EQ_STR(sanitize_node_name("a\\b"), "a_b");
	CHECK_EQ_STR(sanitize_node_name("a\tb"), "a_b");
	CHECK_EQ_STR(sanitize_node_name(""), "Node");
	CHECK_EQ_STR(sanitize_node_name("   "), "Node");
	CHECK_EQ_STR(sanitize_node_name("  Tree 1  "), "Tree 1");
}

// ---------------------------------------------------------------------------------------------
// Materials

static std::string material_doc(const std::string &p_name, const std::string &p_shader_guid, const std::string &p_keywords, const std::string &p_props, const std::string &p_valid_keywords = std::string()) {
	std::string valid;
	if (!p_valid_keywords.empty()) {
		valid = "  m_ValidKeywords:\n  - " + p_valid_keywords + "\n";
	}
	return "--- !u!21 &2100000\nMaterial:\n  serializedVersion: 6\n  m_Name: " + p_name + "\n  m_Shader: {fileID: 46, guid: " + p_shader_guid + ", type: 0}\n  m_ShaderKeywords: " + p_keywords + "\n" + valid + "  m_SavedProperties:\n    serializedVersion: 3\n" + p_props;
}

static MaterialDesc material_from(const std::string &p_body) {
	std::vector<UnityYaml::Document> docs = parse_docs(p_body);
	CHECK(docs.size() == 1);
	return docs.empty() ? MaterialDesc() : parse_material(docs[0]);
}

static const char *BUILTIN_SHADER = "0000000000000000f000000000000000";

static void test_materials() {
	// Standard shader with albedo + normal map, tiling, empty occlusion slot.
	const std::string standard =
			"    m_TexEnvs:\n"
			"    - _BumpMap:\n"
			"        m_Texture: {fileID: 2800000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 3}\n"
			"        m_Scale: {x: 1, y: 1}\n"
			"        m_Offset: {x: 0, y: 0}\n"
			"    - _MainTex:\n"
			"        m_Texture: {fileID: 2800000, guid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, type: 3}\n"
			"        m_Scale: {x: 2, y: 3}\n"
			"        m_Offset: {x: 0, y: 0}\n"
			"    - _OcclusionMap:\n"
			"        m_Texture: {fileID: 0}\n"
			"        m_Scale: {x: 1, y: 1}\n"
			"        m_Offset: {x: 0, y: 0}\n"
			"    m_Floats:\n"
			"    - _BumpScale: 0.5\n"
			"    - _Glossiness: 0.25\n"
			"    - _Metallic: 0.8\n"
			"    - _Mode: 0\n"
			"    m_Colors:\n"
			"    - _Color: {r: 0.5, g: 0.25, b: 1, a: 1}\n"
			"    - _EmissionColor: {r: 0, g: 0, b: 0, a: 1}\n";
	MaterialDesc m = material_from(material_doc("Brick", BUILTIN_SHADER, "_NORMALMAP", standard));
	CHECK_EQ_STR(m.name, "Brick");
	CHECK(m.family == ShaderFamily::STANDARD);
	CHECK(!m.custom_shader);
	CHECK_NEAR(m.albedo.r, 0.5, 1e-12);
	CHECK_NEAR(m.albedo.g, 0.25, 1e-12);
	CHECK_NEAR(m.albedo.b, 1.0, 1e-12);
	CHECK(m.albedo_tex.has_texture());
	CHECK_EQ_STR(m.albedo_tex.ref.guid, GUID_B);
	CHECK_NEAR(m.albedo_tex.scale_x, 2.0, 0);
	CHECK_NEAR(m.albedo_tex.scale_y, 3.0, 0);
	CHECK(m.normal_tex.has_texture());
	CHECK_EQ_STR(m.normal_tex.ref.guid, GUID_A);
	CHECK_NEAR(m.normal_scale, 0.5, 0);
	CHECK(!m.occlusion_tex.has_texture());
	CHECK_NEAR(m.metallic, 0.8, 0);
	CHECK_NEAR(m.smoothness, 0.25, 0);
	CHECK(!m.emission_enabled);
	CHECK(m.alpha == MaterialAlpha::SOLID);
	CHECK(!m.double_sided);
	CHECK(m.warnings.empty());

	AssetMap assets;
	assets[GUID_A] = "res://Assets/Tex/brick_n.png";
	assets[GUID_B] = "res://Assets/Tex/brick.png";
	WriteResult w = write_material_tres(m, assets);
	const std::string want_tres =
			"[gd_resource type=\"StandardMaterial3D\" format=3]\n"
			"\n"
			"[ext_resource type=\"Texture2D\" path=\"res://Assets/Tex/brick.png\" id=\"1_tex\"]\n"
			"[ext_resource type=\"Texture2D\" path=\"res://Assets/Tex/brick_n.png\" id=\"2_tex\"]\n"
			"\n"
			"[resource]\n"
			"resource_name = \"Brick\"\n"
			"albedo_color = Color(0.5, 0.25, 1, 1)\n"
			"albedo_texture = ExtResource(\"1_tex\")\n"
			"metallic = 0.8\n"
			"roughness = 0.75\n"
			"normal_enabled = true\n"
			"normal_scale = 0.5\n"
			"normal_texture = ExtResource(\"2_tex\")\n"
			"uv1_scale = Vector3(2, 3, 1)\n";
	CHECK_EQ_STR(w.text, want_tres);
	CHECK(w.warnings.empty());

	// A texture that was not imported is left out and reported.
	AssetMap partial;
	partial[GUID_B] = "res://Assets/Tex/brick.png";
	WriteResult w2 = write_material_tres(m, partial);
	CHECK(!contains(w2.text, "normal_texture"));
	CHECK(!contains(w2.text, "normal_enabled"));
	CHECK(has_warning(w2.warnings, "normal texture"));
	CHECK(has_warning(w2.warnings, GUID_A));

	// URP lit, transparent, two-sided.
	m = material_from(material_doc("Glass", BUILTIN_SHADER, "",
			"    m_TexEnvs:\n"
			"    - _BaseMap:\n"
			"        m_Texture: {fileID: 2800000, guid: cccccccccccccccccccccccccccccccc, type: 3}\n"
			"        m_Scale: {x: 1, y: 1}\n"
			"        m_Offset: {x: 0.5, y: 0.25}\n"
			"    m_Floats:\n"
			"    - _Surface: 1\n"
			"    - _Cull: 0\n"
			"    - _Smoothness: 0.9\n"
			"    m_Colors:\n"
			"    - _BaseColor: {r: 0.1, g: 0.2, b: 0.3, a: 0.4}\n"));
	CHECK(m.family == ShaderFamily::URP_LIT);
	CHECK(m.alpha == MaterialAlpha::BLEND);
	CHECK(m.double_sided);
	CHECK_NEAR(m.albedo.a, 0.4, 1e-12);
	CHECK_NEAR(m.albedo.r, 0.1, 1e-12);
	CHECK_EQ_STR(m.albedo_tex.ref.guid, GUID_C);
	CHECK_NEAR(m.smoothness, 0.9, 0);
	assets[GUID_C] = "res://glass.png";
	w = write_material_tres(m, assets);
	CHECK(contains(w.text, "transparency = 1\n"));
	CHECK(contains(w.text, "cull_mode = 2\n"));
	CHECK(contains(w.text, "albedo_color = Color(0.1, 0.2, 0.3, 0.4)\n"));
	CHECK(contains(w.text, "roughness = 0.1\n"));
	CHECK(contains(w.text, "uv1_offset = Vector3(0.5, 0.25, 0)\n"));
	CHECK(!contains(w.text, "uv1_scale"));
	CHECK(has_warning(w.warnings, "offset"));

	// Alpha cutout: Standard _Mode 1, URP _AlphaClip, and the keyword route.
	m = material_from(material_doc("Leaf", BUILTIN_SHADER, "_ALPHATEST_ON", "    m_Floats:\n    - _Mode: 1\n    - _Cutoff: 0.3\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.alpha == MaterialAlpha::CUTOUT);
	CHECK_NEAR(m.alpha_cutoff, 0.3, 0);
	w = write_material_tres(m, assets);
	CHECK(contains(w.text, "transparency = 2\nalpha_scissor_threshold = 0.3\n"));
	m = material_from(material_doc("Clip", BUILTIN_SHADER, "", "    m_Floats:\n    - _AlphaClip: 1\n    m_Colors:\n    - _BaseColor: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.alpha == MaterialAlpha::CUTOUT);
	m = material_from(material_doc("Kw", BUILTIN_SHADER, "_ALPHATEST_ON", "    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.alpha == MaterialAlpha::CUTOUT);
	m = material_from(material_doc("Fade", BUILTIN_SHADER, "_ALPHABLEND_ON", "    m_Floats:\n    - _Mode: 2\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.alpha == MaterialAlpha::BLEND);
	m = material_from(material_doc("Trans", BUILTIN_SHADER, "", "    m_Floats:\n    - _Mode: 3\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.alpha == MaterialAlpha::BLEND);

	// HDR emission: colour is normalised, the excess goes into the multiplier.
	m = material_from(material_doc("Lava", BUILTIN_SHADER, "_EMISSION", "    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n    - _EmissionColor: {r: 4, g: 2, b: 0, a: 1}\n"));
	CHECK(m.emission_enabled);
	w = write_material_tres(m, assets);
	CHECK(contains(w.text, "emission_enabled = true\nemission = Color(1, 0.5, 0, 1)\nemission_energy_multiplier = 4\n"));
	// Colour below 1 needs no multiplier.
	m = material_from(material_doc("Dim", BUILTIN_SHADER, "", "    m_Colors:\n    - _EmissionColor: {r: 0.5, g: 0, b: 0, a: 1}\n"));
	w = write_material_tres(m, assets);
	CHECK(contains(w.text, "emission = Color(0.5, 0, 0, 1)\n"));
	CHECK(!contains(w.text, "emission_energy_multiplier"));
	// Black emission colour with no texture: off.
	m = material_from(material_doc("None", BUILTIN_SHADER, "", "    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n    - _EmissionColor: {r: 0, g: 0, b: 0, a: 1}\n"));
	w = write_material_tres(m, assets);
	CHECK(!contains(w.text, "emission"));

	// Metallic map and occlusion map and emission map.
	m = material_from(material_doc("Metal", BUILTIN_SHADER, "", "    m_TexEnvs:\n"
																"    - _MetallicGlossMap:\n        m_Texture: {fileID: 2800000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 3}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
																"    - _OcclusionMap:\n        m_Texture: {fileID: 2800000, guid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, type: 3}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
																"    - _EmissionMap:\n        m_Texture: {fileID: 2800000, guid: cccccccccccccccccccccccccccccccc, type: 3}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
																"    m_Floats:\n    - _Metallic: 0.2\n    - _OcclusionStrength: 0.6\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n    - _EmissionColor: {r: 1, g: 1, b: 1, a: 1}\n"));
	assets[GUID_A] = "res://a.png";
	assets[GUID_B] = "res://b.png";
	assets[GUID_C] = "res://c.png";
	w = write_material_tres(m, assets);
	CHECK(contains(w.text, "metallic = 1\nmetallic_texture = ExtResource(\"1_tex\")\n")); // map replaces the slider
	CHECK(!contains(w.text, "metallic = 0.2"));
	CHECK(contains(w.text, "ao_enabled = true\nao_light_affect = 0.6\nao_texture = ExtResource(\"2_tex\")\nao_texture_channel = 1\n"));
	CHECK(contains(w.text, "emission_operator = 1\nemission_texture = ExtResource(\"3_tex\")\n"));
	CHECK(has_warning(m.warnings, "smoothness"));

	// HDRP mask map.
	m = material_from(material_doc("H", BUILTIN_SHADER, "", "    m_TexEnvs:\n"
															"    - _BaseColorMap:\n        m_Texture: {fileID: 2800000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 3}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
															"    - _MaskMap:\n        m_Texture: {fileID: 2800000, guid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, type: 3}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
															"    m_Colors:\n    - _BaseColor: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.family == ShaderFamily::HDRP_LIT);
	CHECK_EQ_STR(m.albedo_tex.ref.guid, GUID_A);
	CHECK_EQ_STR(m.metallic_tex.ref.guid, GUID_B);
	CHECK(has_warning(m.warnings, "mask map"));

	// Custom shader, unknown family, not a material, clamping, built-in default texture (zero guid).
	m = material_from(material_doc("Fancy", GUID_D, "", "    m_Colors:\n    - _Color: {r: 1, g: 0, b: 0, a: 1}\n"));
	CHECK(m.custom_shader);
	CHECK(has_warning(m.warnings, "custom"));
	m = material_from(material_doc("Bare", BUILTIN_SHADER, "", "    m_Floats:\n    - _Foo: 1\n"));
	CHECK(m.family == ShaderFamily::UNKNOWN);
	CHECK(has_warning(m.warnings, "none of the usual"));
	m = material_from(material_doc("Clamp", BUILTIN_SHADER, "", "    m_Floats:\n    - _Metallic: 5\n    - _Glossiness: -1\n    - _Cutoff: 9\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK_NEAR(m.metallic, 1.0, 0);
	CHECK_NEAR(m.smoothness, 0.0, 0);
	CHECK_NEAR(m.alpha_cutoff, 1.0, 0);
	m = material_from(material_doc("Def", BUILTIN_SHADER, "", "    m_TexEnvs:\n    - _MainTex:\n        m_Texture: {fileID: 10300, guid: 0000000000000000f000000000000000, type: 0}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.albedo_tex.has_texture()); // a built-in default texture is still a reference; the writer reports it as not imported
	w = write_material_tres(m, assets);
	CHECK(!contains(w.text, "albedo_texture"));
	CHECK(has_warning(w.warnings, "albedo texture"));
	m = material_from(material_doc("Def2", BUILTIN_SHADER, "", "    m_TexEnvs:\n    - _MainTex:\n        m_Texture: {fileID: 10300, guid: 00000000000000000000000000000000, type: 0}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(!m.albedo_tex.has_texture());


	// Transparency by keyword alone (no _Surface / _Mode property), in both keyword lists.
	m = material_from(material_doc("KwBlend", BUILTIN_SHADER, "_SURFACE_TYPE_TRANSPARENT", "    m_Colors:\n    - _BaseColor: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.alpha == MaterialAlpha::BLEND);
	m = material_from(material_doc("Valid", BUILTIN_SHADER, "", "    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n", "_ALPHATEST_ON"));
	CHECK(m.alpha == MaterialAlpha::CUTOUT);
	m = material_from(material_doc("ValidBlend", BUILTIN_SHADER, "", "    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n", "_ALPHAPREMULTIPLY_ON"));
	CHECK(m.alpha == MaterialAlpha::BLEND);
	m = material_from(material_doc("Plain", BUILTIN_SHADER, "_NORMALMAP", "    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.alpha == MaterialAlpha::SOLID);

	// HDRP double-sided flag; Standard material with _CullMode.
	m = material_from(material_doc("Hd", BUILTIN_SHADER, "", "    m_Floats:\n    - _DoubleSidedEnable: 1\n    m_Colors:\n    - _BaseColor: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.double_sided);
	m = material_from(material_doc("Cm", BUILTIN_SHADER, "", "    m_Floats:\n    - _CullMode: 0\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.double_sided);
	m = material_from(material_doc("Back", BUILTIN_SHADER, "", "    m_Floats:\n    - _Cull: 2\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(!m.double_sided);

	// A texture slot without m_Scale / m_Offset keeps scale 1 and offset 0.
	m = material_from(material_doc("NoScale", BUILTIN_SHADER, "", "    m_TexEnvs:\n    - _MainTex:\n        m_Texture: {fileID: 2800000, guid: cccccccccccccccccccccccccccccccc, type: 3}\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(m.albedo_tex.has_texture());
	CHECK_NEAR(m.albedo_tex.scale_x, 1.0, 0);
	CHECK_NEAR(m.albedo_tex.scale_y, 1.0, 0);
	CHECK_NEAR(m.albedo_tex.offset_x, 0.0, 0);
	w = write_material_tres(m, assets);
	CHECK(!contains(w.text, "uv1_scale"));
	CHECK(!contains(w.text, "uv1_offset"));
	// The first candidate slot that really holds a texture wins over an earlier empty one.
	m = material_from(material_doc("Slots", BUILTIN_SHADER, "", "    m_TexEnvs:\n"
																"    - _MainTex:\n        m_Texture: {fileID: 0}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
																"    - _BaseMap:\n        m_Texture: {fileID: 2800000, guid: cccccccccccccccccccccccccccccccc, type: 3}\n        m_Scale: {x: 1, y: 1}\n        m_Offset: {x: 0, y: 0}\n"
																"    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK_EQ_STR(m.albedo_tex.ref.guid, GUID_C);
	// A slot that exists but is empty is still reported as present-but-empty (no texture).
	m = material_from(material_doc("Empty", BUILTIN_SHADER, "", "    m_TexEnvs:\n    - _MainTex:\n        m_Texture: {fileID: 0}\n        m_Scale: {x: 3, y: 1}\n        m_Offset: {x: 0, y: 0}\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	CHECK(!m.albedo_tex.has_texture());
	CHECK_NEAR(m.albedo_tex.scale_x, 3.0, 0);
	// Tiling on one axis only is still written; offset on one axis only too.
	m = material_from(material_doc("OneAxis", BUILTIN_SHADER, "", "    m_TexEnvs:\n    - _MainTex:\n        m_Texture: {fileID: 2800000, guid: cccccccccccccccccccccccccccccccc, type: 3}\n        m_Scale: {x: 4, y: 1}\n        m_Offset: {x: 0, y: 0}\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	w = write_material_tres(m, assets);
	CHECK(contains(w.text, "uv1_scale = Vector3(4, 1, 1)\n"));
	CHECK(!contains(w.text, "uv1_offset"));
	m = material_from(material_doc("OneAxisY", BUILTIN_SHADER, "", "    m_TexEnvs:\n    - _MainTex:\n        m_Texture: {fileID: 2800000, guid: cccccccccccccccccccccccccccccccc, type: 3}\n        m_Scale: {x: 1, y: 5}\n        m_Offset: {x: 0, y: 0.5}\n    m_Colors:\n    - _Color: {r: 1, g: 1, b: 1, a: 1}\n"));
	w = write_material_tres(m, assets);
	CHECK(contains(w.text, "uv1_scale = Vector3(1, 5, 1)\n"));
	CHECK(contains(w.text, "uv1_offset = Vector3(0, 0.5, 0)\n"));

	std::vector<UnityYaml::Document> docs = parse_docs("--- !u!1 &5\nGameObject:\n  m_Name: X\n");
	MaterialDesc notmat = parse_material(docs[0]);
	CHECK(has_warning(notmat.warnings, "Not a Material"));
}

// ---------------------------------------------------------------------------------------------
// Scenes

static std::string go(int64_t p_id, const std::string &p_name, const std::vector<int64_t> &p_components, int p_active = 1) {
	std::string s = "--- !u!1 &" + std::to_string((long long)p_id) + "\nGameObject:\n  m_Component:\n";
	for (int64_t c : p_components) {
		s += "  - component: {fileID: " + std::to_string((long long)c) + "}\n";
	}
	s += "  m_Name: " + p_name + "\n  m_IsActive: " + std::to_string(p_active) + "\n";
	return s;
}

static std::string xform(int64_t p_id, int64_t p_go, const std::string &p_pos, const std::string &p_rot, const std::string &p_scale, const std::vector<int64_t> &p_children, int64_t p_father) {
	std::string s = "--- !u!4 &" + std::to_string((long long)p_id) + "\nTransform:\n  m_GameObject: {fileID: " + std::to_string((long long)p_go) + "}\n  m_LocalRotation: " + p_rot + "\n  m_LocalPosition: " + p_pos + "\n  m_LocalScale: " + p_scale + "\n";
	if (p_children.empty()) {
		s += "  m_Children: []\n";
	} else {
		s += "  m_Children:\n";
		for (int64_t c : p_children) {
			s += "  - {fileID: " + std::to_string((long long)c) + "}\n";
		}
	}
	s += "  m_Father: {fileID: " + std::to_string((long long)p_father) + "}\n";
	return s;
}

static const char *V0 = "{x: 0, y: 0, z: 0}";
static const char *V1 = "{x: 1, y: 1, z: 1}";
static const char *Q_ID = "{x: 0, y: 0, z: 0, w: 1}";

static std::string mesh_filter(int64_t p_id, int64_t p_go, const std::string &p_mesh_ref) {
	return "--- !u!33 &" + std::to_string((long long)p_id) + "\nMeshFilter:\n  m_GameObject: {fileID: " + std::to_string((long long)p_go) + "}\n  m_Mesh: " + p_mesh_ref + "\n";
}
static std::string mesh_renderer(int64_t p_id, int64_t p_go, const std::vector<std::string> &p_mats) {
	std::string s = "--- !u!23 &" + std::to_string((long long)p_id) + "\nMeshRenderer:\n  m_GameObject: {fileID: " + std::to_string((long long)p_go) + "}\n  m_Enabled: 1\n  m_Materials:\n";
	for (const std::string &m : p_mats) {
		s += "  - " + m + "\n";
	}
	return s;
}

static const char *CUBE_REF = "{fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}";

static void test_scene_exact() {
	// Rig(1,2,3)  ->  Cube, Sun, Cam. The documents are in a different order than m_Children.
	const std::string s = std::string("") +
			go(900, "Cam", { 901, 902 }) +
			xform(901, 900, "{x: 0, y: 1, z: -5}", Q_ID, V1, {}, 101) +
			"--- !u!20 &902\nCamera:\n  m_GameObject: {fileID: 900}\n  field of view: 60\n  near clip plane: 0.3\n  far clip plane: 1000\n  orthographic: 0\n  orthographic size: 5\n" +
			go(100, "Rig", { 101 }) +
			xform(101, 100, "{x: 1, y: 2, z: 3}", Q_ID, V1, { 201, 301, 901 }, 0) +
			go(300, "Sun", { 301, 302 }) +
			xform(301, 300, "{x: 0, y: 3, z: 0}", "{x: 0.7071068, y: 0, z: 0, w: 0.7071068}", V1, {}, 101) +
			"--- !u!108 &302\nLight:\n  m_GameObject: {fileID: 300}\n  m_Type: 1\n  m_Color: {r: 1, g: 0.9, b: 0.8, a: 1}\n  m_Intensity: 1.5\n  m_Range: 10\n  m_SpotAngle: 30\n  m_Shadows:\n    m_Type: 2\n" +
			go(200, "Cube", { 201, 202, 203, 204, 205 }) +
			xform(201, 200, "{x: 2, y: 0, z: 0}", "{x: 0, y: 0.7071068, z: 0, w: 0.7071068}", "{x: 1, y: 2, z: 1}", {}, 101) +
			mesh_filter(202, 200, CUBE_REF) +
			mesh_renderer(203, 200, { "{fileID: 2100000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 2}", "{fileID: 0}" }) +
			"--- !u!65 &204\nBoxCollider:\n  m_GameObject: {fileID: 200}\n" +
			"--- !u!114 &205\nMonoBehaviour:\n  m_GameObject: {fileID: 200}\n";
	const std::vector<UnityYaml::Document> docs = parse_docs(s);
	SceneOptions so;
	SceneResult r = convert_scene(docs, so);
	CHECK(r.nodes.size() == 4);
	CHECK(r.warnings.empty());
	CHECK(r.unsupported.size() == 2);
	CHECK(r.unsupported["BoxCollider"] == 1);
	CHECK(r.unsupported["MonoBehaviour"] == 1);
	if (r.nodes.size() == 4) {
		CHECK_EQ_STR(r.nodes[0].name, "Rig");
		CHECK_EQ_STR(r.nodes[1].name, "Cube"); // m_Children order, not document order
		CHECK_EQ_STR(r.nodes[2].name, "Sun");
		CHECK_EQ_STR(r.nodes[3].name, "Cam");
		CHECK(r.nodes[0].parent == -1);
		CHECK(r.nodes[1].parent == 0 && r.nodes[2].parent == 0 && r.nodes[3].parent == 0);
		CHECK(r.nodes[1].kind == NodeKind::MESH);
		CHECK(r.nodes[1].primitive == Primitive::CUBE);
		CHECK(r.nodes[2].kind == NodeKind::DIRECTIONAL_LIGHT);
		CHECK(r.nodes[3].kind == NodeKind::CAMERA);
		CHECK(r.nodes[1].material_refs.size() == 2);
		CHECK(r.nodes[2].shadows);
	}

	AssetMap assets;
	assets[GUID_A] = "res://Assets/Materials/Red.tres";
	SceneWriteOptions wo;
	wo.root_name = "Level";
	WriteResult w = write_scene_tscn(r, wo, assets);
	// Cube: X mirror gives position (-2,0,0) and a -90 degree turn about Y; scale (1,2,1) on the basis columns.
	// Sun: down-pointing (Unity +90 about X); Godot basis (-1,0,0, 0,0,1, 0,1,0) turns local -Z into -Y.
	// Cam: Unity looks +Z; identity rotation + forward fix = half turn about Y.
	const std::string want =
			"[gd_scene format=3]\n"
			"\n"
			"[ext_resource type=\"Material\" path=\"res://Assets/Materials/Red.tres\" id=\"1_res\"]\n"
			"\n"
			"[sub_resource type=\"BoxMesh\" id=\"BoxMesh_1\"]\n"
			"size = Vector3(1, 1, 1)\n"
			"\n"
			"[node name=\"Rig\" type=\"Node3D\"]\n"
			"transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, -1, 2, 3)\n"
			"\n"
			"[node name=\"Cube\" type=\"MeshInstance3D\" parent=\".\"]\n"
			"transform = Transform3D(0, 0, -1, 0, 2, 0, 1, 0, 0, -2, 0, 0)\n"
			"mesh = SubResource(\"BoxMesh_1\")\n"
			"surface_material_override/0 = ExtResource(\"1_res\")\n"
			"\n"
			"[node name=\"Sun\" type=\"DirectionalLight3D\" parent=\".\"]\n"
			"transform = Transform3D(-1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 3, 0)\n"
			"light_color = Color(1, 0.9, 0.8, 1)\n"
			"light_energy = 1.5\n"
			"shadow_enabled = true\n"
			"\n"
			"[node name=\"Cam\" type=\"Camera3D\" parent=\".\"]\n"
			"transform = Transform3D(-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 1, -5)\n"
			"fov = 60\n"
			"near = 0.3\n"
			"far = 1000\n";
	CHECK_EQ_STR(w.text, want);
	CHECK(w.warnings.empty());

	// Same scene with the Z mirror: no forward fix for the camera; positions flip in Z.
	so.axis = AxisMode::FLIP_Z;
	wo.axis = AxisMode::FLIP_Z;
	r = convert_scene(docs, so);
	w = write_scene_tscn(r, wo, assets);
	CHECK(contains(w.text, "[node name=\"Cam\" type=\"Camera3D\" parent=\".\"]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 5)\n"));
	CHECK(contains(w.text, "transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 2, -3)\n")); // Rig

	// No mirror: numbers kept, camera still gets the forward fix.
	so.axis = AxisMode::NONE;
	wo.axis = AxisMode::NONE;
	r = convert_scene(docs, so);
	w = write_scene_tscn(r, wo, assets);
	CHECK(contains(w.text, "[node name=\"Cam\" type=\"Camera3D\" parent=\".\"]\ntransform = Transform3D(-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 1, -5)\n"));
	CHECK(contains(w.text, "Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 2, 3)\n"));
}

static SceneResult convert_text(const std::string &p_body, AxisMode p_axis = AxisMode::FLIP_X) {
	SceneOptions o;
	o.axis = p_axis;
	return convert_scene(parse_docs(p_body), o);
}

static void test_scene_structure() {
	// Names: sanitised and made unique per parent; empty names; old "- 4: {fileID: N}" component format.
	{
		std::string s = "--- !u!1 &10\nGameObject:\n  m_Component:\n  - 4: {fileID: 11}\n  m_Name: Root\n  m_IsActive: 1\n";
		s += xform(11, 10, V0, Q_ID, V1, { 21, 31, 41 }, 0);
		s += go(20, "A.B", { 21 }) + xform(21, 20, V0, Q_ID, V1, {}, 11);
		s += go(30, "A:B", { 31 }) + xform(31, 30, V0, Q_ID, V1, {}, 11);
		s += go(40, "A_B", { 41 }) + xform(41, 40, V0, Q_ID, V1, {}, 11);
		SceneResult r = convert_text(s);
		CHECK(r.nodes.size() == 4);
		CHECK(r.warnings.empty()); // the old "- 4: {fileID: N}" form was understood: Root has its Transform
		if (r.nodes.size() == 4) {
			CHECK(r.nodes[1].parent == 0 && r.nodes[2].parent == 0 && r.nodes[3].parent == 0);
			CHECK_EQ_STR(r.nodes[0].name, "Root");
			CHECK_EQ_STR(r.nodes[1].name, "A_B");
			CHECK_EQ_STR(r.nodes[2].name, "A_B_2");
			CHECK_EQ_STR(r.nodes[3].name, "A_B_3");
		}
	}
	// Same names under different parents do not clash.
	{
		std::string s = go(1, "P1", { 2 }) + xform(2, 1, V0, Q_ID, V1, { 12 }, 0);
		s += go(3, "P2", { 4 }) + xform(4, 3, V0, Q_ID, V1, { 14 }, 0);
		s += go(11, "Same", { 12 }) + xform(12, 11, V0, Q_ID, V1, {}, 2);
		s += go(13, "Same", { 14 }) + xform(14, 13, V0, Q_ID, V1, {}, 4);
		SceneResult r = convert_text(s);
		CHECK(r.nodes.size() == 4);
		if (r.nodes.size() == 4) {
			CHECK_EQ_STR(r.nodes[0].name, "P1");
			CHECK_EQ_STR(r.nodes[1].name, "Same");
			CHECK_EQ_STR(r.nodes[2].name, "P2");
			CHECK_EQ_STR(r.nodes[3].name, "Same");
		}
		// Two top-level nodes: a synthetic root is added; paths use parent names.
		AssetMap none;
		SceneWriteOptions wo;
		wo.root_name = "My Level";
		WriteResult w = write_scene_tscn(r, wo, none);
		CHECK(contains(w.text, "[node name=\"My Level\" type=\"Node3D\"]\n\n[node name=\"P1\" type=\"Node3D\" parent=\".\"]\n"));
		CHECK(contains(w.text, "[node name=\"Same\" type=\"Node3D\" parent=\"P1\"]\n"));
		CHECK(contains(w.text, "[node name=\"Same\" type=\"Node3D\" parent=\"P2\"]\n"));
	}
	// Deeper nesting: paths join with "/".
	{
		std::string s = go(1, "A", { 2 }) + xform(2, 1, V0, Q_ID, V1, { 4 }, 0);
		s += go(3, "B", { 4 }) + xform(4, 3, V0, Q_ID, V1, { 6 }, 2);
		s += go(5, "C", { 6 }) + xform(6, 5, V0, Q_ID, V1, {}, 4);
		SceneResult r = convert_text(s);
		AssetMap none;
		WriteResult w = write_scene_tscn(r, SceneWriteOptions(), none);
		CHECK_EQ_STR(w.text, "[gd_scene format=3]\n\n[node name=\"A\" type=\"Node3D\"]\n\n[node name=\"B\" type=\"Node3D\" parent=\".\"]\n\n[node name=\"C\" type=\"Node3D\" parent=\"B\"]\n");
		s += go(7, "D", { 8 }) + xform(8, 7, V0, Q_ID, V1, {}, 6);
		r = convert_text(s);
		w = write_scene_tscn(r, SceneWriteOptions(), none);
		CHECK(contains(w.text, "[node name=\"D\" type=\"Node3D\" parent=\"B/C\"]\n"));
	}
	// Empty scene.
	{
		SceneResult r = convert_text("");
		CHECK(r.nodes.empty());
		AssetMap none;
		WriteResult w = write_scene_tscn(r, SceneWriteOptions(), none);
		CHECK_EQ_STR(w.text, "[gd_scene format=3]\n\n[node name=\"Scene\" type=\"Node3D\"]\n");
	}
	// Parent cycle and missing parent.
	{
		std::string s = go(1, "Ok", { 2 }) + xform(2, 1, V0, Q_ID, V1, {}, 0);
		s += go(3, "Loop1", { 4 }) + xform(4, 3, V0, Q_ID, V1, {}, 6);
		s += go(5, "Loop2", { 6 }) + xform(6, 5, V0, Q_ID, V1, {}, 4);
		SceneResult r = convert_text(s);
		CHECK(r.nodes.size() == 1);
		CHECK(has_warning(r.warnings, "cycle"));
		s = go(1, "Orphan", { 2 }) + xform(2, 1, V0, Q_ID, V1, {}, 999);
		r = convert_text(s);
		CHECK(r.nodes.size() == 1);
		CHECK(r.nodes[0].parent == -1);
		CHECK(has_warning(r.warnings, "not found"));
		s = go(1, "Self", { 2 }) + xform(2, 1, V0, Q_ID, V1, {}, 2);
		r = convert_text(s);
		CHECK(r.nodes.size() == 1);
		CHECK(has_warning(r.warnings, "its own parent"));
	}
	// Inactive object, missing transform.
	{
		std::string s = go(1, "Off", { 2 }, 0) + xform(2, 1, V0, Q_ID, V1, {}, 0);
		SceneResult r = convert_text(s);
		CHECK(!r.nodes[0].visible);
		AssetMap none;
		WriteResult w = write_scene_tscn(r, SceneWriteOptions(), none);
		CHECK(contains(w.text, "[node name=\"Off\" type=\"Node3D\"]\nvisible = false\n"));
		r = convert_text(go(1, "NoTf", {}));
		CHECK(r.nodes.size() == 1);
		CHECK(has_warning(r.warnings, "no Transform"));
	}
	// m_LocalScale missing: scale 1, not 0.
	{
		SceneResult r = convert_text("--- !u!1 &1\nGameObject:\n  m_Component:\n  - component: {fileID: 2}\n  m_Name: NoScale\n  m_IsActive: 1\n--- !u!4 &2\nTransform:\n  m_GameObject: {fileID: 1}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_Children: []\n  m_Father: {fileID: 0}\n");
		CHECK(r.nodes.size() == 1);
		CHECK(r.nodes.size() == 1 && r.nodes[0].scale.x == 1 && r.nodes[0].scale.y == 1 && r.nodes[0].scale.z == 1);
	}
	// m_IsActive missing: active.
	{
		SceneResult r = convert_text("--- !u!1 &1\nGameObject:\n  m_Component:\n  - component: {fileID: 2}\n  m_Name: Def\n" + xform(2, 1, V0, Q_ID, V1, {}, 0));
		CHECK(r.nodes.size() == 1 && r.nodes[0].visible);
	}
	// RectTransform: reported.
	{
		std::string s = go(1, "Ui", { 2 }) + "--- !u!224 &2\nRectTransform:\n  m_GameObject: {fileID: 1}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 1, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n";
		SceneResult r = convert_text(s);
		CHECK(r.nodes.size() == 1);
		CHECK(r.unsupported["RectTransform"] == 1);
		CHECK_NEAR(r.nodes[0].position.x, -1.0, 0);
		CHECK(has_warning(r.warnings, "UI objects"));
	}
}

static void test_scene_kinds() {
	// All built-in primitives, a quad with and without the Z mirror, and a plane.
	const char *names[6] = { "Cube", "Sphere", "Capsule", "Cylinder", "Plane", "Quad" };
	const int64_t ids[6] = { 10202, 10207, 10208, 10206, 10209, 10210 };
	std::string s = go(1, "Root", { 2 }) + xform(2, 1, V0, Q_ID, V1, { 12, 22, 32, 42, 52, 62 }, 0);
	for (int i = 0; i < 6; i++) {
		const int64_t base = 10 + i * 10;
		s += go(base, names[i], { base + 2, base + 3 }) + xform(base + 2, base, V0, Q_ID, V1, {}, 2);
		s += mesh_filter(base + 3, base, "{fileID: " + std::to_string((long long)ids[i]) + ", guid: 0000000000000000e000000000000000, type: 0}");
	}
	SceneResult r = convert_text(s);
	CHECK(r.nodes.size() == 7);
	AssetMap none;
	SceneWriteOptions wo;
	WriteResult w = write_scene_tscn(r, wo, none);
	CHECK(contains(w.text, "[sub_resource type=\"BoxMesh\" id=\"BoxMesh_1\"]\nsize = Vector3(1, 1, 1)\n"));
	CHECK(contains(w.text, "[sub_resource type=\"SphereMesh\" id=\"SphereMesh_2\"]\nradius = 0.5\nheight = 1\n"));
	CHECK(contains(w.text, "[sub_resource type=\"CapsuleMesh\" id=\"CapsuleMesh_3\"]\nradius = 0.5\nheight = 2\n"));
	CHECK(contains(w.text, "[sub_resource type=\"CylinderMesh\" id=\"CylinderMesh_4\"]\ntop_radius = 0.5\nbottom_radius = 0.5\nheight = 2\n"));
	CHECK(contains(w.text, "[sub_resource type=\"PlaneMesh\" id=\"PlaneMesh_5\"]\nsize = Vector2(10, 10)\n"));
	CHECK(contains(w.text, "[sub_resource type=\"QuadMesh\" id=\"QuadMesh_6\"]\nsize = Vector2(1, 1)\nflip_faces = true\n"));
	wo.axis = AxisMode::FLIP_Z;
	r = convert_text(s, AxisMode::FLIP_Z);
	w = write_scene_tscn(r, wo, none);
	CHECK(contains(w.text, "[sub_resource type=\"QuadMesh\" id=\"QuadMesh_6\"]\nsize = Vector2(1, 1)\n\n"));
	CHECK(!contains(w.text, "flip_faces"));
	// No mirror: the quad still faces the wrong way, so it is flipped too.
	wo.axis = AxisMode::NONE;
	r = convert_text(s, AxisMode::NONE);
	w = write_scene_tscn(r, wo, none);
	CHECK(contains(w.text, "flip_faces = true\n"));
	wo.axis = AxisMode::FLIP_X;

	// The same primitive used twice shares one sub-resource.
	s = go(1, "Root", { 2 }) + xform(2, 1, V0, Q_ID, V1, { 12, 22 }, 0);
	for (int i = 0; i < 2; i++) {
		const int64_t base = 10 + i * 10;
		s += go(base, "Box", { base + 2, base + 3 }) + xform(base + 2, base, V0, Q_ID, V1, {}, 2) + mesh_filter(base + 3, base, CUBE_REF);
	}
	r = convert_text(s);
	w = write_scene_tscn(r, SceneWriteOptions(), none);
	size_t count = 0;
	for (size_t p = w.text.find("[sub_resource"); p != std::string::npos; p = w.text.find("[sub_resource", p + 1)) {
		count++;
	}
	CHECK(count == 1);

	// Unknown built-in mesh, empty mesh reference.
	r = convert_text(go(1, "X", { 2, 3 }) + xform(2, 1, V0, Q_ID, V1, {}, 0) + mesh_filter(3, 1, "{fileID: 10999, guid: 0000000000000000e000000000000000, type: 0}"));
	CHECK(r.nodes[0].kind == NodeKind::NODE3D);
	CHECK(has_warning(r.warnings, "not a known primitive"));
	r = convert_text(go(1, "X", { 2, 3 }) + xform(2, 1, V0, Q_ID, V1, {}, 0) + mesh_filter(3, 1, "{fileID: 0}"));
	CHECK(r.nodes[0].kind == NodeKind::NODE3D);
	CHECK(has_warning(r.warnings, "no mesh"));

	// Model files: instanced; .obj as Mesh; missing ones reported.
	s = go(1, "Root", { 2 }) + xform(2, 1, V0, Q_ID, V1, { 12, 22, 32, 42 }, 0);
	s += go(10, "Model", { 12, 13, 14 }) + xform(12, 10, "{x: 1, y: 0, z: 0}", Q_ID, V1, {}, 2) + mesh_filter(13, 10, "{fileID: 4300000, guid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, type: 3}") + mesh_renderer(14, 10, { "{fileID: 2100000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 2}" });
	s += go(20, "Obj", { 22, 23, 24 }) + xform(22, 20, V0, Q_ID, V1, {}, 2) + mesh_filter(23, 20, "{fileID: 4300000, guid: cccccccccccccccccccccccccccccccc, type: 3}") + mesh_renderer(24, 20, { "{fileID: 2100000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 2}", "{fileID: 2100000, guid: dddddddddddddddddddddddddddddddd, type: 2}" });
	s += go(30, "Missing", { 32, 33 }) + xform(32, 30, V0, Q_ID, V1, {}, 2) + mesh_filter(33, 30, "{fileID: 4300000, guid: 99999999999999999999999999999999, type: 3}");
	s += go(40, "Model2", { 42, 43, 44 }) + xform(42, 40, V0, Q_ID, V1, {}, 2) + mesh_filter(43, 40, "{fileID: 4300002, guid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, type: 3}") + mesh_renderer(44, 40, { "{fileID: 2100000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 2}" });
	r = convert_text(s);
	AssetMap assets;
	assets[GUID_A] = "res://Mats/A.tres";
	assets[GUID_B] = "res://Models/tree.fbx";
	assets[GUID_C] = "res://Models/rock.OBJ";
	w = write_scene_tscn(r, SceneWriteOptions(), assets);
	CHECK(contains(w.text, "[ext_resource type=\"PackedScene\" path=\"res://Models/tree.fbx\" id=\"1_scn\"]\n"));
	CHECK(contains(w.text, "[node name=\"Model\" parent=\".\" instance=ExtResource(\"1_scn\")]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, -1, 0, 0)\n"));
	CHECK(contains(w.text, "[node name=\"Model2\" parent=\".\" instance=ExtResource(\"1_scn\")]\n")); // same model, same id
	CHECK(contains(w.text, "[ext_resource type=\"Mesh\" path=\"res://Models/rock.OBJ\" id=\"2_res\"]\n"));
	CHECK(contains(w.text, "[node name=\"Obj\" type=\"MeshInstance3D\" parent=\".\"]\nmesh = ExtResource(\"2_res\")\nsurface_material_override/0 = ExtResource(\"3_res\")\n"));
	CHECK(contains(w.text, "[node name=\"Missing\" type=\"Node3D\" parent=\".\"]\n"));
	CHECK(has_warning(w.warnings, "99999999999999999999999999999999"));
	CHECK(has_warning(w.warnings, "instanced as a whole"));
	CHECK(has_warning(w.warnings, "Materials assigned in Unity to instanced models"));
	CHECK(has_warning(w.warnings, GUID_D)); // second material of the obj mesh is not imported
	size_t model_warnings = 0;
	for (const std::string &x : w.warnings) {
		if (x.find("Materials assigned in Unity") != std::string::npos) {
			model_warnings++;
		}
	}
	CHECK(model_warnings == 1);

	// A material in slot 1 with an empty slot 0 keeps its slot number.
	{
		SceneResult rs = convert_text(go(1, "Two", { 2, 3, 4 }) + xform(2, 1, V0, Q_ID, V1, {}, 0) + mesh_filter(3, 1, CUBE_REF) + mesh_renderer(4, 1, { "{fileID: 0}", "{fileID: 2100000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 2}" }));
		WriteResult ws = write_scene_tscn(rs, SceneWriteOptions(), assets);
		CHECK(contains(ws.text, "surface_material_override/1 = ExtResource("));
		CHECK(!contains(ws.text, "surface_material_override/0"));
		CHECK(ws.warnings.empty());
	}

	// Lights and camera variants.
	s = go(1, "Root", { 2 }) + xform(2, 1, V0, Q_ID, V1, { 12, 22, 32, 42 }, 0);
	s += go(10, "Spot", { 12, 13 }) + xform(12, 10, V0, Q_ID, V1, {}, 2) + "--- !u!108 &13\nLight:\n  m_GameObject: {fileID: 10}\n  m_Type: 0\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Intensity: 2\n  m_Range: 7\n  m_SpotAngle: 80\n  m_Shadows:\n    m_Type: 0\n";
	s += go(20, "Point", { 22, 23 }) + xform(22, 20, V0, Q_ID, V1, {}, 2) + "--- !u!108 &23\nLight:\n  m_GameObject: {fileID: 20}\n  m_Type: 2\n  m_Color: {r: 1, g: 0, b: 0, a: 1}\n  m_Intensity: 1\n  m_Range: 12\n  m_SpotAngle: 30\n  m_Shadows:\n    m_Type: 1\n";
	s += go(30, "Area", { 32, 33 }) + xform(32, 30, V0, Q_ID, V1, {}, 2) + "--- !u!108 &33\nLight:\n  m_GameObject: {fileID: 30}\n  m_Type: 3\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Intensity: 1\n  m_Range: 3\n  m_SpotAngle: 30\n";
	s += go(40, "Ortho", { 42, 43 }) + xform(42, 40, V0, Q_ID, V1, {}, 2) + "--- !u!20 &43\nCamera:\n  m_GameObject: {fileID: 40}\n  field of view: 60\n  near clip plane: 0.1\n  far clip plane: 50\n  orthographic: 1\n  orthographic size: 4\n";
	r = convert_text(s);
	w = write_scene_tscn(r, SceneWriteOptions(), none);
	CHECK(contains(w.text, "type=\"SpotLight3D\" parent=\".\"]"));
	CHECK(contains(w.text, "spot_range = 7\nspot_angle = 40\n")); // Unity 80 degree cone -> Godot half angle 40
	CHECK(contains(w.text, "light_energy = 2\n"));
	CHECK(!r.nodes[1].shadows);
	CHECK(contains(w.text, "type=\"OmniLight3D\" parent=\".\"]"));
	CHECK(contains(w.text, "light_color = Color(1, 0, 0, 1)\nlight_energy = 1\nshadow_enabled = true\nomni_range = 12\n"));
	CHECK(r.nodes[3].kind == NodeKind::OMNI_LIGHT);
	CHECK(has_warning(r.warnings, "area light"));
	r = convert_text(go(1, "Disc", { 2, 3 }) + xform(2, 1, V0, Q_ID, V1, {}, 0) + "--- !u!108 &3\nLight:\n  m_GameObject: {fileID: 1}\n  m_Type: 4\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Intensity: 1\n  m_Range: 3\n  m_SpotAngle: 30\n");
	CHECK(r.nodes[0].kind == NodeKind::OMNI_LIGHT);
	CHECK(has_warning(r.warnings, "area light"));
	r = convert_text(s);
	CHECK(contains(w.text, "projection = 1\nsize = 8\nnear = 0.1\nfar = 50\n"));
	CHECK(!contains(w.text, "fov ="));

	// Perspective camera with non-default values.
	r = convert_text(go(1, "Cam", { 2, 3 }) + xform(2, 1, V0, Q_ID, V1, {}, 0) + "--- !u!20 &3\nCamera:\n  m_GameObject: {fileID: 1}\n  field of view: 75\n  near clip plane: 0.5\n  far clip plane: 200\n  orthographic: 0\n  orthographic size: 5\n");
	CHECK_NEAR(r.nodes[0].fov, 75.0, 0);
	CHECK_NEAR(r.nodes[0].near_clip, 0.5, 0);
	CHECK_NEAR(r.nodes[0].far_clip, 200.0, 0);
	CHECK(!r.nodes[0].orthographic);
	w = write_scene_tscn(r, SceneWriteOptions(), none);
	CHECK(contains(w.text, "fov = 75\nnear = 0.5\nfar = 200\n"));
	CHECK(!contains(w.text, "projection"));

	// Camera + mesh on one object: only the camera.
	r = convert_text(go(1, "Both", { 2, 3, 4 }) + xform(2, 1, V0, Q_ID, V1, {}, 0) + mesh_filter(3, 1, CUBE_REF) + "--- !u!20 &4\nCamera:\n  m_GameObject: {fileID: 1}\n  field of view: 60\n");
	CHECK(r.nodes[0].kind == NodeKind::CAMERA);
	CHECK(has_warning(r.warnings, "only the camera"));
}

static void test_prefab_instances() {
	// A scene object, a prefab instance with overrides on two targets, and a child attached to the instance.
	const std::string s =
			"--- !u!1001 &7000\nPrefabInstance:\n"
			"  m_ObjectHideFlags: 0\n"
			"  serializedVersion: 2\n"
			"  m_Modification:\n"
			"    m_TransformParent: {fileID: 0}\n"
			"    m_Modifications:\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_LocalPosition.x\n"
			"      value: 4\n"
			"      objectReference: {fileID: 0}\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_LocalPosition.y\n"
			"      value: 0\n"
			"      objectReference: {fileID: 0}\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_LocalPosition.z\n"
			"      value: 5\n"
			"      objectReference: {fileID: 0}\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_LocalScale.x\n"
			"      value: 2\n"
			"      objectReference: {fileID: 0}\n"
			"    - target: {fileID: 4100, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_LocalPosition.x\n"
			"      value: 99\n"
			"      objectReference: {fileID: 0}\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_Name\n"
			"      value: Tree\n"
			"      objectReference: {fileID: 0}\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_IsActive\n"
			"      value: 1\n"
			"      objectReference: {fileID: 0}\n"
			"    m_RemovedComponents: []\n"
			"  m_SourcePrefab: {fileID: 100100000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"--- !u!4 &7001 stripped\nTransform:\n"
			"  m_CorrespondingSourceObject: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"  m_PrefabInstance: {fileID: 7000}\n"
			"  m_PrefabAsset: {fileID: 0}\n" +
			go(50, "Hat", { 51 }) +
			xform(51, 50, "{x: 0, y: 2, z: 0}", Q_ID, V1, {}, 7001);
	SceneResult r = convert_text(s);
	CHECK(r.nodes.size() == 2);
	if (r.nodes.size() == 2) {
		CHECK(r.nodes[0].kind == NodeKind::PREFAB_INSTANCE);
		CHECK_EQ_STR(r.nodes[0].name, "Tree");
		CHECK_EQ_STR(r.nodes[0].prefab_ref.guid, GUID_D);
		CHECK_NEAR(r.nodes[0].position.x, -4.0, 0);
		CHECK_NEAR(r.nodes[0].position.y, 0.0, 0);
		CHECK_NEAR(r.nodes[0].position.z, 5.0, 0);
		CHECK_NEAR(r.nodes[0].scale.x, 2.0, 0);
		CHECK_NEAR(r.nodes[0].scale.y, 1.0, 0);
		CHECK_NEAR(r.nodes[0].rotation.w, 1.0, 0);
		CHECK_EQ_STR(r.nodes[1].name, "Hat");
		CHECK(r.nodes[1].parent == 0);
	}
	CHECK(has_warning(r.warnings, "overrides the transforms of 2 objects"));
	CHECK(has_warning(r.warnings, "attached to the instance's root"));
	AssetMap assets;
	assets[GUID_D] = "res://Prefabs/tree.tscn";
	SceneWriteOptions wo;
	wo.root_name = "World";
	WriteResult w = write_scene_tscn(r, wo, assets);
	const std::string want =
			"[gd_scene format=3]\n"
			"\n"
			"[ext_resource type=\"PackedScene\" path=\"res://Prefabs/tree.tscn\" id=\"1_scn\"]\n"
			"\n"
			"[node name=\"World\" type=\"Node3D\"]\n"
			"\n"
			"[node name=\"Tree\" parent=\".\" instance=ExtResource(\"1_scn\")]\n"
			"transform = Transform3D(2, 0, 0, 0, 1, 0, 0, 0, 1, -4, 0, 5)\n"
			"\n"
			"[node name=\"Hat\" type=\"Node3D\" parent=\"Tree\"]\n"
			"transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 2, 0)\n";
	CHECK_EQ_STR(w.text, want);

	// Not imported: an empty node is written and reported.
	AssetMap none;
	w = write_scene_tscn(r, wo, none);
	CHECK(contains(w.text, "[node name=\"Tree\" type=\"Node3D\" parent=\".\"]\n"));
	CHECK(has_warning(w.warnings, "was not imported"));

	// Older Unity: m_ParentPrefab instead of m_SourcePrefab; rotation override is mirrored.
	const std::string old =
			"--- !u!1001 &8000\nPrefabInstance:\n"
			"  m_Modification:\n"
			"    m_TransformParent: {fileID: 0}\n"
			"    m_Modifications:\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_LocalRotation.y\n"
			"      value: 0.7071068\n"
			"      objectReference: {fileID: 0}\n"
			"    - target: {fileID: 4000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n"
			"      propertyPath: m_LocalRotation.w\n"
			"      value: 0.7071068\n"
			"      objectReference: {fileID: 0}\n"
			"  m_ParentPrefab: {fileID: 100100000, guid: dddddddddddddddddddddddddddddddd, type: 3}\n";
	r = convert_text(old);
	CHECK(r.nodes.size() == 1);
	if (r.nodes.size() == 1) {
		CHECK_EQ_STR(r.nodes[0].prefab_ref.guid, GUID_D);
		CHECK_EQ_STR(r.nodes[0].name, "PrefabInstance");
		CHECK_NEAR(r.nodes[0].rotation.y, -0.7071068, 1e-12);
		CHECK_NEAR(r.nodes[0].rotation.w, 0.7071068, 1e-12);
	}
}

// ---------------------------------------------------------------------------------------------

int main() {
	test_math();
	test_format();
	test_materials();
	test_scene_exact();
	test_scene_structure();
	test_scene_kinds();
	test_prefab_instances();
	return finish("test_unity_convert");
}
