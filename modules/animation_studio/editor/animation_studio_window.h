/**************************************************************************/
/*  animation_studio_window.h                                             */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "animation_dopesheet.h"

#include "scene/gui/dialogs.h"

#include <vector>

class AnimationPlayer;
class Button;
class CheckButton;
class HSlider;
class Label;
class LineEdit;
class MenuButton;
class OptionButton;
class ScrollContainer;
class SpinBox;
class EditorUndoRedoManager;

// A stand-alone Animation window, opened from the "Animation" button in the title bar. Pick an
// AnimationPlayer from the open scene, pick or create an animation, then key nodes at the playhead
// and arrange keys on a dope sheet. Every edit is one undoable editor action.
class AnimationStudioWindow : public AcceptDialog {
	GDCLASS(AnimationStudioWindow, AcceptDialog);

	enum KeyWhat {
		KEY_POSITION,
		KEY_ROTATION,
		KEY_SCALE,
		KEY_TRANSFORM,
		KEY_VISIBLE,
		KEY_MODULATE,
		KEY_CUSTOM,
	};

	struct KeyData {
		int track = -1;
		double time = 0.0;
		Variant value;
		real_t transition = 1.0;
	};

	struct KeyRequest {
		Animation::TrackType type = Animation::TYPE_VALUE;
		NodePath path;
		Variant value;
	};

	struct ClipboardEntry {
		DopesheetCore::ClipItem rel;
		Variant value;
		real_t transition = 1.0;
	};

	struct PoseEntry {
		ObjectID node;
		int kind = 0; // 0 property, 1 position, 2 rotation, 3 scale
		Vector<StringName> property;
		Variant value;
	};

	OptionButton *player_picker = nullptr;
	Button *refresh_button = nullptr;
	OptionButton *anim_picker = nullptr;
	Button *new_anim_button = nullptr;
	SpinBox *length_spin = nullptr;
	SpinBox *fps_spin = nullptr;
	OptionButton *loop_picker = nullptr;
	Button *play_button = nullptr;
	Button *stop_button = nullptr;
	Label *time_label = nullptr;
	CheckButton *snap_check = nullptr;
	HSlider *zoom_slider = nullptr;
	Button *fit_button = nullptr;
	MenuButton *key_menu = nullptr;
	Button *key_track_button = nullptr;
	MenuButton *ease_menu = nullptr;
	MenuButton *interp_menu = nullptr;
	Button *copy_button = nullptr;
	Button *paste_button = nullptr;
	Button *delete_keys_button = nullptr;
	Button *delete_track_button = nullptr;
	ScrollContainer *scroll = nullptr;
	AnimationDopesheet *sheet = nullptr;
	Label *key_info = nullptr;
	SpinBox *key_time_spin = nullptr;
	LineEdit *key_value_edit = nullptr;
	Button *key_apply_button = nullptr;
	Label *status = nullptr;

	ConfirmationDialog *new_anim_dialog = nullptr;
	LineEdit *new_anim_name = nullptr;
	ConfirmationDialog *property_dialog = nullptr;
	LineEdit *property_name = nullptr;

	ObjectID player_id;
	Ref<Animation> anim;
	StringName anim_name;
	bool playing = false;
	bool updating_ui = false;
	std::vector<ClipboardEntry> clipboard;
	Vector<PoseEntry> pose;
	bool pose_captured = false;

	AnimationPlayer *_get_player() const;
	Node *_get_root() const;
	double _fps() const;
	void _refresh_players();
	void _collect_players(Node *p_node, Vector<Node *> &r_out) const;
	void _select_player(int p_index);
	void _refresh_animations(const StringName &p_prefer = StringName());
	void _select_animation(int p_index);
	void _open_new_animation();
	void _create_animation();
	void _on_new_anim_submitted(const String &p_text);

	void _capture_pose();
	void _restore_pose();
	void _preview_seek(double p_time);
	void _play_pause();
	void _stop();
	void _on_visibility_changed();

	bool _read_key(int p_track, double p_time, KeyData &r_key) const;
	void _op_insert(EditorUndoRedoManager *p_ur, bool p_do, const KeyData &p_key);
	void _op_remove(EditorUndoRedoManager *p_ur, bool p_do, int p_track, double p_time);
	EditorUndoRedoManager *_begin_action(const String &p_name);

	void _key_node(int p_what);
	void _key_active_track();
	void _apply_key_requests(const Vector<KeyRequest> &p_requests, const String &p_name);
	bool _make_property_request(Node *p_node, const NodePath &p_node_path, const String &p_property, KeyRequest &r_request, String &r_error) const;
	Node *_selected_scene_node() const;
	void _delete_keys();
	void _delete_track();
	void _copy_keys();
	void _paste_keys();
	void _duplicate_keys();
	void _set_ease(int p_preset);
	void _set_interpolation(int p_type);
	void _on_keys_dragged(double p_delta);
	void _apply_key_edit();

	void _on_action(const String &p_action);
	void _on_playhead_changed(double p_time);
	void _on_selection_changed();
	void _on_active_track_changed(int p_track);
	void _on_length_changed(double p_value);
	void _on_fps_changed(double p_value);
	void _on_loop_selected(int p_index);
	void _on_snap_toggled(bool p_on);
	void _on_zoom_slider(double p_value);
	void _on_zoom_from_sheet(double p_pps);
	void _on_fit();
	void _on_key_menu(int p_id);
	void _update_ui_state();
	void _update_key_inspector();
	void _update_status();
	void _update_time_label(double p_time);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	AnimationStudioWindow();
};
