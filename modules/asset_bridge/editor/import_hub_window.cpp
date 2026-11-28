/**************************************************************************/
/*  import_hub_window.cpp                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "import_hub_window.h"

#include "core/io/compression.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/tree.h"
#include "scene/scene_string_names.h"

using namespace AssetBridge;

String ImportHubWindow::_to_gd(const std::string &p_text) {
	return String::utf8(p_text.c_str(), (int)p_text.size());
}

std::string ImportHubWindow::_to_std(const String &p_text) {
	const CharString u = p_text.utf8();
	return std::string(u.get_data(), (size_t)u.length());
}

PlanOptions ImportHubWindow::_options() const {
	PlanOptions o;
	o.root = _to_std(root_edit->get_text().strip_edges());
	switch (axis_option->get_selected()) {
		case 1:
			o.axis = AxisMode::FLIP_Z;
			break;
		case 2:
			o.axis = AxisMode::NONE;
			break;
		default:
			o.axis = AxisMode::FLIP_X;
			break;
	}
	return o;
}

String ImportHubWindow::_target_path(const PlanItem &p_item) const {
	// The planner cleans the import folder and records the result in plan.root.
	const String root = _to_gd(plan.root);
	return String("res://") + (root.is_empty() ? String() : root + "/") + _to_gd(p_item.target);
}

void ImportHubWindow::_show_message(const String &p_text) {
	message_dialog->set_text(p_text);
	message_dialog->popup_centered();
}

void ImportHubWindow::_set_details(const String &p_text) {
	details->clear();
	details->add_text(p_text);
}

// ---------------------------------------------------------------------------------------------
// Reading sources

bool ImportHubWindow::_read_path_head(const String &p_disk_path, int64_t p_bytes, Vector<uint8_t> &r_data, int64_t &r_size) const {
	Ref<FileAccess> f = FileAccess::open(p_disk_path, FileAccess::READ);
	if (f.is_null()) {
		return false;
	}
	r_size = (int64_t)f->get_length();
	const int64_t n = MIN(p_bytes, r_size);
	r_data.resize(n);
	if (n > 0) {
		f->get_buffer(r_data.ptrw(), n);
	}
	return true;
}

bool ImportHubWindow::_read_source(const PlanItem &p_item, int64_t p_max_bytes, bool p_truncate, Vector<uint8_t> &r_data) const {
	const String rel = _to_gd(p_item.source);
	if (source_kind == SOURCE_PACKAGE) {
		const HashMap<String, int>::ConstIterator it = package_index.find(rel);
		if (!it) {
			return false;
		}
		const PackageAsset &a = package.assets[it->value];
		if (!a.has_data) {
			return false;
		}
		if (!p_truncate && (int64_t)a.data_size > p_max_bytes) {
			return false;
		}
		const int64_t n = MIN((int64_t)a.data_size, p_max_bytes);
		r_data.resize(n);
		if (n > 0) {
			memcpy(r_data.ptrw(), package.tar.data() + a.data_offset, (size_t)n);
		}
		return true;
	}
	const HashMap<String, String>::ConstIterator it = disk_paths.find(rel);
	if (!it) {
		return false;
	}
	int64_t size = 0;
	if (!_read_path_head(it->value, p_max_bytes, r_data, size)) {
		return false;
	}
	return p_truncate || size <= p_max_bytes;
}

// ---------------------------------------------------------------------------------------------
// Scanning

void ImportHubWindow::_list_dir(const String &p_root, const String &p_rel, std::vector<String> &r_files, bool &r_truncated) {
	if (r_truncated || p_rel.count("/") > 64) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_root.path_join(p_rel));
	if (da.is_null()) {
		return;
	}
	std::vector<String> subdirs;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (name != "." && name != "..") {
			if (da->current_is_dir()) {
				// Skip hidden folders, Unity's generated folders and links (which could loop).
				if (!name.begins_with(".") && name != "Library" && name != "Temp" && name != "Logs" && name != "obj" && name != "UserSettings" && name != "node_modules" && !da->is_link(name)) {
					subdirs.push_back(name);
				}
			} else {
				if ((int)r_files.size() >= MAX_SCAN_FILES) {
					r_truncated = true;
					break;
				}
				r_files.push_back(p_rel.is_empty() ? name : p_rel + "/" + name);
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
	for (const String &d : subdirs) {
		_list_dir(p_root, p_rel.is_empty() ? d : p_rel + "/" + d, r_files, r_truncated);
	}
}

bool ImportHubWindow::_scan_folder(const String &p_dir) {
	std::vector<String> files;
	bool truncated = false;
	_list_dir(p_dir, String(), files, truncated);
	if (truncated) {
		scan_warnings.push_back(vformat(TTR("The folder has more than %d files; only the first %d were scanned."), MAX_SCAN_FILES, MAX_SCAN_FILES));
	}

	// GUIDs come from the .meta file next to each asset.
	HashMap<String, String> guid_by_path;
	for (const String &rel : files) {
		if (!rel.ends_with(".meta")) {
			continue;
		}
		Vector<uint8_t> data;
		int64_t size = 0;
		if (!_read_path_head(p_dir.path_join(rel), 1024 * 1024, data, size) || data.is_empty()) {
			continue;
		}
		const std::string text((const char *)data.ptr(), (size_t)data.size());
		const std::string guid = parse_meta_guid(text);
		if (!guid.empty()) {
			guid_by_path[rel.substr(0, rel.length() - 5)] = _to_gd(guid);
		}
	}

	for (const String &rel : files) {
		const String disk = p_dir.path_join(rel);
		Vector<uint8_t> head;
		int64_t size = 0;
		if (!_read_path_head(disk, HEAD_BYTES, head, size)) {
			scan_warnings.push_back(vformat(TTR("Could not read \"%s\"."), rel));
			continue;
		}
		PlanInput in;
		in.path = _to_std(rel);
		in.probe.name = in.path;
		in.probe.size = (uint64_t)size;
		in.probe.head.assign(head.ptr(), head.ptr() + head.size());
		if (rel.get_extension().to_lower() == "pak" && size > HEAD_BYTES) {
			Ref<FileAccess> f = FileAccess::open(disk, FileAccess::READ);
			if (f.is_valid()) {
				const int64_t n = MIN(TAIL_BYTES, size);
				f->seek((uint64_t)(size - n));
				Vector<uint8_t> tail;
				tail.resize(n);
				f->get_buffer(tail.ptrw(), n);
				in.probe.tail.assign(tail.ptr(), tail.ptr() + tail.size());
			}
		}
		const HashMap<String, String>::ConstIterator g = guid_by_path.find(rel);
		if (g) {
			in.guid = _to_std(g->value);
		}
		disk_paths[rel] = disk;
		inputs.push_back(in);
	}
	source_kind = SOURCE_FOLDER;
	return true;
}

bool ImportHubWindow::_scan_single_file(const String &p_file) {
	Vector<uint8_t> head;
	int64_t size = 0;
	if (!_read_path_head(p_file, HEAD_BYTES, head, size)) {
		return false;
	}
	const String rel = p_file.get_file();
	PlanInput in;
	in.path = _to_std(rel);
	in.probe.name = in.path;
	in.probe.size = (uint64_t)size;
	in.probe.head.assign(head.ptr(), head.ptr() + head.size());
	Vector<uint8_t> meta;
	int64_t meta_size = 0;
	if (_read_path_head(p_file + ".meta", 1024 * 1024, meta, meta_size) && !meta.is_empty()) {
		in.guid = parse_meta_guid(std::string((const char *)meta.ptr(), (size_t)meta.size()));
	}
	disk_paths[rel] = p_file;
	inputs.push_back(in);
	source_kind = SOURCE_FOLDER;
	return true;
}

bool ImportHubWindow::_scan_package(const String &p_file) {
	Ref<FileAccess> f = FileAccess::open(p_file, FileAccess::READ);
	if (f.is_null()) {
		_show_message(vformat(TTR("Could not open \"%s\"."), p_file));
		return false;
	}
	const int64_t length = (int64_t)f->get_length();
	if (length > MAX_PACKAGE_FILE_BYTES) {
		_show_message(vformat(TTR("This package is larger than %d MB, which is the most that is read into memory at once."), (int)(MAX_PACKAGE_FILE_BYTES / (1024 * 1024))));
		return false;
	}
	Vector<uint8_t> raw;
	raw.resize(length);
	f->get_buffer(raw.ptrw(), length);
	f.unref();

	const std::vector<uint8_t> bytes(raw.ptr(), raw.ptr() + raw.size());
	raw.clear();
	const GunzipFn gunzip = [](const uint8_t *p_in, size_t p_size, uint64_t p_max_out, std::vector<uint8_t> &r_out, std::string &r_error) {
		Vector<uint8_t> out;
		// Returns zlib codes: 0 = OK, -5 = output larger than the limit.
		const int rc = Compression::decompress_dynamic(&out, (int64_t)p_max_out, p_in, (int64_t)p_size, Compression::MODE_GZIP);
		if (rc != 0) {
			r_error = rc == -5 ? "the content is larger than the allowed size" : "the data is not valid gzip";
			return false;
		}
		r_out.assign(out.ptr(), out.ptr() + out.size());
		return true;
	};
	package = read_unitypackage(bytes, gunzip);
	if (!package.error.empty()) {
		_show_message(_to_gd(package.error));
		package = PackageContents();
		return false;
	}
	for (const std::string &w : package.warnings) {
		scan_warnings.push_back(_to_gd(w));
	}
	for (size_t i = 0; i < package.assets.size(); i++) {
		const PackageAsset &a = package.assets[i];
		if (a.is_folder || !a.has_data) {
			continue;
		}
		PlanInput in;
		in.path = a.path;
		in.probe.name = a.path;
		in.probe.size = a.data_size;
		const uint8_t *d = package.data_of(a);
		in.probe.head.assign(d, d + MIN((size_t)HEAD_BYTES, a.data_size));
		if (a.data_size > (size_t)HEAD_BYTES) {
			const size_t n = MIN((size_t)TAIL_BYTES, a.data_size);
			in.probe.tail.assign(d + a.data_size - n, d + a.data_size);
		}
		in.guid = a.guid;
		package_index[_to_gd(a.path)] = (int)i;
		inputs.push_back(in);
	}
	source_kind = SOURCE_PACKAGE;
	return true;
}

void ImportHubWindow::_scan(const String &p_path) {
	source_kind = SOURCE_NONE;
	source_path = p_path;
	package = PackageContents();
	package_index.clear();
	disk_paths.clear();
	inputs.clear();
	plan = ImportPlan();
	unreal_notes.clear();
	item_log.clear();
	scan_warnings.clear();
	tree->clear();
	get_ok_button()->set_disabled(true);

	bool ok = false;
	if (DirAccess::dir_exists_absolute(p_path)) {
		ok = _scan_folder(p_path);
	} else if (FileAccess::exists(p_path)) {
		ok = p_path.get_extension().to_lower() == "unitypackage" ? _scan_package(p_path) : _scan_single_file(p_path);
	} else {
		_show_message(vformat(TTR("\"%s\" does not exist."), p_path));
	}
	source_edit->set_text(p_path);
	if (!ok) {
		summary_label->set_text(TTR("Nothing scanned."));
		return;
	}

	// Look inside Unreal packages (header only) so the list can say what they contain.
	int inspected = 0;
	_rebuild_plan();
	for (const PlanItem &item : plan.items) {
		if ((item.format.id != FormatId::UNREAL_PACKAGE && item.format.id != FormatId::UNREAL_MAP) || inspected >= 200) {
			continue;
		}
		inspected++;
		Vector<uint8_t> head;
		if (_read_source(item, UNREAL_HEADER_BYTES, true, head) && !head.is_empty()) {
			unreal_notes[_to_gd(item.source)] = _to_gd(describe_unreal(inspect_unreal_package(head.ptr(), (size_t)head.size())));
		}
	}
	_rebuild_plan();
	_refresh_tree();
}

void ImportHubWindow::_rebuild_plan() {
	plan = build_plan(inputs, _options());
	for (PlanItem &item : plan.items) {
		if (item.action != PlanAction::REPORT_ONLY) {
			continue;
		}
		const HashMap<String, String>::ConstIterator n = unreal_notes.find(_to_gd(item.source));
		if (n) {
			item.note = _to_std(n->value);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Display

String ImportHubWindow::_describe_item(const PlanItem &p_item) const {
	String s = _to_gd(p_item.source) + "\n";
	s += vformat(TTR("Kind: %s (%s)"), _to_gd(p_item.format.display_name), _to_gd(support_level_name(p_item.format.support))) + "\n";
	switch (p_item.action) {
		case PlanAction::COPY:
			s += vformat(TTR("Will be copied to %s"), _target_path(p_item)) + "\n";
			break;
		case PlanAction::CONVERT_MATERIAL:
		case PlanAction::CONVERT_SCENE:
			s += vformat(TTR("Will be converted and saved as %s"), _target_path(p_item)) + "\n";
			break;
		case PlanAction::REPORT_ONLY:
			s += TTR("Not imported; listed in the report only.") + "\n";
			break;
	}
	s += "\n" + _to_gd(p_item.format.advice) + "\n";
	if (!p_item.note.empty()) {
		s += "\n" + _to_gd(p_item.note) + "\n";
	}
	const HashMap<String, String>::ConstIterator log = item_log.find(_to_gd(p_item.source));
	if (log) {
		s += "\n" + TTR("Last import:") + "\n" + log->value;
	}
	return s;
}

void ImportHubWindow::_refresh_tree() {
	tree->clear();
	TreeItem *root = tree->create_item();
	const Color ok_color = get_theme_color(SNAME("success_color"), SNAME("Editor"));
	const Color warn_color = get_theme_color(SNAME("warning_color"), SNAME("Editor"));
	const Color err_color = get_theme_color(SNAME("error_color"), SNAME("Editor"));
	bool any_work = false;
	for (size_t i = 0; i < plan.items.size(); i++) {
		const PlanItem &p = plan.items[i];
		TreeItem *it = tree->create_item(root);
		it->set_text(0, _to_gd(p.source));
		it->set_text(1, _to_gd(p.format.display_name));
		it->set_text(2, _to_gd(support_level_name(p.format.support)));
		String action;
		switch (p.action) {
			case PlanAction::COPY:
				action = TTR("Copy");
				break;
			case PlanAction::CONVERT_MATERIAL:
				action = TTR("Convert to .tres");
				break;
			case PlanAction::CONVERT_SCENE:
				action = TTR("Convert to .tscn");
				break;
			case PlanAction::REPORT_ONLY:
				action = TTR("Listed only");
				break;
		}
		it->set_text(3, action);
		it->set_metadata(0, (int)i);
		Color c = ok_color;
		switch (p.format.support) {
			case SupportLevel::NATIVE:
			case SupportLevel::CONVERTIBLE:
				c = ok_color;
				break;
			case SupportLevel::NEEDS_TOOL:
				c = warn_color;
				break;
			case SupportLevel::INSPECT_ONLY:
			case SupportLevel::UNSUPPORTED:
				c = err_color;
				break;
		}
		it->set_custom_color(2, c);
		any_work = any_work || p.action != PlanAction::REPORT_ONLY;
	}
	String summary = _to_gd(summarize_plan(plan));
	const int warning_count = (int)(plan.warnings.size() + scan_warnings.size());
	if (warning_count > 0) {
		summary += " " + vformat(TTR("%d warning(s) - select nothing and read the details."), warning_count);
	}
	summary_label->set_text(summary);
	get_ok_button()->set_disabled(!any_work);

	String info;
	for (const String &w : scan_warnings) {
		info += w + "\n";
	}
	for (const std::string &w : plan.warnings) {
		info += _to_gd(w) + "\n";
	}
	_set_details(info.is_empty() ? TTR("Select a file to see what will happen to it.") : info);
}

void ImportHubWindow::_on_item_selected() {
	TreeItem *it = tree->get_selected();
	if (!it) {
		return;
	}
	const int index = it->get_metadata(0);
	if (index >= 0 && index < (int)plan.items.size()) {
		_set_details(_describe_item(plan.items[index]));
	}
}

void ImportHubWindow::_on_options_changed() {
	if (source_kind == SOURCE_NONE) {
		return;
	}
	_rebuild_plan();
	_refresh_tree();
}

// ---------------------------------------------------------------------------------------------
// Importing

void ImportHubWindow::_on_import() {
	if (plan.items.empty()) {
		return;
	}
	_rebuild_plan();
	const PlanOptions opt = _options();
	const bool overwrite = overwrite_check->is_pressed();
	item_log.clear();

	int written = 0, skipped = 0, failed = 0, converted_with_warnings = 0;
	String report = "# Import report\n\nSource: " + source_path + "\n\n";
	bool cancelled = false;
	{
		EditorProgress ep("voxel_asset_import", TTR("Importing assets"), (int)plan.items.size(), true);
		for (size_t i = 0; i < plan.items.size(); i++) {
			const PlanItem &item = plan.items[i];
			if (ep.step(_to_gd(item.source), (int)i)) {
				cancelled = true;
				break;
			}
			if (item.action == PlanAction::REPORT_ONLY) {
				continue;
			}
			const String rel = _to_gd(item.source);
			const String target = _target_path(item);
			if (!target.begins_with("res://") || target.contains("..")) {
				failed++;
				item_log[rel] = TTR("Refused: the target path is not inside the project.") + "\n";
				report += "- FAILED " + rel + ": target path refused\n";
				continue;
			}
			if (!overwrite && FileAccess::exists(target)) {
				skipped++;
				item_log[rel] = TTR("Skipped: the file already exists (tick \"Overwrite existing files\" to replace it).") + "\n";
				report += "- SKIPPED " + rel + ": " + target + " already exists\n";
				continue;
			}
			Vector<uint8_t> data;
			const int64_t limit = item.action == PlanAction::COPY ? MAX_PACKAGE_FILE_BYTES : MAX_TEXT_BYTES;
			if (!_read_source(item, limit, false, data)) {
				failed++;
				item_log[rel] = TTR("Could not read the source file (missing or too large).") + "\n";
				report += "- FAILED " + rel + ": could not read the source\n";
				continue;
			}
			DirAccess::make_dir_recursive_absolute(target.get_base_dir());
			Vector<uint8_t> out_bytes;
			String log;
			if (item.action == PlanAction::COPY) {
				out_bytes = data;
			} else {
				const std::string text((const char *)data.ptr(), (size_t)data.size());
				const ConvertOutput co = convert_item(item, text, plan.assets, opt);
				if (!co.ok) {
					failed++;
					item_log[rel] = TTR("Conversion failed: ") + _to_gd(co.error) + "\n";
					report += "- FAILED " + rel + ": " + _to_gd(co.error) + "\n";
					continue;
				}
				out_bytes.resize((int64_t)co.text.size());
				if (!co.text.empty()) {
					memcpy(out_bytes.ptrw(), co.text.data(), co.text.size());
				}
				for (const std::string &w : co.warnings) {
					log += "- " + _to_gd(w) + "\n";
				}
			}
			Error err = OK;
			Ref<FileAccess> f = FileAccess::open(target, FileAccess::WRITE, &err);
			if (f.is_null()) {
				failed++;
				item_log[rel] = vformat(TTR("Could not write %s."), target) + "\n";
				report += "- FAILED " + rel + ": could not write " + target + "\n";
				continue;
			}
			if (!out_bytes.is_empty()) {
				f->store_buffer(out_bytes.ptr(), out_bytes.size());
			}
			f.unref();
			written++;
			if (log.is_empty()) {
				item_log[rel] = TTR("Written to ") + target + "\n";
				report += "- OK " + rel + " -> " + target + "\n";
			} else {
				converted_with_warnings++;
				item_log[rel] = TTR("Written to ") + target + "\n" + TTR("Notes:") + "\n" + log;
				report += "- OK (with notes) " + rel + " -> " + target + "\n" + log;
			}
		}
	}

	report += "\n## Not imported\n\n";
	int listed = 0;
	for (const PlanItem &item : plan.items) {
		if (item.action == PlanAction::REPORT_ONLY) {
			listed++;
			report += "- " + _to_gd(item.source) + " (" + _to_gd(item.format.display_name) + "): " + _to_gd(item.note.empty() ? item.format.advice : item.note) + "\n";
		}
	}
	if (listed == 0) {
		report += "(nothing)\n";
	}
	if (!plan.warnings.empty() || !scan_warnings.empty()) {
		report += "\n## Warnings\n\n";
		for (const String &w : scan_warnings) {
			report += "- " + w + "\n";
		}
		for (const std::string &w : plan.warnings) {
			report += "- " + _to_gd(w) + "\n";
		}
	}
	report += "\nGenerated scenes and materials have not been checked in a running engine by the tool that made them; open them and look.\n";

	const String root = _to_gd(opt.root);
	const String report_path = String("res://") + (root.is_empty() ? String() : root + "/") + "IMPORT_REPORT.md";
	DirAccess::make_dir_recursive_absolute(report_path.get_base_dir());
	{
		Ref<FileAccess> rf = FileAccess::open(report_path, FileAccess::WRITE);
		if (rf.is_valid()) {
			rf->store_string(report);
		}
	}
	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->scan();
	}

	String summary = vformat(TTR("%d written (%d with notes), %d skipped, %d failed."), written, converted_with_warnings, skipped, failed);
	if (cancelled) {
		summary += " " + TTR("Cancelled.");
	}
	summary_label->set_text(summary + " " + vformat(TTR("Report: %s"), report_path));
	_set_details(report);
}

// ---------------------------------------------------------------------------------------------
// File dialog

void ImportHubWindow::_pick_folder() {
	pick_mode = PICK_FOLDER;
	file_dialog->clear_filters();
	file_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	file_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_DIR);
	file_dialog->set_title(TTR("Choose a Unity project folder (or any folder of assets)"));
	file_dialog->popup_file_dialog();
}

void ImportHubWindow::_pick_file() {
	pick_mode = PICK_FILE;
	file_dialog->clear_filters();
	file_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	file_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
	file_dialog->set_title(TTR("Choose a .unitypackage or a single asset file"));
	file_dialog->add_filter("*.unitypackage", TTR("Unity package"));
	file_dialog->add_filter("*.prefab,*.unity,*.mat,*.uasset,*.umap,*.fbx,*.glb,*.gltf,*.obj,*.dae,*.stl,*.ply,*.vox,*.blend", TTR("Assets"));
	file_dialog->add_filter("*", TTR("All files"));
	file_dialog->popup_file_dialog();
}

void ImportHubWindow::_on_path_selected(const String &p_path) {
	_scan(p_path);
}

// ---------------------------------------------------------------------------------------------

void ImportHubWindow::_bind_methods() {
}

ImportHubWindow::ImportHubWindow() {
	set_title(TTR("Import Assets"));
	set_exclusive(false); // the editor stays usable while this is open
	set_ok_button_text(TTR("Import"));
	set_hide_on_ok(false);
	add_cancel_button(TTR("Close"));
	get_ok_button()->set_disabled(true);
	connect(SceneStringName(confirmed), callable_mp(this, &ImportHubWindow::_on_import));

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	Label *intro = memnew(Label);
	intro->set_text(TTR("Bring in assets from other engines. Unity prefabs, scenes and materials are converted; glTF, FBX, OBJ, DAE, STL, PLY and MagicaVoxel files are copied; Unreal .uasset/.umap files are only inspected."));
	intro->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	// A wrapping label with no minimum width makes the dialog compute its minimum height as if the text were one
	// word wide (the first headless run measured a 761 x 5038 window). A minimum width keeps the height sane.
	intro->set_custom_minimum_size(Size2(480 * EDSCALE, 0));
	vb->add_child(intro);

	HBoxContainer *source_row = memnew(HBoxContainer);
	vb->add_child(source_row);
	Label *source_label = memnew(Label);
	source_label->set_text(TTR("Source:"));
	source_row->add_child(source_label);
	source_edit = memnew(LineEdit);
	source_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	source_edit->set_editable(false);
	source_edit->set_placeholder(TTR("Choose a folder, a .unitypackage or a file"));
	source_row->add_child(source_edit);
	Button *folder_button = memnew(Button);
	folder_button->set_text(TTR("Folder..."));
	folder_button->connect(SceneStringName(pressed), callable_mp(this, &ImportHubWindow::_pick_folder));
	source_row->add_child(folder_button);
	Button *file_button = memnew(Button);
	file_button->set_text(TTR("File..."));
	file_button->connect(SceneStringName(pressed), callable_mp(this, &ImportHubWindow::_pick_file));
	source_row->add_child(file_button);

	HBoxContainer *options_row = memnew(HBoxContainer);
	vb->add_child(options_row);
	Label *root_label = memnew(Label);
	root_label->set_text(TTR("Import into:"));
	options_row->add_child(root_label);
	root_edit = memnew(LineEdit);
	root_edit->set_text("imported");
	root_edit->set_custom_minimum_size(Size2(160 * EDSCALE, 0));
	root_edit->set_tooltip_text(TTR("A folder inside the project. Leave empty to import into the project root."));
	root_edit->connect("text_changed", callable_mp(this, &ImportHubWindow::_on_options_changed).unbind(1));
	options_row->add_child(root_edit);
	Label *axis_label = memnew(Label);
	axis_label->set_text(TTR("  Unity axes:"));
	options_row->add_child(axis_label);
	axis_option = memnew(OptionButton);
	axis_option->add_item(TTR("Mirror X (default)"));
	axis_option->add_item(TTR("Mirror Z"));
	axis_option->add_item(TTR("Keep numbers"));
	axis_option->set_tooltip_text(TTR("Unity is left-handed, the engine right-handed, so one axis is mirrored. If imported scenes look mirrored or rotated against their models, try another option."));
	axis_option->connect("item_selected", callable_mp(this, &ImportHubWindow::_on_options_changed).unbind(1));
	options_row->add_child(axis_option);
	overwrite_check = memnew(CheckBox);
	overwrite_check->set_text(TTR("Overwrite existing files"));
	options_row->add_child(overwrite_check);

	summary_label = memnew(Label);
	summary_label->set_text(TTR("Nothing scanned yet."));
	summary_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	summary_label->set_custom_minimum_size(Size2(480 * EDSCALE, 0));
	vb->add_child(summary_label);

	tree = memnew(Tree);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->set_custom_minimum_size(Size2(0, 220 * EDSCALE));
	tree->set_columns(4);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTR("File"));
	tree->set_column_title(1, TTR("Kind"));
	tree->set_column_title(2, TTR("Support"));
	tree->set_column_title(3, TTR("What happens"));
	tree->set_column_expand(0, true);
	tree->set_column_expand_ratio(0, 5);
	tree->set_column_expand(1, true);
	tree->set_column_expand_ratio(1, 2);
	tree->set_column_expand(2, false);
	tree->set_column_custom_minimum_width(2, (int)(110 * EDSCALE));
	tree->set_column_expand(3, false);
	tree->set_column_custom_minimum_width(3, (int)(130 * EDSCALE));
	tree->set_hide_root(true);
	tree->connect("item_selected", callable_mp(this, &ImportHubWindow::_on_item_selected));
	vb->add_child(tree);

	details = memnew(RichTextLabel);
	details->set_custom_minimum_size(Size2(0, 150 * EDSCALE));
	details->set_selection_enabled(true);
	details->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(details);
	_set_details(TTR("Choose a source to begin."));

	file_dialog = memnew(EditorFileDialog);
	file_dialog->connect("file_selected", callable_mp(this, &ImportHubWindow::_on_path_selected));
	file_dialog->connect("dir_selected", callable_mp(this, &ImportHubWindow::_on_path_selected));
	add_child(file_dialog);

	message_dialog = memnew(AcceptDialog);
	message_dialog->set_title(TTR("Import Assets"));
	add_child(message_dialog);
}
