/**************************************************************************/
/*  import_plan.h                                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Decides what the Import Hub does with each file of a Unity project / .unitypackage / loose folder
// and performs the text conversions. All file reading and writing stays in the editor code; this
// header only maps names and converts text, so it can be tested without the engine.

#include "asset_sniffer.h"
#include "godot_text_writer.h"
#include "unity_material_core.h"
#include "unity_scene_core.h"
#include "unity_yaml.h"
#include "unreal_package_core.h"
#include "unitypackage_core.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace AssetBridge {

enum class PlanAction {
	COPY, // copied unchanged
	CONVERT_MATERIAL, // Unity .mat -> StandardMaterial3D .tres
	CONVERT_SCENE, // Unity .prefab / .unity -> .tscn
	REPORT_ONLY, // listed in the report, not written into the project
};

struct PlanInput {
	std::string path; // relative path inside the source ("Assets/Models/tree.fbx")
	Probe probe; // head (and tail for .pak) bytes; probe.name should be the path
	std::string guid; // from the matching .meta, empty if unknown
};

struct PlanItem {
	std::string source; // relative source path
	FormatInfo format;
	PlanAction action = PlanAction::REPORT_ONLY;
	std::string target; // path relative to the import root, empty for REPORT_ONLY
	std::string guid;
	std::string note;
};

struct PlanOptions {
	std::string root = "imported"; // folder inside the project, no "res://"
	AxisMode axis = AxisMode::FLIP_X;
};

struct ImportPlan {
	std::vector<PlanItem> items;
	AssetMap assets; // Unity guid -> "res://" path of the file the Hub writes
	std::vector<std::string> warnings;
	int meta_files = 0; // .meta files read for GUIDs and not listed as items
	std::string root; // the import folder after cleaning, "" = project root; item targets are relative to it
};

// GUID of a .meta file: the "guid: <32 hex>" line. Empty if absent or malformed.
inline std::string parse_meta_guid(const std::string &p_meta) {
	size_t pos = 0;
	while (pos < p_meta.size()) {
		size_t end = p_meta.find('\n', pos);
		if (end == std::string::npos) {
			end = p_meta.size();
		}
		std::string line = p_meta.substr(pos, end - pos);
		pos = end + 1;
		size_t a = 0;
		while (a < line.size() && (line[a] == ' ' || line[a] == '\t')) {
			a++;
		}
		if (line.compare(a, 5, "guid:") != 0) {
			continue;
		}
		std::string v = line.substr(a + 5);
		size_t b = 0, e = v.size();
		while (b < e && (v[b] == ' ' || v[b] == '\t')) {
			b++;
		}
		while (e > b && (v[e - 1] == ' ' || v[e - 1] == '\r' || v[e - 1] == '\t')) {
			e--;
		}
		v = v.substr(b, e - b);
		if (v.size() != 32) {
			return std::string();
		}
		for (char &c : v) {
			if (c >= 'A' && c <= 'F') {
				c = (char)(c - 'A' + 'a');
			} else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
				return std::string();
			}
		}
		return v;
	}
	return std::string();
}

namespace PlanDetail {

inline std::string replace_extension(const std::string &p_path, const std::string &p_ext) {
	const size_t slash = p_path.find_last_of('/');
	const size_t dot = p_path.find_last_of('.');
	if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
		return p_path + p_ext;
	}
	return p_path.substr(0, dot) + p_ext;
}

inline std::string stem_of(const std::string &p_path) {
	const size_t slash = p_path.find_last_of('/');
	std::string name = slash == std::string::npos ? p_path : p_path.substr(slash + 1);
	const size_t dot = name.find_last_of('.');
	if (dot != std::string::npos && dot > 0) {
		name = name.substr(0, dot);
	}
	return name;
}

inline std::string lower_text(std::string s) {
	for (char &c : s) {
		if (c >= 'A' && c <= 'Z') {
			c = (char)(c - 'A' + 'a');
		}
	}
	return s;
}

// Adds "_2", "_3" ... before the extension until the (case-insensitive) path is unused.
inline std::string make_unique_path(const std::string &p_path, std::set<std::string> &r_used, bool &r_changed) {
	r_changed = false;
	std::string candidate = p_path;
	const size_t slash = p_path.find_last_of('/');
	const size_t dot = p_path.find_last_of('.');
	const bool has_ext = dot != std::string::npos && (slash == std::string::npos || dot > slash);
	const std::string base = has_ext ? p_path.substr(0, dot) : p_path;
	const std::string ext = has_ext ? p_path.substr(dot) : std::string();
	for (int n = 2; r_used.count(lower_text(candidate)); n++) {
		candidate = base + "_" + std::to_string(n) + ext;
		r_changed = true;
	}
	r_used.insert(lower_text(candidate));
	return candidate;
}

} // namespace PlanDetail

// Short human text for an inspected Unreal package (shown as the note of a REPORT_ONLY item).
inline std::string describe_unreal(const UnrealInfo &p_info) {
	if (!p_info.valid) {
		return "Could not read the Unreal header: " + p_info.error;
	}
	std::string s = p_info.ue5_version > 0 ? "Unreal Engine 5 package" : "Unreal Engine 4 package";
	s += " (file version " + std::to_string(p_info.ue4_version);
	if (p_info.ue5_version > 0) {
		s += " / UE5 " + std::to_string(p_info.ue5_version);
	}
	s += p_info.filter_editor_only ? ", cooked)" : ", editor)";
	if (!p_info.class_hints.empty()) {
		s += ". Contains: ";
		for (size_t i = 0; i < p_info.class_hints.size(); i++) {
			s += (i ? ", " : "") + p_info.class_hints[i];
		}
		s += ". " + unreal_class_advice(p_info.class_hints[0]);
	} else {
		s += ". The asset class could not be determined. Export it from the Unreal Editor in an interchange format.";
	}
	return s;
}

inline ImportPlan build_plan(const std::vector<PlanInput> &p_inputs, const PlanOptions &p_options) {
	using namespace PlanDetail;
	ImportPlan plan;

	std::string root;
	bool root_changed = false;
	if (!p_options.root.empty() && !sanitize_relative_path(p_options.root, root, root_changed)) {
		plan.warnings.push_back("The import folder name is not usable; \"imported\" is used instead.");
		root = "imported";
	}
	plan.root = root;
	const std::string prefix = root.empty() ? std::string("res://") : "res://" + root + "/";

	std::set<std::string> used;
	std::vector<PlanInput> sorted = p_inputs;
	std::sort(sorted.begin(), sorted.end(), [](const PlanInput &a, const PlanInput &b) { return a.path < b.path; });

	// Pass 1: classify; plain copies claim their names first so conversions get the "_2" suffix.
	struct Pending {
		const PlanInput *in;
		FormatInfo format;
	};
	std::vector<Pending> pending;
	for (const PlanInput &in : sorted) {
		std::string unused_clean;
		bool unused_changed = false;
		if (!sanitize_relative_path(in.path, unused_clean, unused_changed)) {
			plan.warnings.push_back("Skipped a file with an unsafe path.");
			continue;
		}
		FormatInfo f = detect(in.probe);
		if (f.id == FormatId::UNITY_META) {
			plan.meta_files++;
			continue;
		}
		pending.push_back({ &in, f });
	}

	auto clean_path = [](const std::string &p) {
		std::string out;
		bool c;
		sanitize_relative_path(p, out, c);
		return out;
	};

	for (int pass = 0; pass < 2; pass++) {
		for (const Pending &p : pending) {
			const FormatInfo &f = p.format;
			const bool convert = f.id == FormatId::UNITY_MATERIAL || f.id == FormatId::UNITY_PREFAB || f.id == FormatId::UNITY_SCENE;
			const bool copy = f.support == SupportLevel::NATIVE || f.support == SupportLevel::NEEDS_TOOL;
			if (pass == 0 && !copy) {
				continue; // pass 0: plain copies claim their names first
			}
			if (pass == 1 && copy) {
				continue; // pass 1: conversions and report-only items
			}
			PlanItem item;
			item.source = p.in->path;
			item.format = f;
			item.guid = p.in->guid;
			const std::string path = clean_path(p.in->path);
			if (copy) {
				item.action = PlanAction::COPY;
				bool changed;
				item.target = make_unique_path(path, used, changed);
				if (changed) {
					plan.warnings.push_back("Two files map to " + path + "; one was renamed to " + item.target + ".");
				}
			} else if (convert) {
				item.action = f.id == FormatId::UNITY_MATERIAL ? PlanAction::CONVERT_MATERIAL : PlanAction::CONVERT_SCENE;
				bool changed;
				item.target = make_unique_path(replace_extension(path, f.id == FormatId::UNITY_MATERIAL ? ".tres" : ".tscn"), used, changed);
				if (changed) {
					plan.warnings.push_back("The converted name of " + path + " was already taken; it was renamed to " + item.target + ".");
				}
			} else {
				item.action = PlanAction::REPORT_ONLY;
				item.note = f.advice;
			}
			if (!item.target.empty() && !item.guid.empty()) {
				if (plan.assets.count(item.guid)) {
					plan.warnings.push_back("Two files share the GUID " + item.guid + "; references to it may point at the wrong file.");
				} else {
					plan.assets[item.guid] = prefix + item.target;
				}
			}
			plan.items.push_back(item);
		}
	}
	std::stable_sort(plan.items.begin(), plan.items.end(), [](const PlanItem &a, const PlanItem &b) { return a.source < b.source; });
	return plan;
}

struct ConvertOutput {
	bool ok = false;
	std::string text;
	std::string error;
	std::vector<std::string> warnings;
};

// Converts the text of a Unity material / prefab / scene. p_assets maps GUIDs to project paths.
inline ConvertOutput convert_item(const PlanItem &p_item, const std::string &p_source_text, const AssetMap &p_assets, const PlanOptions &p_options) {
	ConvertOutput out;
	UnityYaml::ParseResult parsed = UnityYaml::parse(p_source_text);
	for (const std::string &e : parsed.errors) {
		out.warnings.push_back("YAML: " + e);
	}
	if (p_item.action == PlanAction::CONVERT_MATERIAL) {
		const UnityYaml::Document *mat = nullptr;
		for (const UnityYaml::Document &d : parsed.docs) {
			if (d.type_name == "Material") {
				mat = &d;
				break;
			}
		}
		if (!mat) {
			out.error = "No Material found in this file.";
			return out;
		}
		const MaterialDesc desc = parse_material(*mat);
		WriteResult w = write_material_tres(desc, p_assets);
		for (const std::string &x : desc.warnings) {
			out.warnings.push_back(x);
		}
		for (const std::string &x : w.warnings) {
			out.warnings.push_back(x);
		}
		out.text = w.text;
		out.ok = true;
		return out;
	}
	if (p_item.action == PlanAction::CONVERT_SCENE) {
		if (parsed.docs.empty()) {
			out.error = "The file has no readable Unity objects.";
			return out;
		}
		SceneOptions so;
		so.axis = p_options.axis;
		SceneResult scene = convert_scene(parsed.docs, so);
		SceneWriteOptions wo;
		wo.axis = p_options.axis;
		wo.root_name = PlanDetail::stem_of(p_item.source);
		WriteResult w = write_scene_tscn(scene, wo, p_assets);
		for (const std::string &x : scene.warnings) {
			out.warnings.push_back(x);
		}
		for (const auto &kv : scene.unsupported) {
			out.warnings.push_back(std::to_string(kv.second) + " " + kv.first + " component" + (kv.second == 1 ? "" : "s") + " not converted.");
		}
		for (const std::string &x : w.warnings) {
			out.warnings.push_back(x);
		}
		out.text = w.text;
		out.ok = true;
		return out;
	}
	out.error = "This item is not converted.";
	return out;
}

// Plain-text summary of a plan (before it is run): counts per kind and what is left out.
inline std::string summarize_plan(const ImportPlan &p_plan) {
	int copy = 0, mats = 0, scenes = 0, report = 0;
	for (const PlanItem &i : p_plan.items) {
		switch (i.action) {
			case PlanAction::COPY:
				copy++;
				break;
			case PlanAction::CONVERT_MATERIAL:
				mats++;
				break;
			case PlanAction::CONVERT_SCENE:
				scenes++;
				break;
			case PlanAction::REPORT_ONLY:
				report++;
				break;
		}
	}
	std::string s = std::to_string(copy) + " file(s) to copy, " + std::to_string(mats) + " material(s) and " + std::to_string(scenes) + " scene/prefab(s) to convert, " + std::to_string(report) + " listed but not imported";
	if (p_plan.meta_files) {
		s += " (" + std::to_string(p_plan.meta_files) + " .meta file(s) read for references)";
	}
	s += ".";
	return s;
}

} // namespace AssetBridge
