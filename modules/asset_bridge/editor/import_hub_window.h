/**************************************************************************/
/*  import_hub_window.h                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "../import_plan.h"

#include "core/templates/hash_map.h"
#include "scene/gui/dialogs.h"

class Button;
class CheckBox;
class EditorFileDialog;
class Label;
class LineEdit;
class OptionButton;
class RichTextLabel;
class Tree;

// A separate, non-modal window (opened from the title bar) that imports assets made for other
// engines: scans a folder, a .unitypackage or a single file, shows what will happen to every file,
// then writes the result into the project. Decisions and conversions live in the engine-free
// headers (import_plan.h and friends); this class does the file access and the UI.
class ImportHubWindow : public AcceptDialog {
	GDCLASS(ImportHubWindow, AcceptDialog);

	enum SourceKind {
		SOURCE_NONE,
		SOURCE_FOLDER,
		SOURCE_PACKAGE,
	};

	enum PickMode {
		PICK_FOLDER,
		PICK_FILE,
	};

	static const int MAX_SCAN_FILES = 40000;
	static const int64_t MAX_PACKAGE_FILE_BYTES = 1024LL * 1024 * 1024;
	static const int64_t MAX_TEXT_BYTES = 128LL * 1024 * 1024;
	static const int64_t HEAD_BYTES = 2048;
	static const int64_t TAIL_BYTES = 4096;
	static const int64_t UNREAL_HEADER_BYTES = 8LL * 1024 * 1024;

	LineEdit *source_edit = nullptr;
	LineEdit *root_edit = nullptr;
	OptionButton *axis_option = nullptr;
	CheckBox *overwrite_check = nullptr;
	Label *summary_label = nullptr;
	Tree *tree = nullptr;
	RichTextLabel *details = nullptr;
	EditorFileDialog *file_dialog = nullptr;
	AcceptDialog *message_dialog = nullptr;
	PickMode pick_mode = PICK_FOLDER;

	// What was scanned.
	SourceKind source_kind = SOURCE_NONE;
	String source_path;
	AssetBridge::PackageContents package;
	HashMap<String, int> package_index; // relative path -> index in package.assets
	HashMap<String, String> disk_paths; // relative path -> absolute path on disk
	std::vector<AssetBridge::PlanInput> inputs;
	AssetBridge::ImportPlan plan;
	HashMap<String, String> unreal_notes; // relative path -> text from the Unreal inspector
	HashMap<String, String> item_log; // relative path -> what happened during the import
	std::vector<String> scan_warnings;

	void _pick_folder();
	void _pick_file();
	void _on_path_selected(const String &p_path);
	void _scan(const String &p_path);
	bool _scan_folder(const String &p_dir);
	bool _scan_package(const String &p_file);
	void _list_dir(const String &p_root, const String &p_rel, std::vector<String> &r_files, bool &r_truncated);
	void _rebuild_plan();
	void _refresh_tree();
	void _on_item_selected();
	void _on_options_changed();
	void _on_import();
	void _show_message(const String &p_text);
	void _set_details(const String &p_text);

	bool _scan_single_file(const String &p_file);
	// Reads a source file (from disk or from the package). With p_truncate only the first p_max_bytes are
	// returned; without it a larger file is refused.
	bool _read_source(const AssetBridge::PlanItem &p_item, int64_t p_max_bytes, bool p_truncate, Vector<uint8_t> &r_data) const;
	bool _read_path_head(const String &p_disk_path, int64_t p_bytes, Vector<uint8_t> &r_data, int64_t &r_size) const;
	String _target_path(const AssetBridge::PlanItem &p_item) const;
	AssetBridge::PlanOptions _options() const;
	String _describe_item(const AssetBridge::PlanItem &p_item) const;

	static String _to_gd(const std::string &p_text);
	static std::string _to_std(const String &p_text);

protected:
	static void _bind_methods();

public:
	ImportHubWindow();
};
