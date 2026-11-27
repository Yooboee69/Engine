/**************************************************************************/
/*  godot_text_writer.h                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Writes converted Unity data as Godot text resources: a StandardMaterial3D as .tres and a scene as
// .tscn (format=3). Property names and enum values were checked against this source tree, but the
// files produced here have not been loaded by a running engine (see README).

#include "unity_material_core.h"
#include "unity_scene_core.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace AssetBridge {

// Unity asset guid -> "res://" path of the corresponding file inside the Godot project (a texture,
// a model, a converted material .tres or a converted prefab .tscn).
using AssetMap = std::map<std::string, std::string>;

struct WriteResult {
	std::string text;
	std::vector<std::string> warnings;
};

inline std::string fmt_num(double p_v) {
	if (!std::isfinite(p_v)) {
		return "0";
	}
	if (p_v > 1e15) {
		p_v = 1e15;
	}
	if (p_v < -1e15) {
		p_v = -1e15;
	}
	char buf[64];
	snprintf(buf, sizeof(buf), "%.6f", p_v);
	std::string s = buf;
	if (s.find('.') != std::string::npos) {
		while (!s.empty() && s.back() == '0') {
			s.pop_back();
		}
		if (!s.empty() && s.back() == '.') {
			s.pop_back();
		}
	}
	if (s == "-0" || s.empty()) {
		s = "0";
	}
	return s;
}

inline std::string quote_text(const std::string &p_text) {
	std::string r = "\"";
	for (char c : p_text) {
		if (c == '"' || c == '\\') {
			r += '\\';
			r += c;
		} else if (c == '\n') {
			r += "\\n";
		} else if (c == '\t') {
			r += "\\t";
		} else if ((unsigned char)c < 0x20) {
			r += ' ';
		} else {
			r += c;
		}
	}
	r += '"';
	return r;
}

inline std::string color_text(const Color4 &c) {
	return "Color(" + fmt_num(c.r) + ", " + fmt_num(c.g) + ", " + fmt_num(c.b) + ", " + fmt_num(c.a) + ")";
}

inline std::string vec3_text(double x, double y, double z) {
	return "Vector3(" + fmt_num(x) + ", " + fmt_num(y) + ", " + fmt_num(z) + ")";
}

// Transform3D(basis rows..., origin) from translation, rotation (quaternion) and scale.
// Returns an empty string for the identity transform.
inline std::string transform_text(const Vec3 &p_pos, const Quat &p_rot, const Vec3 &p_scale) {
	const Mat3 b = basis_from_trs(p_rot, p_scale);
	std::string s = "Transform3D(";
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			s += fmt_num(b.m[i][j]) + ", ";
		}
	}
	s += fmt_num(p_pos.x) + ", " + fmt_num(p_pos.y) + ", " + fmt_num(p_pos.z) + ")";
	if (s == "Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0)") {
		return std::string();
	}
	return s;
}

namespace WriterDetail {

// Collects ext_resource lines and hands out ids.
class ExtResources {
	struct Entry {
		std::string type;
		std::string path;
		std::string id;
	};
	std::vector<Entry> entries;

public:
	std::string get(const std::string &p_type, const std::string &p_path) {
		for (const Entry &e : entries) {
			if (e.path == p_path && e.type == p_type) {
				return e.id;
			}
		}
		Entry e;
		e.type = p_type;
		e.path = p_path;
		e.id = std::to_string(entries.size() + 1) + "_" + (p_type == "Texture2D" ? "tex" : (p_type == "PackedScene" ? "scn" : "res"));
		entries.push_back(e);
		return e.id;
	}
	bool empty() const { return entries.empty(); }
	std::string text() const {
		std::string s;
		for (const Entry &e : entries) {
			s += "[ext_resource type=" + quote_text(e.type) + " path=" + quote_text(e.path) + " id=" + quote_text(e.id) + "]\n";
		}
		return s;
	}
};

inline bool ends_with_ci(const std::string &p_text, const char *p_suffix) {
	const std::string suffix = p_suffix;
	if (p_text.size() < suffix.size()) {
		return false;
	}
	for (size_t i = 0; i < suffix.size(); i++) {
		char a = p_text[p_text.size() - suffix.size() + i];
		char b = suffix[i];
		if (a >= 'A' && a <= 'Z') {
			a = (char)(a - 'A' + 'a');
		}
		if (a != b) {
			return false;
		}
	}
	return true;
}

} // namespace WriterDetail

inline WriteResult write_material_tres(const MaterialDesc &p_mat, const AssetMap &p_assets) {
	using namespace WriterDetail;
	WriteResult out;
	ExtResources ext;
	std::string body;

	auto texture = [&](const TexSlot &p_slot, const char *p_what) -> std::string {
		if (!p_slot.has_texture()) {
			return std::string();
		}
		auto it = p_assets.find(p_slot.ref.guid);
		if (it == p_assets.end()) {
			out.warnings.push_back(std::string("The ") + p_what + " texture (guid " + p_slot.ref.guid + ") is not among the imported files; left empty.");
			return std::string();
		}
		return ext.get("Texture2D", it->second);
	};

	if (!p_mat.name.empty()) {
		body += "resource_name = " + quote_text(p_mat.name) + "\n";
	}
	switch (p_mat.alpha) {
		case MaterialAlpha::CUTOUT:
			body += "transparency = 2\nalpha_scissor_threshold = " + fmt_num(p_mat.alpha_cutoff) + "\n";
			break;
		case MaterialAlpha::BLEND:
			body += "transparency = 1\n";
			break;
		case MaterialAlpha::SOLID:
			break;
	}
	if (p_mat.double_sided) {
		body += "cull_mode = 2\n";
	}
	body += "albedo_color = " + color_text(p_mat.albedo) + "\n";
	std::string id = texture(p_mat.albedo_tex, "albedo");
	if (!id.empty()) {
		body += "albedo_texture = ExtResource(" + quote_text(id) + ")\n";
	}

	id = texture(p_mat.metallic_tex, "metallic");
	if (!id.empty()) {
		body += "metallic = 1\n"; // Unity ignores the slider when a map is present; Godot multiplies by it
		body += "metallic_texture = ExtResource(" + quote_text(id) + ")\n";
	} else {
		body += "metallic = " + fmt_num(p_mat.metallic) + "\n";
	}
	body += "roughness = " + fmt_num(1.0 - p_mat.smoothness) + "\n";

	id = texture(p_mat.normal_tex, "normal");
	if (!id.empty()) {
		body += "normal_enabled = true\n";
		body += "normal_scale = " + fmt_num(p_mat.normal_scale) + "\n";
		body += "normal_texture = ExtResource(" + quote_text(id) + ")\n";
	}
	id = texture(p_mat.occlusion_tex, "occlusion");
	if (!id.empty()) {
		body += "ao_enabled = true\n";
		body += "ao_light_affect = " + fmt_num(std::min(std::max(p_mat.occlusion_strength, 0.0), 1.0)) + "\n";
		body += "ao_texture = ExtResource(" + quote_text(id) + ")\n";
		body += "ao_texture_channel = 1\n"; // Unity stores occlusion in the green channel
	}

	const std::string emission_id = texture(p_mat.emission_tex, "emission");
	if (p_mat.emission_enabled || !emission_id.empty()) {
		// Unity emission colours are HDR; Godot's colour is clamped, so the excess goes in the multiplier.
		double peak = std::max(p_mat.emission.r, std::max(p_mat.emission.g, p_mat.emission.b));
		Color4 c = p_mat.emission;
		double multiplier = 1.0;
		if (peak > 1.0) {
			c.r /= peak;
			c.g /= peak;
			c.b /= peak;
			multiplier = peak;
		}
		if (p_mat.emission_enabled || !emission_id.empty()) {
			body += "emission_enabled = true\n";
			body += "emission = " + color_text(Color4{ c.r, c.g, c.b, 1.0 }) + "\n";
			if (multiplier != 1.0) {
				body += "emission_energy_multiplier = " + fmt_num(multiplier) + "\n";
			}
			if (!emission_id.empty()) {
				body += "emission_operator = 1\n"; // Unity multiplies colour by texture
				body += "emission_texture = ExtResource(" + quote_text(emission_id) + ")\n";
			}
		}
	}

	const bool tiled = p_mat.albedo_tex.scale_x != 1.0 || p_mat.albedo_tex.scale_y != 1.0;
	const bool offset = p_mat.albedo_tex.offset_x != 0.0 || p_mat.albedo_tex.offset_y != 0.0;
	if (tiled) {
		body += "uv1_scale = " + vec3_text(p_mat.albedo_tex.scale_x, p_mat.albedo_tex.scale_y, 1.0) + "\n";
	}
	if (offset) {
		body += "uv1_offset = " + vec3_text(p_mat.albedo_tex.offset_x, p_mat.albedo_tex.offset_y, 0.0) + "\n";
		out.warnings.push_back("Texture offset was copied as is; Unity's UV origin is bottom-left and Godot's top-left, so the vertical offset may need to be negated.");
	}

	out.text = "[gd_resource type=\"StandardMaterial3D\" format=3]\n\n";
	if (!ext.empty()) {
		out.text += ext.text() + "\n";
	}
	out.text += "[resource]\n" + body;
	return out;
}

struct SceneWriteOptions {
	std::string root_name = "Scene";
	AxisMode axis = AxisMode::FLIP_X;
};

inline WriteResult write_scene_tscn(const SceneResult &p_scene, const SceneWriteOptions &p_options, const AssetMap &p_assets) {
	using namespace WriterDetail;
	WriteResult out;
	ExtResources ext;
	std::vector<std::string> subs; // text of each sub_resource, in order
	std::map<Primitive, std::string> sub_ids;
	bool warned_model_materials = false;

	auto primitive_sub = [&](Primitive p) -> std::string {
		auto it = sub_ids.find(p);
		if (it != sub_ids.end()) {
			return it->second;
		}
		std::string type, props;
		switch (p) {
			case Primitive::CUBE:
				type = "BoxMesh";
				props = "size = Vector3(1, 1, 1)\n";
				break;
			case Primitive::SPHERE:
				type = "SphereMesh";
				props = "radius = 0.5\nheight = 1\n";
				break;
			case Primitive::CAPSULE:
				type = "CapsuleMesh";
				props = "radius = 0.5\nheight = 2\n";
				break;
			case Primitive::CYLINDER:
				type = "CylinderMesh";
				props = "top_radius = 0.5\nbottom_radius = 0.5\nheight = 2\n";
				break;
			case Primitive::PLANE:
				type = "PlaneMesh";
				props = "size = Vector2(10, 10)\n";
				break;
			case Primitive::QUAD:
				type = "QuadMesh";
				props = "size = Vector2(1, 1)\n";
				// Unity quads face -Z. The Godot quad faces +Z, which is the same direction only with the Z mirror.
				if (p_options.axis != AxisMode::FLIP_Z) {
					props += "flip_faces = true\n";
				}
				break;
			case Primitive::NONE:
				return std::string();
		}
		const std::string id = type + "_" + std::to_string(subs.size() + 1);
		subs.push_back("[sub_resource type=" + quote_text(type) + " id=" + quote_text(id) + "]\n" + props);
		sub_ids[p] = id;
		return id;
	};

	// Single top-level node (that is not an instance) becomes the scene root; otherwise add one.
	int top_level = 0;
	for (const SceneNode &n : p_scene.nodes) {
		if (n.parent < 0) {
			top_level++;
		}
	}
	const bool single_root = top_level == 1 && !p_scene.nodes.empty() && p_scene.nodes[0].kind != NodeKind::PREFAB_INSTANCE;

	std::vector<std::string> paths(p_scene.nodes.size());
	std::string nodes_text;
	if (!single_root) {
		nodes_text += "[node name=" + quote_text(sanitize_node_name(p_options.root_name)) + " type=\"Node3D\"]\n\n";
	}

	for (size_t i = 0; i < p_scene.nodes.size(); i++) {
		const SceneNode &n = p_scene.nodes[i];
		const bool is_root = single_root && i == 0;
		const std::string parent_path = n.parent < 0 ? std::string(".") : paths[n.parent];
		paths[i] = is_root ? std::string(".") : (parent_path == "." ? n.name : parent_path + "/" + n.name);

		std::string type = "Node3D";
		std::string instance_id;
		std::string extra;

		switch (n.kind) {
			case NodeKind::NODE3D:
				break;
			case NodeKind::DIRECTIONAL_LIGHT:
				type = "DirectionalLight3D";
				break;
			case NodeKind::OMNI_LIGHT:
				type = "OmniLight3D";
				extra += "omni_range = " + fmt_num(n.light_range) + "\n";
				break;
			case NodeKind::SPOT_LIGHT:
				type = "SpotLight3D";
				extra += "spot_range = " + fmt_num(n.light_range) + "\n";
				extra += "spot_angle = " + fmt_num(n.spot_angle) + "\n";
				break;
			case NodeKind::CAMERA:
				type = "Camera3D";
				if (n.orthographic) {
					extra += "projection = 1\nsize = " + fmt_num(n.ortho_size) + "\n";
				} else {
					extra += "fov = " + fmt_num(n.fov) + "\n";
				}
				extra += "near = " + fmt_num(n.near_clip) + "\nfar = " + fmt_num(n.far_clip) + "\n";
				break;
			case NodeKind::PREFAB_INSTANCE: {
				auto it = p_assets.find(n.prefab_ref.guid);
				if (it == p_assets.end()) {
					out.warnings.push_back("Prefab instance \"" + n.name + "\": the prefab (guid " + n.prefab_ref.guid + ") was not imported; an empty node was written.");
				} else {
					instance_id = ext.get("PackedScene", it->second);
				}
				break;
			}
			case NodeKind::MESH: {
				type = "MeshInstance3D";
				bool as_instance = false;
				if (n.primitive != Primitive::NONE) {
					extra += "mesh = SubResource(" + quote_text(primitive_sub(n.primitive)) + ")\n";
				} else {
					auto it = p_assets.find(n.mesh_ref.guid);
					if (it == p_assets.end()) {
						type = "Node3D";
						out.warnings.push_back("\"" + n.name + "\": the mesh (guid " + n.mesh_ref.guid + ") was not imported; an empty node was written.");
					} else if (ends_with_ci(it->second, ".obj")) {
						extra += "mesh = ExtResource(" + quote_text(ext.get("Mesh", it->second)) + ")\n";
					} else {
						// A model file imports as a scene; the whole scene is instanced.
						as_instance = true;
						instance_id = ext.get("PackedScene", it->second);
						out.warnings.push_back("\"" + n.name + "\": the model is instanced as a whole; Unity's choice of one sub-mesh inside the file (" + SceneDetail::ref_text(n.mesh_ref) + ") is not honoured.");
					}
				}
				if (!n.material_refs.empty()) {
					if (as_instance) {
						if (!warned_model_materials) {
							warned_model_materials = true;
							out.warnings.push_back("Materials assigned in Unity to instanced models were not applied; those models keep the materials of their own import.");
						}
					} else if (type == "MeshInstance3D") {
						for (size_t m = 0; m < n.material_refs.size(); m++) {
							if (n.material_refs[m].is_null()) {
								continue;
							}
							auto it = p_assets.find(n.material_refs[m].guid);
							if (it == p_assets.end()) {
								out.warnings.push_back("\"" + n.name + "\": material " + std::to_string(m) + " (guid " + n.material_refs[m].guid + ") was not imported.");
								continue;
							}
							extra += "surface_material_override/" + std::to_string(m) + " = ExtResource(" + quote_text(ext.get("Material", it->second)) + ")\n";
						}
					}
				}
				break;
			}
		}

		if (n.kind == NodeKind::DIRECTIONAL_LIGHT || n.kind == NodeKind::OMNI_LIGHT || n.kind == NodeKind::SPOT_LIGHT) {
			extra = "light_color = " + color_text(Color4{ n.light_color.r, n.light_color.g, n.light_color.b, 1.0 }) + "\nlight_energy = " + fmt_num(n.light_energy) + "\n" + (n.shadows ? "shadow_enabled = true\n" : "") + extra;
		}

		std::string header = "[node name=" + quote_text(n.name);
		if (!instance_id.empty()) {
			header += " parent=" + quote_text(parent_path) + " instance=ExtResource(" + quote_text(instance_id) + ")]\n";
		} else {
			header += " type=" + quote_text(type);
			if (!is_root) {
				header += " parent=" + quote_text(parent_path);
			}
			header += "]\n";
		}
		nodes_text += header;
		const std::string t = transform_text(n.position, n.rotation, n.scale);
		if (!t.empty()) {
			nodes_text += "transform = " + t + "\n";
		}
		if (!n.visible) {
			nodes_text += "visible = false\n";
		}
		nodes_text += extra + "\n";
	}

	out.text = "[gd_scene format=3]\n\n";
	if (!ext.empty()) {
		out.text += ext.text() + "\n";
	}
	for (const std::string &s : subs) {
		out.text += s + "\n";
	}
	out.text += nodes_text;
	// exactly one trailing newline
	while (out.text.size() >= 2 && out.text[out.text.size() - 1] == '\n' && out.text[out.text.size() - 2] == '\n') {
		out.text.pop_back();
	}
	return out;
}

} // namespace AssetBridge
