/**************************************************************************/
/*  unity_scene_core.h                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Turns the parsed documents of a Unity .prefab or .unity file into a flat, parent-before-child
// list of neutral scene nodes. It converts: the GameObject / Transform hierarchy, mesh filters
// (built-in primitives and references to model files), mesh renderer material lists, lights,
// cameras and nested prefab instances (a heuristic, see below).
//
// It does NOT convert scripts (MonoBehaviour), colliders, rigid bodies, animators, audio,
// particle systems, terrains, UI canvases or skinned meshes. Each of those is counted by name in
// `unsupported` so the report can say exactly what was left out.

#include "unity_types.h"
#include "unity_yaml.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace AssetBridge {

enum class NodeKind {
	NODE3D,
	MESH,
	DIRECTIONAL_LIGHT,
	OMNI_LIGHT,
	SPOT_LIGHT,
	CAMERA,
	PREFAB_INSTANCE,
};

enum class Primitive {
	NONE,
	CUBE,
	SPHERE,
	CAPSULE,
	CYLINDER,
	PLANE,
	QUAD,
};

struct SceneNode {
	std::string name;
	NodeKind kind = NodeKind::NODE3D;
	int parent = -1; // index into SceneResult::nodes (always smaller than this node's index), -1 = top level
	bool visible = true;

	Vec3 position; // already converted to Godot axes
	Quat rotation; // already converted (including the forward fix for lights and cameras)
	Vec3 scale{ 1.0, 1.0, 1.0 };

	// MESH
	Primitive primitive = Primitive::NONE;
	UnityRef mesh_ref; // used when primitive == NONE
	std::vector<UnityRef> material_refs;

	// Lights
	Color4 light_color;
	double light_energy = 1.0;
	double light_range = 10.0;
	double spot_angle = 30.0; // Godot's angular radius (half of Unity's full cone angle)
	bool shadows = false;

	// Camera
	double fov = 60.0;
	double near_clip = 0.3;
	double far_clip = 1000.0;
	bool orthographic = false;
	double ortho_size = 10.0; // Godot's Camera3D.size (full height)

	// PREFAB_INSTANCE
	UnityRef prefab_ref;
};

struct SceneResult {
	std::vector<SceneNode> nodes;
	std::vector<std::string> warnings;
	std::map<std::string, int> unsupported; // Unity component type name -> number of components left out
};

struct SceneOptions {
	AxisMode axis = AxisMode::FLIP_X;
};

inline const char *builtin_extra_guid() { return "0000000000000000e000000000000000"; }

inline Primitive primitive_from_builtin_mesh(int64_t p_file_id) {
	switch (p_file_id) {
		case 10202:
			return Primitive::CUBE;
		case 10206:
			return Primitive::CYLINDER;
		case 10207:
			return Primitive::SPHERE;
		case 10208:
			return Primitive::CAPSULE;
		case 10209:
			return Primitive::PLANE;
		case 10210:
			return Primitive::QUAD;
		default:
			return Primitive::NONE;
	}
}

// Godot node names cannot contain . : @ / " %  and cannot be empty.
inline std::string sanitize_node_name(const std::string &p_name) {
	std::string r;
	for (char c : p_name) {
		if (c == '.' || c == ':' || c == '@' || c == '/' || c == '"' || c == '%' || c == '\\' || (unsigned char)c < 0x20) {
			r += '_';
		} else {
			r += c;
		}
	}
	// trim spaces
	size_t a = 0, b = r.size();
	while (a < b && r[a] == ' ') {
		a++;
	}
	while (b > a && r[b - 1] == ' ') {
		b--;
	}
	r = r.substr(a, b - a);
	return r.empty() ? std::string("Node") : r;
}

namespace SceneDetail {

struct Raw {
	SceneNode node;
	int64_t transform_id = 0;
	std::vector<int64_t> child_transform_ids; // order of m_Children
	int64_t parent_transform_id = 0;
	bool is_prefab = false;
	bool parent_resolved = false;
	int parent = -1;
};

inline std::string ref_text(const UnityRef &p_ref) {
	return "fileID " + std::to_string((long long)p_ref.file_id);
}

} // namespace SceneDetail

inline SceneResult convert_scene(const std::vector<UnityYaml::Document> &p_docs, const SceneOptions &p_options) {
	using namespace SceneDetail;
	using UnityYaml::Document;
	using UnityYaml::Node;

	SceneResult result;
	const AxisMode axis = p_options.axis;

	std::map<int64_t, size_t> by_id;
	for (size_t i = 0; i < p_docs.size(); i++) {
		if (p_docs[i].file_id != 0 && !by_id.count(p_docs[i].file_id)) {
			by_id[p_docs[i].file_id] = i;
		}
	}
	auto doc_of = [&](int64_t p_id) -> const Document * {
		auto it = by_id.find(p_id);
		return it == by_id.end() ? nullptr : &p_docs[it->second];
	};

	std::vector<Raw> raws;
	std::map<int64_t, int> transform_to_raw; // Transform fileID -> index in raws
	std::map<int64_t, int> prefab_to_raw; // PrefabInstance fileID -> index in raws
	bool warned_rect = false;
	bool warned_stripped_parent = false;

	// 1. GameObjects.
	for (size_t i = 0; i < p_docs.size(); i++) {
		const Document &d = p_docs[i];
		if (d.class_id != 1 || d.stripped) {
			continue;
		}
		Raw raw;
		SceneNode &n = raw.node;
		n.name = d.body.at("m_Name").str();
		n.visible = d.body.at("m_IsActive").boolean(true);

		const Document *transform = nullptr;
		const Document *mesh_filter = nullptr;
		const Document *light = nullptr;
		const Document *camera = nullptr;
		const Document *renderer = nullptr;
		const Node &components = d.body.at("m_Component");
		for (size_t c = 0; c < components.size(); c++) {
			const Node &item = components.item(c);
			// New format: "- component: {fileID: N}"; old format: "- 4: {fileID: N}".
			if (!item.is_map() || item.values.empty()) {
				continue;
			}
			const int64_t cid = item.values[0].at("fileID").integer();
			const Document *cd = doc_of(cid);
			if (!cd) {
				continue;
			}
			switch (cd->class_id) {
				case 4:
					transform = cd;
					break;
				case 224:
					transform = cd;
					result.unsupported["RectTransform"]++;
					if (!warned_rect) {
						warned_rect = true;
						result.warnings.push_back("UI objects (RectTransform) were converted as plain 3D nodes; anchors, canvases and UI components are not supported.");
					}
					break;
				case 33:
					mesh_filter = cd;
					break;
				case 23:
					renderer = cd;
					break;
				case 108:
					light = cd;
					break;
				case 20:
					camera = cd;
					break;
				default:
					result.unsupported[cd->type_name]++;
					break;
			}
		}

		bool forward = false; // lights and cameras
		if (light) {
			const Node &b = light->body;
			const int type = (int)b.at("m_Type").integer();
			n.kind = type == 1 ? NodeKind::DIRECTIONAL_LIGHT : (type == 0 ? NodeKind::SPOT_LIGHT : NodeKind::OMNI_LIGHT);
			if (type == 3 || type == 4) {
				result.warnings.push_back("\"" + n.name + "\": area light converted to an omni light.");
			}
			n.light_color = read_color(b.at("m_Color"));
			n.light_energy = b.at("m_Intensity").num(1.0);
			n.light_range = b.at("m_Range").num(10.0);
			n.spot_angle = b.at("m_SpotAngle").num(30.0) / 2.0;
			n.shadows = b.at("m_Shadows").at("m_Type").integer() != 0;
			forward = true;
			if (mesh_filter || camera) {
				result.warnings.push_back("\"" + n.name + "\" has a light together with a mesh or camera; only the light was converted.");
			}
		} else if (camera) {
			const Node &b = camera->body;
			n.kind = NodeKind::CAMERA;
			n.fov = b.at("field of view").num(60.0);
			n.near_clip = b.at("near clip plane").num(0.3);
			n.far_clip = b.at("far clip plane").num(1000.0);
			n.orthographic = b.at("orthographic").boolean(false);
			n.ortho_size = 2.0 * b.at("orthographic size").num(5.0);
			forward = true;
			if (mesh_filter) {
				result.warnings.push_back("\"" + n.name + "\" has a camera together with a mesh; only the camera was converted.");
			}
		} else if (mesh_filter) {
			n.kind = NodeKind::MESH;
			const UnityRef mesh = UnityRef::from_node(mesh_filter->body.at("m_Mesh"));
			if (mesh.is_null()) {
				n.kind = NodeKind::NODE3D;
				result.warnings.push_back("\"" + n.name + "\": the mesh filter has no mesh.");
			} else if (mesh.guid == builtin_extra_guid()) {
				n.primitive = primitive_from_builtin_mesh(mesh.file_id);
				if (n.primitive == Primitive::NONE) {
					n.kind = NodeKind::NODE3D;
					result.warnings.push_back("\"" + n.name + "\": built-in mesh " + ref_text(mesh) + " is not a known primitive.");
				}
			} else {
				n.mesh_ref = mesh;
			}
			if (renderer) {
				const Node &mats = renderer->body.at("m_Materials");
				for (size_t m = 0; m < mats.size(); m++) {
					n.material_refs.push_back(UnityRef::from_node(mats.item(m)));
				}
				if (!renderer->body.at("m_Enabled").boolean(true)) {
					result.warnings.push_back("\"" + n.name + "\": the mesh renderer is disabled in Unity but the mesh was imported visible.");
				}
			}
		}

		if (transform) {
			const Node &b = transform->body;
			raw.transform_id = transform->file_id;
			raw.parent_transform_id = b.at("m_Father").at("fileID").integer();
			const Node &kids = b.at("m_Children");
			for (size_t k = 0; k < kids.size(); k++) {
				raw.child_transform_ids.push_back(kids.item(k).at("fileID").integer());
			}
			n.position = convert_position(read_vec3(b.at("m_LocalPosition")), axis);
			const Quat q = read_quat(b.at("m_LocalRotation"));
			n.rotation = forward ? convert_forward_rotation(q, axis) : convert_rotation(q, axis);
			n.scale = read_vec3(b.at("m_LocalScale"), Vec3{ 1.0, 1.0, 1.0 });
		} else {
			result.warnings.push_back("\"" + n.name + "\" has no Transform; placed at the origin.");
			n.rotation = forward ? convert_forward_rotation(Quat(), axis) : Quat();
		}
		if (raw.transform_id != 0) {
			transform_to_raw[raw.transform_id] = (int)raws.size();
		}
		raws.push_back(raw);
	}

	// 2. Prefab instances.
	for (size_t i = 0; i < p_docs.size(); i++) {
		const Document &d = p_docs[i];
		if (d.class_id != 1001 || d.stripped) {
			continue;
		}
		Raw raw;
		raw.is_prefab = true;
		SceneNode &n = raw.node;
		n.kind = NodeKind::PREFAB_INSTANCE;
		n.name = "PrefabInstance";
		const Node &mod = d.body.at("m_Modification");
		n.prefab_ref = UnityRef::from_node(d.body.at(d.body.has("m_SourcePrefab") ? "m_SourcePrefab" : "m_ParentPrefab"));
		raw.parent_transform_id = mod.at("m_TransformParent").at("fileID").integer();

		// Collect the transform overrides per target. The root transform of the prefab is not known
		// without reading the prefab itself, so the target with the most transform overrides is used.
		struct Overrides {
			int64_t target = 0;
			int count = 0;
			Vec3 pos;
			Quat rot;
			Vec3 scale{ 1.0, 1.0, 1.0 };
		};
		std::vector<Overrides> groups;
		const Node &list = mod.at("m_Modifications");
		for (size_t m = 0; m < list.size(); m++) {
			const Node &e = list.item(m);
			const std::string path = e.at("propertyPath").str();
			const double value = e.at("value").num(0.0);
			if (path == "m_Name") {
				const std::string v = e.at("value").str();
				if (!v.empty()) {
					n.name = v;
				}
				continue;
			}
			const bool is_pos = path.rfind("m_LocalPosition.", 0) == 0;
			const bool is_rot = path.rfind("m_LocalRotation.", 0) == 0;
			const bool is_scale = path.rfind("m_LocalScale.", 0) == 0;
			if (!is_pos && !is_rot && !is_scale) {
				continue;
			}
			const int64_t target = e.at("target").at("fileID").integer();
			Overrides *g = nullptr;
			for (Overrides &o : groups) {
				if (o.target == target) {
					g = &o;
				}
			}
			if (!g) {
				groups.push_back(Overrides());
				g = &groups.back();
				g->target = target;
			}
			g->count++;
			const char axis_char = path.back();
			double *slot = nullptr;
			if (is_pos) {
				slot = axis_char == 'x' ? &g->pos.x : (axis_char == 'y' ? &g->pos.y : (axis_char == 'z' ? &g->pos.z : nullptr));
			} else if (is_rot) {
				slot = axis_char == 'x' ? &g->rot.x : (axis_char == 'y' ? &g->rot.y : (axis_char == 'z' ? &g->rot.z : (axis_char == 'w' ? &g->rot.w : nullptr)));
			} else {
				slot = axis_char == 'x' ? &g->scale.x : (axis_char == 'y' ? &g->scale.y : (axis_char == 'z' ? &g->scale.z : nullptr));
			}
			if (slot) {
				*slot = value;
			}
		}
		if (!groups.empty()) {
			size_t best = 0;
			for (size_t g = 1; g < groups.size(); g++) {
				if (groups[g].count > groups[best].count) {
					best = g;
				}
			}
			if (groups.size() > 1) {
				result.warnings.push_back("Prefab instance \"" + n.name + "\" overrides the transforms of " + std::to_string(groups.size()) + " objects; the one with the most overrides (" + ref_text(UnityRef{ groups[best].target, "", 0 }) + ") was taken as the root. This is a guess.");
			}
			n.position = convert_position(groups[best].pos, axis);
			n.rotation = convert_rotation(groups[best].rot, axis);
			n.scale = groups[best].scale;
		}
		if (d.file_id != 0) {
			prefab_to_raw[d.file_id] = (int)raws.size();
		}
		raws.push_back(raw);
	}

	// 3. A child attached to a prefab instance points at a "stripped" Transform of that instance.
	for (const Document &d : p_docs) {
		if (!d.stripped || (d.class_id != 4 && d.class_id != 224)) {
			continue;
		}
		const int64_t pi = d.body.at("m_PrefabInstance").at("fileID").integer();
		auto it = prefab_to_raw.find(pi);
		if (it != prefab_to_raw.end() && d.file_id != 0) {
			transform_to_raw[d.file_id] = it->second;
		}
	}

	// 4. Resolve parents.
	for (size_t i = 0; i < raws.size(); i++) {
		Raw &r = raws[i];
		r.parent = -1;
		if (r.parent_transform_id != 0) {
			auto it = transform_to_raw.find(r.parent_transform_id);
			if (it == transform_to_raw.end()) {
				result.warnings.push_back("\"" + r.node.name + "\": parent " + ref_text(UnityRef{ r.parent_transform_id, "", 0 }) + " was not found; placed at the top level.");
			} else if (it->second == (int)i) {
				result.warnings.push_back("\"" + r.node.name + "\" is its own parent; placed at the top level.");
			} else {
				r.parent = it->second;
				if (raws[it->second].is_prefab && !r.is_prefab && !warned_stripped_parent) {
					warned_stripped_parent = true;
					result.warnings.push_back("Objects added under a prefab instance are attached to the instance's root, not to the specific child they were attached to in Unity.");
				}
			}
		}
	}

	// 5. Order: children of a node follow its m_Children order (then document order). Parents come
	// first. Objects caught in a parent cycle are never reached and are reported.
	std::vector<std::vector<int>> children(raws.size());
	std::vector<int> roots;
	for (size_t i = 0; i < raws.size(); i++) {
		if (raws[i].parent < 0) {
			roots.push_back((int)i);
		} else {
			children[raws[i].parent].push_back((int)i);
		}
	}
	for (size_t p = 0; p < raws.size(); p++) {
		if (children[p].size() < 2 || raws[p].child_transform_ids.empty()) {
			continue;
		}
		std::map<int64_t, size_t> rank;
		for (size_t k = 0; k < raws[p].child_transform_ids.size(); k++) {
			rank.emplace(raws[p].child_transform_ids[k], k);
		}
		std::stable_sort(children[p].begin(), children[p].end(), [&](int a, int b) {
			auto ra = rank.find(raws[a].transform_id);
			auto rb = rank.find(raws[b].transform_id);
			const size_t ka = ra == rank.end() ? rank.size() : ra->second;
			const size_t kb = rb == rank.end() ? rank.size() : rb->second;
			return ka < kb;
		});
	}

	std::vector<int> new_index(raws.size(), -1);
	std::vector<std::set<std::string>> used_names; // per output node (children names) ; index 0 = top level
	used_names.emplace_back();
	std::vector<std::pair<int, int>> stack; // (raw index, output parent)
	for (size_t k = roots.size(); k > 0; k--) {
		stack.push_back({ roots[k - 1], -1 });
	}
	while (!stack.empty()) {
		const std::pair<int, int> top = stack.back();
		stack.pop_back();
		SceneNode node = raws[top.first].node;
		node.parent = top.second;
		const std::string base = sanitize_node_name(node.name);
		std::set<std::string> &siblings = used_names[top.second + 1];
		std::string unique = base;
		for (int suffix = 2; siblings.count(unique); suffix++) {
			unique = base + "_" + std::to_string(suffix);
		}
		siblings.insert(unique);
		node.name = unique;
		const int out = (int)result.nodes.size();
		new_index[top.first] = out;
		result.nodes.push_back(node);
		used_names.emplace_back();
		for (size_t k = children[top.first].size(); k > 0; k--) {
			stack.push_back({ children[top.first][k - 1], out });
		}
	}
	if (result.nodes.size() != raws.size()) {
		result.warnings.push_back(std::to_string(raws.size() - result.nodes.size()) + " object(s) were skipped because their parent links form a cycle.");
	}
	return result;
}

} // namespace AssetBridge
