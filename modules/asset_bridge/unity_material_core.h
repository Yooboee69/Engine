/**************************************************************************/
/*  unity_material_core.h                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Reads a Unity text-serialized Material (.mat) into an engine-neutral PBR description. It
// understands the property names of Unity's built-in Standard shader, the Universal Render Pipeline
// Lit shader and (roughly) the HDRP Lit shader. Anything it cannot map is listed in `warnings`; it
// never guesses silently. Custom shaders and Shader Graphs are NOT converted: only the common
// properties found by name are used.

#include "unity_types.h"
#include "unity_yaml.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>

namespace AssetBridge {

enum class ShaderFamily {
	STANDARD, // Standard, Legacy Diffuse etc.: _Color / _MainTex
	URP_LIT, // _BaseColor / _BaseMap
	HDRP_LIT, // _BaseColorMap / _MaskMap
	UNKNOWN,
};

enum class MaterialAlpha {
	SOLID,
	CUTOUT, // alpha test with a threshold
	BLEND, // fade / transparent
};

struct TexSlot {
	UnityRef ref;
	double scale_x = 1.0;
	double scale_y = 1.0;
	double offset_x = 0.0;
	double offset_y = 0.0;

	// Unity writes {fileID: 0} for an empty slot; built-in default textures have an all-zero guid.
	bool has_texture() const {
		if (ref.guid.empty() || ref.file_id == 0) {
			return false;
		}
		for (char c : ref.guid) {
			if (c != '0') {
				return true;
			}
		}
		return false;
	}
};

struct MaterialDesc {
	std::string name;
	ShaderFamily family = ShaderFamily::UNKNOWN;
	bool custom_shader = false; // m_Shader is not one of Unity's built-in shaders

	Color4 albedo;
	TexSlot albedo_tex;
	TexSlot normal_tex;
	double normal_scale = 1.0;
	TexSlot metallic_tex; // Standard: metallic in R, smoothness in A. HDRP mask map: metallic in R.
	double metallic = 0.0;
	double smoothness = 0.5; // Unity "smoothness"; the engine uses roughness = 1 - smoothness
	TexSlot occlusion_tex; // Standard / URP: occlusion in G
	double occlusion_strength = 1.0;
	bool emission_enabled = false;
	Color4 emission;
	TexSlot emission_tex;

	MaterialAlpha alpha = MaterialAlpha::SOLID;
	double alpha_cutoff = 0.5;
	bool double_sided = false;

	std::vector<std::string> warnings;
};

namespace Detail {

// "m_Floats:" and "m_Colors:" are sequences of one-key maps ("- _Metallic: 0"); "m_TexEnvs:" holds
// one-key maps whose value is a map. Returns the value node of the first item that has p_name.
inline const UnityYaml::Node *find_property(const UnityYaml::Node &p_list, const std::string &p_name) {
	if (!p_list.is_seq()) {
		return nullptr;
	}
	for (size_t i = 0; i < p_list.size(); i++) {
		const UnityYaml::Node *n = p_list.item(i).get(p_name);
		if (n) {
			return n;
		}
	}
	return nullptr;
}

struct PropertySet {
	const UnityYaml::Node *tex_envs = nullptr;
	const UnityYaml::Node *floats = nullptr;
	const UnityYaml::Node *colors = nullptr;

	bool has_float(const char *p_name) const { return floats && find_property(*floats, p_name); }
	bool has_color(const char *p_name) const { return colors && find_property(*colors, p_name); }
	bool has_tex_entry(const char *p_name) const { return tex_envs && find_property(*tex_envs, p_name); }

	double get_float(const char *p_name, double p_default) const {
		const UnityYaml::Node *n = floats ? find_property(*floats, p_name) : nullptr;
		return n ? n->num(p_default) : p_default;
	}
	Color4 get_color(const char *p_name, const Color4 &p_default) const {
		const UnityYaml::Node *n = colors ? find_property(*colors, p_name) : nullptr;
		return n ? read_color(*n, p_default) : p_default;
	}
	// First of the candidate names that is present in m_TexEnvs (even if its texture is empty).
	TexSlot get_tex(std::initializer_list<const char *> p_names) const {
		TexSlot best;
		bool found_entry = false;
		for (const char *name : p_names) {
			const UnityYaml::Node *n = tex_envs ? find_property(*tex_envs, name) : nullptr;
			if (!n) {
				continue;
			}
			TexSlot s;
			s.ref = UnityRef::from_node(n->at("m_Texture"));
			const Vec3 sc = read_vec3(n->at("m_Scale"), Vec3{ 1.0, 1.0, 1.0 });
			const Vec3 off = read_vec3(n->at("m_Offset"));
			s.scale_x = sc.x;
			s.scale_y = sc.y;
			s.offset_x = off.x;
			s.offset_y = off.y;
			if (s.has_texture()) {
				return s; // first candidate that actually has a texture
			}
			if (!found_entry) {
				best = s;
				found_entry = true;
			}
		}
		return best;
	}
};

inline bool text_contains(const std::string &p_haystack, const char *p_needle) {
	return p_haystack.find(p_needle) != std::string::npos;
}

} // namespace Detail

// The built-in shaders live in the engine's own "built-in" asset: guid 0000000000000000f000000000000000.
inline bool is_builtin_shader_guid(const std::string &p_guid) {
	return p_guid == "0000000000000000f000000000000000" || p_guid == "0000000000000000e000000000000000";
}

inline MaterialDesc parse_material(const UnityYaml::Document &p_doc) {
	using namespace Detail;
	MaterialDesc m;
	const UnityYaml::Node &body = p_doc.body;
	m.name = body.at("m_Name").str();
	if (p_doc.type_name != "Material") {
		m.warnings.push_back("Not a Material document (found \"" + p_doc.type_name + "\").");
		return m;
	}

	const UnityRef shader = UnityRef::from_node(body.at("m_Shader"));
	m.custom_shader = !shader.guid.empty() && !is_builtin_shader_guid(shader.guid);

	PropertySet ps;
	const UnityYaml::Node &saved = body.at("m_SavedProperties");
	ps.tex_envs = saved.get("m_TexEnvs");
	ps.floats = saved.get("m_Floats");
	ps.colors = saved.get("m_Colors");

	// Which family? Decided by the property names the material carries.
	if (ps.has_color("_BaseColor") || ps.has_tex_entry("_BaseMap")) {
		m.family = ShaderFamily::URP_LIT;
		if (ps.has_tex_entry("_BaseColorMap") || ps.has_tex_entry("_MaskMap")) {
			m.family = ShaderFamily::HDRP_LIT;
		}
	} else if (ps.has_tex_entry("_BaseColorMap") || ps.has_tex_entry("_MaskMap")) {
		m.family = ShaderFamily::HDRP_LIT;
	} else if (ps.has_color("_Color") || ps.has_tex_entry("_MainTex")) {
		m.family = ShaderFamily::STANDARD;
	}
	if (m.family == ShaderFamily::UNKNOWN) {
		m.warnings.push_back("The material has none of the usual colour or texture properties (_Color, _MainTex, _BaseColor, _BaseMap); defaults were used.");
	}
	if (m.custom_shader) {
		m.warnings.push_back("It uses a custom or Shader Graph shader. Only the common properties found by name were converted; the look will differ.");
	}

	// Colour and textures.
	const Color4 white;
	if (ps.has_color("_BaseColor")) {
		m.albedo = ps.get_color("_BaseColor", white);
	} else {
		m.albedo = ps.get_color("_Color", white);
	}
	m.albedo_tex = ps.get_tex({ "_MainTex", "_BaseMap", "_BaseColorMap", "_Albedo" });
	m.normal_tex = ps.get_tex({ "_BumpMap", "_NormalMap" });
	m.normal_scale = ps.get_float("_BumpScale", 1.0);
	m.metallic_tex = ps.get_tex({ "_MetallicGlossMap", "_MaskMap" });
	m.occlusion_tex = ps.get_tex({ "_OcclusionMap" });
	m.occlusion_strength = ps.get_float("_OcclusionStrength", 1.0);
	m.emission_tex = ps.get_tex({ "_EmissionMap", "_EmissiveColorMap" });

	m.metallic = ps.get_float("_Metallic", 0.0);
	if (ps.has_float("_Glossiness")) {
		m.smoothness = ps.get_float("_Glossiness", 0.5);
	} else {
		m.smoothness = ps.get_float("_Smoothness", 0.5);
	}
	m.metallic = std::min(std::max(m.metallic, 0.0), 1.0);
	m.smoothness = std::min(std::max(m.smoothness, 0.0), 1.0);

	if (ps.has_color("_EmissionColor") || ps.has_color("_EmissiveColor")) {
		m.emission = ps.has_color("_EmissionColor") ? ps.get_color("_EmissionColor", Color4{ 0, 0, 0, 1 }) : ps.get_color("_EmissiveColor", Color4{ 0, 0, 0, 1 });
		m.emission_enabled = (m.emission.r + m.emission.g + m.emission.b) > 1e-6;
	}

	// Transparency.
	const std::string keywords = body.at("m_ShaderKeywords").str();
	std::string valid_keywords;
	if (body.at("m_ValidKeywords").is_seq()) {
		for (size_t i = 0; i < body.at("m_ValidKeywords").size(); i++) {
			valid_keywords += body.at("m_ValidKeywords").item(i).str() + " ";
		}
	}
	const std::string all_keywords = keywords + " " + valid_keywords;
	if (ps.has_float("_Mode")) {
		const int mode = (int)std::lround(ps.get_float("_Mode", 0.0)); // Standard: 0 opaque, 1 cutout, 2 fade, 3 transparent
		m.alpha = mode == 1 ? MaterialAlpha::CUTOUT : (mode >= 2 ? MaterialAlpha::BLEND : MaterialAlpha::SOLID);
	} else if (ps.has_float("_Surface") && ps.get_float("_Surface", 0.0) >= 0.5) {
		m.alpha = MaterialAlpha::BLEND; // URP: 0 opaque, 1 transparent
	} else if (ps.get_float("_AlphaClip", 0.0) >= 0.5 || ps.get_float("_AlphaCutoffEnable", 0.0) >= 0.5) {
		m.alpha = MaterialAlpha::CUTOUT;
	} else if (text_contains(all_keywords, "_ALPHATEST_ON")) {
		m.alpha = MaterialAlpha::CUTOUT;
	} else if (text_contains(all_keywords, "_ALPHABLEND_ON") || text_contains(all_keywords, "_ALPHAPREMULTIPLY_ON") || text_contains(all_keywords, "_SURFACE_TYPE_TRANSPARENT")) {
		m.alpha = MaterialAlpha::BLEND;
	}
	m.alpha_cutoff = ps.get_float("_Cutoff", ps.get_float("_AlphaCutoff", 0.5));
	m.alpha_cutoff = std::min(std::max(m.alpha_cutoff, 0.0), 1.0);

	// Culling: URP/HDRP write _Cull (0 = off) or _DoubleSidedEnable.
	if (ps.has_float("_Cull") && ps.get_float("_Cull", 2.0) < 0.5) {
		m.double_sided = true;
	}
	if (ps.get_float("_DoubleSidedEnable", 0.0) >= 0.5 || ps.get_float("_CullMode", 2.0) < 0.5) {
		m.double_sided = true;
	}

	// Things that cannot be carried over faithfully.
	if (m.metallic_tex.has_texture()) {
		if (m.family == ShaderFamily::HDRP_LIT) {
			m.warnings.push_back("The HDRP mask map packs metallic, occlusion, detail and smoothness in different channels; only its red channel is used as the metallic map.");
		} else {
			m.warnings.push_back("The metallic map's alpha holds smoothness in Unity; the engine cannot use it as roughness without inverting it, so roughness is the constant value.");
		}
	}
	if (ps.get_float("_SmoothnessTextureChannel", 0.0) >= 0.5 && m.albedo_tex.has_texture()) {
		m.warnings.push_back("Smoothness comes from the albedo alpha in Unity; not converted, roughness is the constant value.");
	}
	if (ps.has_tex_entry("_ParallaxMap") && ps.get_tex({ "_ParallaxMap" }).has_texture()) {
		m.warnings.push_back("Height / parallax map not converted.");
	}
	if (ps.has_tex_entry("_DetailAlbedoMap") && ps.get_tex({ "_DetailAlbedoMap" }).has_texture()) {
		m.warnings.push_back("Detail maps not converted.");
	}
	if (m.normal_tex.has_texture() && m.normal_scale <= 0.0) {
		m.warnings.push_back("Normal scale is zero; the normal map is kept but has no effect.");
	}
	return m;
}

} // namespace AssetBridge
