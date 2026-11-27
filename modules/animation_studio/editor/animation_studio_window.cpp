/**************************************************************************/
/*  animation_studio_window.cpp                                           */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "animation_studio_window.h"

#include "core/object/callable_mp.h"
#include "core/variant/variant_utility.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/3d/node_3d.h"
#include "scene/animation/animation_player.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_button.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/option_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/separator.h"
#include "scene/gui/slider.h"
#include "scene/gui/spin_box.h"
#include "scene/resources/animation_library.h"
#include "scene/scene_string_names.h"

using namespace DopesheetCore;

// ---------------------------------------------------------------------------------------------
// Lookups
// ---------------------------------------------------------------------------------------------

AnimationPlayer *AnimationStudioWindow::_get_player() const {
	return Object::cast_to<AnimationPlayer>(ObjectDB::get_instance(player_id));
}

Node *AnimationStudioWindow::_get_root() const {
	AnimationPlayer *p = _get_player();
	return p ? p->get_node_or_null(p->get_root_node()) : nullptr;
}

double AnimationStudioWindow::_fps() const {
	return fps_spin ? fps_spin->get_value() : 30.0;
}

Node *AnimationStudioWindow::_selected_scene_node() const {
	const TypedArray<Node> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_nodes();
	return selected.is_empty() ? nullptr : Object::cast_to<Node>(selected[0]);
}

// ---------------------------------------------------------------------------------------------
// Players and animations
// ---------------------------------------------------------------------------------------------

void AnimationStudioWindow::_collect_players(Node *p_node, Vector<Node *> &r_out) const {
	if (Object::cast_to<AnimationPlayer>(p_node)) {
		r_out.push_back(p_node);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_players(p_node->get_child(i), r_out);
	}
}

void AnimationStudioWindow::_refresh_players() {
	const ObjectID previous = player_id;
	updating_ui = true;
	player_picker->clear();
	Node *scene_root = EditorNode::get_singleton()->get_edited_scene();
	Vector<Node *> found;
	if (scene_root) {
		_collect_players(scene_root, found);
	}
	int select = found.is_empty() ? -1 : 0;
	for (int i = 0; i < found.size(); i++) {
		const String path = found[i] == scene_root ? String(found[i]->get_name()) : String(scene_root->get_path_to(found[i]));
		player_picker->add_item(path);
		player_picker->set_item_metadata(i, found[i]->get_instance_id());
		if (found[i]->get_instance_id() == previous) {
			select = i;
		}
	}
	updating_ui = false;
	if (select >= 0) {
		player_picker->select(select);
	}
	_select_player(select);
}

void AnimationStudioWindow::_select_player(int p_index) {
	if (updating_ui) {
		return;
	}
	_stop();
	if (p_index < 0 || p_index >= player_picker->get_item_count()) {
		player_id = ObjectID();
	} else {
		player_id = ObjectID((uint64_t)player_picker->get_item_metadata(p_index));
	}
	_refresh_animations();
}

void AnimationStudioWindow::_refresh_animations(const StringName &p_prefer) {
	AnimationPlayer *p = _get_player();
	const StringName keep = p_prefer != StringName() ? p_prefer : anim_name;
	updating_ui = true;
	anim_picker->clear();
	int select = -1;
	if (p) {
		LocalVector<StringName> names;
		p->get_animation_list(&names);
		for (uint32_t i = 0; i < names.size(); i++) {
			anim_picker->add_item(String(names[i]));
			anim_picker->set_item_metadata(i, names[i]);
			if (names[i] == keep || (select < 0 && String(names[i]) != "RESET")) {
				select = (int)i;
			}
		}
		if (select < 0 && names.size() > 0) {
			select = 0;
		}
	}
	updating_ui = false;
	if (select >= 0) {
		anim_picker->select(select);
	}
	_select_animation(select);
}

void AnimationStudioWindow::_select_animation(int p_index) {
	if (updating_ui) {
		return;
	}
	_stop();
	AnimationPlayer *p = _get_player();
	anim = Ref<Animation>();
	anim_name = StringName();
	if (p && p_index >= 0 && p_index < anim_picker->get_item_count()) {
		anim_name = anim_picker->get_item_metadata(p_index);
		anim = p->get_animation(anim_name);
		p->set_assigned_animation(anim_name);
	}
	sheet->set_animation(anim);
	updating_ui = true;
	if (anim.is_valid()) {
		length_spin->set_value_no_signal(anim->get_length());
		const double step = anim->get_step();
		const double fps = step > 0.0 ? Math::round(1.0 / step) : 30.0;
		fps_spin->set_value_no_signal(CLAMP(fps, 1.0, 240.0));
		loop_picker->select((int)anim->get_loop_mode());
	}
	updating_ui = false;
	sheet->set_fps(_fps());
	sheet->set_playhead(0.0);
	_update_time_label(0.0);
	_update_ui_state();
	_update_key_inspector();
	_update_status();
}

void AnimationStudioWindow::_open_new_animation() {
	if (!_get_player()) {
		status->set_text(TTR("Pick an AnimationPlayer first. Add one to your scene if there is none."));
		return;
	}
	new_anim_name->set_text("new_animation");
	new_anim_dialog->popup_centered(Size2i(360, 0));
	new_anim_name->grab_focus();
	new_anim_name->select_all();
}

void AnimationStudioWindow::_on_new_anim_submitted(const String &) {
	new_anim_dialog->hide();
	_create_animation();
}

void AnimationStudioWindow::_create_animation() {
	AnimationPlayer *p = _get_player();
	ERR_FAIL_NULL(p);
	String name = new_anim_name->get_text().strip_edges();
	for (const char *bad : { "/", ":", ",", "[", "]" }) {
		name = name.replace(bad, "_");
	}
	if (name.is_empty()) {
		status->set_text(TTR("Give the animation a name."));
		return;
	}
	Ref<AnimationLibrary> lib = p->get_animation_library(StringName());
	if (lib.is_valid() && lib->has_animation(name)) {
		status->set_text(vformat(TTR("An animation named \"%s\" already exists."), name));
		return;
	}
	Ref<Animation> created;
	created.instantiate();
	created->set_length(2.0);
	created->set_step(1.0 / 30.0);

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Create Animation"), UndoRedo::MERGE_DISABLE, p);
	if (lib.is_null()) {
		lib.instantiate();
		ur->add_do_method(p, "add_animation_library", StringName(), lib);
		ur->add_undo_method(p, "remove_animation_library", StringName());
	}
	ur->add_do_method(lib.ptr(), "add_animation", StringName(name), created);
	ur->add_undo_method(lib.ptr(), "remove_animation", StringName(name));
	ur->commit_action();
	_refresh_animations(StringName(name));
}

// ---------------------------------------------------------------------------------------------
// Preview, pose safety and transport
// ---------------------------------------------------------------------------------------------

// Remembers the current values of everything the animation drives, so Stop and closing the window
// can put the scene back. Without this a previewed pose would be saved into the scene.
void AnimationStudioWindow::_capture_pose() {
	pose.clear();
	Node *root = _get_root();
	if (!root || anim.is_null()) {
		return;
	}
	for (int t = 0; t < anim->get_track_count(); t++) {
		const NodePath path = anim->track_get_path(t);
		Node *n = root->get_node_or_null(NodePath(String(path.get_concatenated_names())));
		if (!n) {
			continue;
		}
		PoseEntry e;
		e.node = n->get_instance_id();
		switch (anim->track_get_type(t)) {
			case Animation::TYPE_POSITION_3D:
			case Animation::TYPE_ROTATION_3D:
			case Animation::TYPE_SCALE_3D: {
				Node3D *n3 = Object::cast_to<Node3D>(n);
				if (!n3 || path.get_subname_count() > 0) {
					continue; // bone tracks (Skeleton3D:bone) are not captured
				}
				const Animation::TrackType type = anim->track_get_type(t);
				e.kind = type == Animation::TYPE_POSITION_3D ? 1 : (type == Animation::TYPE_ROTATION_3D ? 2 : 3);
				e.value = type == Animation::TYPE_POSITION_3D ? Variant(n3->get_position()) : (type == Animation::TYPE_ROTATION_3D ? Variant(n3->get_quaternion()) : Variant(n3->get_scale()));
			} break;
			case Animation::TYPE_VALUE: {
				e.kind = 0;
				e.property = path.get_subnames();
				if (e.property.is_empty()) {
					continue;
				}
				bool valid = false;
				e.value = n->get_indexed(e.property, &valid);
				if (!valid) {
					continue;
				}
			} break;
			default:
				continue;
		}
		pose.push_back(e);
	}
	pose_captured = true;
}

void AnimationStudioWindow::_restore_pose() {
	if (!pose_captured) {
		return;
	}
	for (const PoseEntry &e : pose) {
		Object *o = ObjectDB::get_instance(e.node);
		if (!o) {
			continue;
		}
		if (e.kind == 0) {
			o->set_indexed(e.property, e.value);
			continue;
		}
		Node3D *n3 = Object::cast_to<Node3D>(o);
		if (!n3) {
			continue;
		}
		if (e.kind == 1) {
			n3->set_position(e.value);
		} else if (e.kind == 2) {
			n3->set_quaternion(e.value);
		} else {
			n3->set_scale(e.value);
		}
	}
	pose.clear();
	pose_captured = false;
}

void AnimationStudioWindow::_preview_seek(double p_time) {
	AnimationPlayer *p = _get_player();
	if (!p || anim.is_null()) {
		return;
	}
	if (playing) {
		p->pause();
		playing = false;
		play_button->set_text(TTR("Play"));
	}
	if (!pose_captured) {
		_capture_pose();
	}
	p->set_assigned_animation(anim_name);
	p->seek(p_time, true);
}

void AnimationStudioWindow::_play_pause() {
	AnimationPlayer *p = _get_player();
	if (!p || anim.is_null()) {
		return;
	}
	if (playing) {
		p->pause();
		playing = false;
		play_button->set_text(TTR("Play"));
		return;
	}
	if (!pose_captured) {
		_capture_pose();
	}
	double from = sheet->get_playhead();
	if (from >= anim->get_length() - 0.001) {
		from = 0.0;
	}
	p->set_assigned_animation(anim_name);
	p->play(anim_name);
	p->seek(from, true);
	playing = true;
	play_button->set_text(TTR("Pause"));
}

void AnimationStudioWindow::_stop() {
	AnimationPlayer *p = _get_player();
	if (p) {
		p->stop();
		if (anim_name != StringName()) {
			p->set_assigned_animation(anim_name);
		}
	}
	playing = false;
	if (play_button) {
		play_button->set_text(TTR("Play"));
	}
	_restore_pose();
	if (sheet) {
		sheet->set_playhead(0.0);
		_update_time_label(0.0);
	}
}

void AnimationStudioWindow::_on_visibility_changed() {
	if (is_visible()) {
		set_process(true);
		_refresh_players();
	} else {
		set_process(false);
		_stop();
	}
}

// ---------------------------------------------------------------------------------------------
// Undo helpers
// ---------------------------------------------------------------------------------------------

EditorUndoRedoManager *AnimationStudioWindow::_begin_action(const String &p_name) {
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	Object *context = _get_player();
	if (!context) {
		context = anim.ptr();
	}
	ur->create_action(p_name, UndoRedo::MERGE_DISABLE, context);
	return ur;
}

bool AnimationStudioWindow::_read_key(int p_track, double p_time, KeyData &r_key) const {
	if (anim.is_null() || p_track < 0 || p_track >= anim->get_track_count()) {
		return false;
	}
	const int idx = anim->track_find_key(p_track, p_time, Animation::FIND_MODE_EXACT);
	if (idx < 0) {
		return false;
	}
	r_key.track = p_track;
	r_key.time = anim->track_get_key_time(p_track, idx);
	r_key.value = anim->track_get_key_value(p_track, idx);
	r_key.transition = anim->track_get_key_transition(p_track, idx);
	return true;
}

void AnimationStudioWindow::_op_insert(EditorUndoRedoManager *p_ur, bool p_do, const KeyData &p_key) {
	if (p_do) {
		p_ur->add_do_method(anim.ptr(), "track_insert_key", p_key.track, p_key.time, p_key.value, p_key.transition);
	} else {
		p_ur->add_undo_method(anim.ptr(), "track_insert_key", p_key.track, p_key.time, p_key.value, p_key.transition);
	}
}

void AnimationStudioWindow::_op_remove(EditorUndoRedoManager *p_ur, bool p_do, int p_track, double p_time) {
	if (p_do) {
		p_ur->add_do_method(anim.ptr(), "track_remove_key_at_time", p_track, p_time);
	} else {
		p_ur->add_undo_method(anim.ptr(), "track_remove_key_at_time", p_track, p_time);
	}
}

// ---------------------------------------------------------------------------------------------
// Keying
// ---------------------------------------------------------------------------------------------

bool AnimationStudioWindow::_make_property_request(Node *p_node, const NodePath &p_node_path, const String &p_property, KeyRequest &r_request, String &r_error) const {
	const String prop = p_property.strip_edges();
	if (prop.is_empty()) {
		r_error = TTR("Type a property name, for example position or modulate:a.");
		return false;
	}
	const Vector<StringName> names = NodePath(String(":") + prop).get_subnames();
	bool valid = false;
	const Variant value = p_node->get_indexed(names, &valid);
	if (!valid) {
		r_error = vformat(TTR("%s has no property \"%s\"."), p_node->get_name(), prop);
		return false;
	}
	r_request.type = Animation::TYPE_VALUE;
	r_request.path = NodePath(String(p_node_path) + ":" + prop);
	r_request.value = value;
	return true;
}

void AnimationStudioWindow::_key_node(int p_what) {
	if (anim.is_null() || !_get_root()) {
		status->set_text(TTR("Pick an AnimationPlayer and an animation first."));
		return;
	}
	Node *root = _get_root();
	Node *n = _selected_scene_node();
	if (!n || (n != root && !root->is_ancestor_of(n))) {
		status->set_text(TTR("Select a node in the Scene tree first. It must be inside the AnimationPlayer's root node."));
		return;
	}
	const NodePath np = n == root ? NodePath(".") : root->get_path_to(n);
	Node3D *n3 = Object::cast_to<Node3D>(n);
	Vector<KeyRequest> reqs;
	String error;

	const auto add_transform_part = [&](Animation::TrackType p_type, const char *p_property) {
		KeyRequest r;
		if (n3) {
			r.type = p_type;
			r.path = np;
			r.value = p_type == Animation::TYPE_POSITION_3D ? Variant(n3->get_position()) : (p_type == Animation::TYPE_ROTATION_3D ? Variant(n3->get_quaternion()) : Variant(n3->get_scale()));
			reqs.push_back(r);
		} else if (_make_property_request(n, np, p_property, r, error)) {
			reqs.push_back(r);
		}
	};

	switch (p_what) {
		case KEY_POSITION:
			add_transform_part(Animation::TYPE_POSITION_3D, "position");
			break;
		case KEY_ROTATION:
			add_transform_part(Animation::TYPE_ROTATION_3D, "rotation");
			break;
		case KEY_SCALE:
			add_transform_part(Animation::TYPE_SCALE_3D, "scale");
			break;
		case KEY_TRANSFORM:
			add_transform_part(Animation::TYPE_POSITION_3D, "position");
			add_transform_part(Animation::TYPE_ROTATION_3D, "rotation");
			add_transform_part(Animation::TYPE_SCALE_3D, "scale");
			break;
		case KEY_VISIBLE: {
			KeyRequest r;
			if (_make_property_request(n, np, "visible", r, error)) {
				reqs.push_back(r);
			}
		} break;
		case KEY_MODULATE: {
			KeyRequest r;
			if (_make_property_request(n, np, "modulate", r, error)) {
				reqs.push_back(r);
			}
		} break;
		case KEY_CUSTOM: {
			KeyRequest r;
			if (_make_property_request(n, np, property_name->get_text(), r, error)) {
				reqs.push_back(r);
			}
		} break;
		default:
			break;
	}
	if (reqs.is_empty()) {
		status->set_text(error.is_empty() ? TTR("Nothing to key.") : error);
		return;
	}
	_apply_key_requests(reqs, TTR("Insert Animation Key"));
}

void AnimationStudioWindow::_key_active_track() {
	const int track = sheet->get_active_track();
	Node *root = _get_root();
	if (anim.is_null() || !root || track < 0 || track >= anim->get_track_count()) {
		status->set_text(TTR("Click a track name on the left first."));
		return;
	}
	const NodePath path = anim->track_get_path(track);
	Node *n = root->get_node_or_null(NodePath(String(path.get_concatenated_names())));
	if (!n) {
		status->set_text(vformat(TTR("The node of track \"%s\" is not in the scene."), String(path)));
		return;
	}
	KeyRequest r;
	r.type = anim->track_get_type(track);
	r.path = path;
	switch (r.type) {
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D: {
			Node3D *n3 = Object::cast_to<Node3D>(n);
			if (!n3 || path.get_subname_count() > 0) {
				status->set_text(TTR("Bone tracks can't be keyed from here. Use Godot's Animation panel for skeletons."));
				return;
			}
			r.value = r.type == Animation::TYPE_POSITION_3D ? Variant(n3->get_position()) : (r.type == Animation::TYPE_ROTATION_3D ? Variant(n3->get_quaternion()) : Variant(n3->get_scale()));
		} break;
		case Animation::TYPE_VALUE: {
			bool valid = false;
			r.value = n->get_indexed(path.get_subnames(), &valid);
			if (!valid) {
				status->set_text(TTR("That property no longer exists on the node."));
				return;
			}
		} break;
		default:
			status->set_text(TTR("This kind of track can't be keyed from the node's current value."));
			return;
	}
	Vector<KeyRequest> reqs;
	reqs.push_back(r);
	_apply_key_requests(reqs, TTR("Insert Animation Key"));
}

void AnimationStudioWindow::_apply_key_requests(const Vector<KeyRequest> &p_requests, const String &p_name) {
	ERR_FAIL_COND(anim.is_null());
	double time = sheet->get_playhead();
	if (snap_check->is_pressed()) {
		time = snap_to_frame(time, _fps());
	}

	struct Done {
		int track = -1;
		bool is_new = false;
		bool had_prior = false;
		KeyData prior;
	};
	Vector<Done> done;
	EditorUndoRedoManager *ur = _begin_action(p_name);
	int created = 0;
	for (const KeyRequest &r : p_requests) {
		Done d;
		d.track = anim->find_track(r.path, r.type);
		d.is_new = d.track < 0;
		if (d.is_new) {
			d.track = anim->get_track_count() + created;
			created++;
			ur->add_do_method(anim.ptr(), "add_track", (int)r.type, d.track);
			ur->add_do_method(anim.ptr(), "track_set_path", d.track, r.path);
		} else {
			d.had_prior = _read_key(d.track, time, d.prior);
		}
		ur->add_do_method(anim.ptr(), "track_insert_key", d.track, time, r.value, (real_t)1.0);
		done.push_back(d);
	}
	// Undo: first put keys back on existing tracks, then drop the new tracks, last created first
	// (undo operations run in the order they are added here).
	for (int i = done.size() - 1; i >= 0; i--) {
		if (!done[i].is_new) {
			_op_remove(ur, false, done[i].track, time);
			if (done[i].had_prior) {
				_op_insert(ur, false, done[i].prior);
			}
		}
	}
	for (int i = done.size() - 1; i >= 0; i--) {
		if (done[i].is_new) {
			ur->add_undo_method(anim.ptr(), "remove_track", done[i].track);
		}
	}
	ur->commit_action();

	std::vector<KeyRef> now;
	for (const Done &d : done) {
		KeyRef k;
		k.track = d.track;
		k.time = time;
		now.push_back(k);
	}
	sheet->set_selection(now);
	if (!now.empty()) {
		sheet->set_active_track(now[0].track);
	}
	_update_status();
}

// ---------------------------------------------------------------------------------------------
// Editing keys and tracks
// ---------------------------------------------------------------------------------------------

void AnimationStudioWindow::_delete_keys() {
	const std::vector<KeyRef> sel = sheet->get_selection();
	std::vector<KeyData> data;
	for (const KeyRef &k : sel) {
		KeyData d;
		if (_read_key(k.track, k.time, d)) {
			data.push_back(d);
		}
	}
	if (data.empty()) {
		return;
	}
	EditorUndoRedoManager *ur = _begin_action(TTR("Delete Animation Keys"));
	for (const KeyData &d : data) {
		_op_remove(ur, true, d.track, d.time);
		_op_insert(ur, false, d);
	}
	ur->commit_action();
	sheet->clear_selection();
	_update_status();
}

void AnimationStudioWindow::_delete_track() {
	const int t = sheet->get_active_track();
	if (anim.is_null() || t < 0 || t >= anim->get_track_count()) {
		return;
	}
	const Animation::TrackType type = anim->track_get_type(t);
	EditorUndoRedoManager *ur = _begin_action(TTR("Delete Animation Track"));
	ur->add_do_method(anim.ptr(), "remove_track", t);
	// Undo rebuilds the track exactly: type, path, settings, then every key.
	ur->add_undo_method(anim.ptr(), "add_track", (int)type, t);
	ur->add_undo_method(anim.ptr(), "track_set_path", t, anim->track_get_path(t));
	ur->add_undo_method(anim.ptr(), "track_set_interpolation_type", t, (int)anim->track_get_interpolation_type(t));
	ur->add_undo_method(anim.ptr(), "track_set_interpolation_loop_wrap", t, anim->track_get_interpolation_loop_wrap(t));
	ur->add_undo_method(anim.ptr(), "track_set_enabled", t, anim->track_is_enabled(t));
	if (type == Animation::TYPE_VALUE) {
		ur->add_undo_method(anim.ptr(), "value_track_set_update_mode", t, (int)anim->value_track_get_update_mode(t));
	}
	for (int i = 0; i < anim->track_get_key_count(t); i++) {
		ur->add_undo_method(anim.ptr(), "track_insert_key", t, anim->track_get_key_time(t, i), anim->track_get_key_value(t, i), anim->track_get_key_transition(t, i));
	}
	ur->commit_action();
	sheet->clear_selection();
	sheet->set_active_track(anim->get_track_count() > 0 ? MIN(t, anim->get_track_count() - 1) : -1);
	_update_ui_state();
	_update_status();
}

void AnimationStudioWindow::_copy_keys() {
	clipboard.clear();
	const std::vector<KeyRef> sel = sheet->get_selection();
	const std::vector<ClipItem> rel = make_clipboard(sel);
	for (size_t i = 0; i < sel.size(); i++) {
		KeyData d;
		if (!_read_key(sel[i].track, sel[i].time, d)) {
			continue;
		}
		ClipboardEntry e;
		e.rel = rel[i];
		e.value = d.value;
		e.transition = d.transition;
		clipboard.push_back(e);
	}
	status->set_text(vformat(TTR("Copied %d key(s)."), (int)clipboard.size()));
	_update_ui_state();
}

void AnimationStudioWindow::_paste_keys() {
	if (clipboard.empty() || anim.is_null()) {
		return;
	}
	std::vector<ClipItem> rel;
	for (const ClipboardEntry &e : clipboard) {
		rel.push_back(e.rel);
	}
	const int track = MAX(0, sheet->get_active_track());
	const PastePlan plan = plan_paste(sheet->collect_keys(), rel, track, sheet->get_playhead(), anim->get_track_count(), _fps(), snap_check->is_pressed());

	std::vector<KeyData> inserted;
	for (size_t i = 0; i < plan.destinations.size(); i++) {
		if (plan.destinations[i].track < 0) {
			continue;
		}
		KeyData d;
		d.track = plan.destinations[i].track;
		d.time = plan.destinations[i].time;
		d.value = clipboard[i].value;
		d.transition = clipboard[i].transition;
		inserted.push_back(d);
	}
	if (inserted.empty()) {
		status->set_text(TTR("Nothing fit: the copied keys need as many tracks below the active one."));
		return;
	}
	EditorUndoRedoManager *ur = _begin_action(TTR("Paste Animation Keys"));
	std::vector<KeyData> replaced;
	for (const KeyRef &o : plan.overwritten) {
		KeyData d;
		if (_read_key(o.track, o.time, d)) {
			replaced.push_back(d);
			_op_remove(ur, true, d.track, d.time);
		}
	}
	for (const KeyData &d : inserted) {
		_op_insert(ur, true, d);
	}
	for (const KeyData &d : inserted) {
		_op_remove(ur, false, d.track, d.time);
	}
	for (const KeyData &d : replaced) {
		_op_insert(ur, false, d);
	}
	ur->commit_action();
	std::vector<KeyRef> now;
	for (const KeyData &d : inserted) {
		KeyRef k;
		k.track = d.track;
		k.time = d.time;
		now.push_back(k);
	}
	sheet->set_selection(now);
	_update_status();
}

void AnimationStudioWindow::_duplicate_keys() {
	_copy_keys();
	_paste_keys();
}

void AnimationStudioWindow::_on_keys_dragged(double p_delta) {
	if (anim.is_null()) {
		return;
	}
	const std::vector<KeyRef> sel = sheet->get_selection();
	const EditPlan plan = plan_move(sheet->collect_keys(), sel, p_delta, _fps(), false, 0.0, anim->get_length());
	if (plan.moves.empty()) {
		return;
	}
	std::vector<KeyData> from, replaced;
	for (const KeyMove &m : plan.moves) {
		KeyData d;
		if (!_read_key(m.from.track, m.from.time, d)) {
			return; // the sheet and the animation disagree; do nothing rather than corrupt keys
		}
		from.push_back(d);
	}
	for (const KeyRef &o : plan.overwritten) {
		KeyData d;
		if (_read_key(o.track, o.time, d)) {
			replaced.push_back(d);
		}
	}
	EditorUndoRedoManager *ur = _begin_action(TTR("Move Animation Keys"));
	for (const KeyData &d : from) {
		_op_remove(ur, true, d.track, d.time);
	}
	for (const KeyData &d : replaced) {
		_op_remove(ur, true, d.track, d.time);
	}
	std::vector<KeyRef> now;
	for (size_t i = 0; i < from.size(); i++) {
		KeyData moved = from[i];
		moved.time = plan.moves[i].to.time;
		_op_insert(ur, true, moved);
		KeyRef k;
		k.track = moved.track;
		k.time = moved.time;
		now.push_back(k);
	}
	for (const KeyRef &k : now) {
		_op_remove(ur, false, k.track, k.time);
	}
	for (const KeyData &d : from) {
		_op_insert(ur, false, d);
	}
	for (const KeyData &d : replaced) {
		_op_insert(ur, false, d);
	}
	ur->commit_action();
	sheet->set_selection(now);
	_update_status();
}

void AnimationStudioWindow::_set_ease(int p_preset) {
	if (anim.is_null()) {
		return;
	}
	const double transition = preset_transition((EasePreset)p_preset);
	EditorUndoRedoManager *ur = nullptr;
	for (const KeyRef &k : sheet->get_selection()) {
		const int idx = anim->track_find_key(k.track, k.time, Animation::FIND_MODE_EXACT);
		if (idx < 0) {
			continue;
		}
		if (!ur) {
			ur = _begin_action(TTR("Set Key Easing"));
		}
		ur->add_do_method(anim.ptr(), "track_set_key_transition", k.track, idx, transition);
		ur->add_undo_method(anim.ptr(), "track_set_key_transition", k.track, idx, anim->track_get_key_transition(k.track, idx));
	}
	if (ur) {
		ur->commit_action();
	} else {
		status->set_text(TTR("Select some keys first."));
	}
}

void AnimationStudioWindow::_set_interpolation(int p_type) {
	const int t = sheet->get_active_track();
	if (anim.is_null() || t < 0 || t >= anim->get_track_count()) {
		status->set_text(TTR("Click a track name on the left first."));
		return;
	}
	EditorUndoRedoManager *ur = _begin_action(TTR("Set Track Interpolation"));
	ur->add_do_method(anim.ptr(), "track_set_interpolation_type", t, p_type);
	ur->add_undo_method(anim.ptr(), "track_set_interpolation_type", t, (int)anim->track_get_interpolation_type(t));
	ur->commit_action();
}

void AnimationStudioWindow::_apply_key_edit() {
	const std::vector<KeyRef> sel = sheet->get_selection();
	KeyData old;
	if (anim.is_null() || sel.size() != 1 || !_read_key(sel[0].track, sel[0].time, old)) {
		return;
	}
	const Variant parsed = VariantUtilityFunctions::str_to_var(key_value_edit->get_text());
	const bool both_numbers = (parsed.get_type() == Variant::INT || parsed.get_type() == Variant::FLOAT) && (old.value.get_type() == Variant::INT || old.value.get_type() == Variant::FLOAT);
	if (parsed.get_type() != old.value.get_type() && !both_numbers) {
		status->set_text(vformat(TTR("The value must be a %s, for example %s."), Variant::get_type_name(old.value.get_type()), VariantUtilityFunctions::var_to_str(old.value)));
		return;
	}
	double new_time = MAX(0.0, key_time_spin->get_value());
	if (snap_check->is_pressed()) {
		new_time = snap_to_frame(new_time, _fps());
	}
	KeyData replaced;
	const bool has_replaced = Math::abs(new_time - old.time) > TIME_EPS && _read_key(old.track, new_time, replaced);

	KeyData edited = old;
	edited.time = new_time;
	edited.value = parsed;

	EditorUndoRedoManager *ur = _begin_action(TTR("Edit Animation Key"));
	_op_remove(ur, true, old.track, old.time);
	if (has_replaced) {
		_op_remove(ur, true, replaced.track, replaced.time);
	}
	_op_insert(ur, true, edited);
	_op_remove(ur, false, edited.track, edited.time);
	_op_insert(ur, false, old);
	if (has_replaced) {
		_op_insert(ur, false, replaced);
	}
	ur->commit_action();
	KeyRef k;
	k.track = edited.track;
	k.time = edited.time;
	sheet->set_selection(std::vector<KeyRef>(1, k));
	_update_status();
}

// ---------------------------------------------------------------------------------------------
// Signals from the widgets
// ---------------------------------------------------------------------------------------------

void AnimationStudioWindow::_on_action(const String &p_action) {
	if (p_action == "delete") {
		_delete_keys();
	} else if (p_action == "select_all") {
		sheet->select_all();
	} else if (p_action == "copy") {
		_copy_keys();
	} else if (p_action == "paste") {
		_paste_keys();
	} else if (p_action == "duplicate") {
		_duplicate_keys();
	} else if (p_action == "key") {
		_key_active_track();
	} else if (p_action == "play_pause") {
		_play_pause();
	} else if (p_action == "step_back" || p_action == "step_forward") {
		const double dt = 1.0 / MAX(1.0, _fps());
		const double t = MAX(0.0, snap_to_frame(sheet->get_playhead(), _fps()) + (p_action == "step_back" ? -dt : dt));
		sheet->set_playhead(t);
		_on_playhead_changed(t);
	}
}

void AnimationStudioWindow::_on_playhead_changed(double p_time) {
	_update_time_label(p_time);
	_preview_seek(p_time);
}

void AnimationStudioWindow::_on_selection_changed() {
	_update_key_inspector();
	_update_ui_state();
	_update_status();
}

void AnimationStudioWindow::_on_active_track_changed(int) {
	_update_ui_state();
	_update_status();
}

void AnimationStudioWindow::_on_length_changed(double p_value) {
	if (updating_ui || anim.is_null()) {
		return;
	}
	EditorUndoRedoManager *ur = _begin_action(TTR("Set Animation Length"));
	ur->add_do_property(anim.ptr(), "length", p_value);
	ur->add_undo_property(anim.ptr(), "length", anim->get_length());
	ur->commit_action();
	sheet->queue_redraw();
}

void AnimationStudioWindow::_on_fps_changed(double p_value) {
	if (updating_ui || anim.is_null()) {
		return;
	}
	EditorUndoRedoManager *ur = _begin_action(TTR("Set Animation Frame Rate"));
	ur->add_do_property(anim.ptr(), "step", 1.0 / MAX(1.0, p_value));
	ur->add_undo_property(anim.ptr(), "step", anim->get_step());
	ur->commit_action();
	sheet->set_fps(p_value);
}

void AnimationStudioWindow::_on_loop_selected(int p_index) {
	if (updating_ui || anim.is_null()) {
		return;
	}
	EditorUndoRedoManager *ur = _begin_action(TTR("Set Animation Loop Mode"));
	ur->add_do_property(anim.ptr(), "loop_mode", p_index);
	ur->add_undo_property(anim.ptr(), "loop_mode", (int)anim->get_loop_mode());
	ur->commit_action();
}

void AnimationStudioWindow::_on_snap_toggled(bool p_on) {
	sheet->set_snap(p_on);
}

void AnimationStudioWindow::_on_zoom_slider(double p_value) {
	sheet->set_zoom(p_value);
}

void AnimationStudioWindow::_on_zoom_from_sheet(double p_pps) {
	zoom_slider->set_value_no_signal(CLAMP(p_pps, zoom_slider->get_min(), zoom_slider->get_max()));
}

void AnimationStudioWindow::_on_fit() {
	sheet->zoom_to_fit();
	zoom_slider->set_value_no_signal(CLAMP(sheet->get_zoom(), zoom_slider->get_min(), zoom_slider->get_max()));
}

void AnimationStudioWindow::_on_key_menu(int p_id) {
	if (p_id == KEY_CUSTOM) {
		property_dialog->popup_centered(Size2i(380, 0));
		property_name->grab_focus();
		return;
	}
	_key_node(p_id);
}

// ---------------------------------------------------------------------------------------------
// Refreshing the UI
// ---------------------------------------------------------------------------------------------

void AnimationStudioWindow::_update_time_label(double p_time) {
	const double length = anim.is_valid() ? anim->get_length() : 0.0;
	time_label->set_text(vformat("%s / %s", String(format_timecode(p_time, _fps()).c_str()), String(format_timecode(length, _fps()).c_str())));
}

void AnimationStudioWindow::_update_ui_state() {
	const bool have_anim = anim.is_valid();
	const bool have_sel = !sheet->get_selection().empty();
	const int track = sheet->get_active_track();
	const bool have_track = have_anim && track >= 0 && track < anim->get_track_count();
	play_button->set_disabled(!have_anim);
	stop_button->set_disabled(!have_anim);
	length_spin->set_editable(have_anim);
	fps_spin->set_editable(have_anim);
	loop_picker->set_disabled(!have_anim);
	key_menu->set_disabled(!have_anim);
	key_track_button->set_disabled(!have_track);
	ease_menu->set_disabled(!have_sel);
	interp_menu->set_disabled(!have_track);
	copy_button->set_disabled(!have_sel);
	paste_button->set_disabled(clipboard.empty() || !have_anim);
	delete_keys_button->set_disabled(!have_sel);
	delete_track_button->set_disabled(!have_track);
}

void AnimationStudioWindow::_update_key_inspector() {
	const std::vector<KeyRef> sel = sheet->get_selection();
	KeyData d;
	if (anim.is_valid() && sel.size() == 1 && _read_key(sel[0].track, sel[0].time, d)) {
		key_info->set_text(vformat(TTR("Key on %s"), String(anim->track_get_path(d.track))));
		key_time_spin->set_value_no_signal(d.time);
		key_time_spin->set_editable(true);
		key_value_edit->set_text(VariantUtilityFunctions::var_to_str(d.value));
		key_value_edit->set_editable(true);
		key_apply_button->set_disabled(false);
	} else {
		key_info->set_text(sel.empty() ? TTR("Select one key to edit its time and value.") : vformat(TTR("%d keys selected"), (int)sel.size()));
		key_time_spin->set_editable(false);
		key_value_edit->set_text("");
		key_value_edit->set_editable(false);
		key_apply_button->set_disabled(true);
	}
}

void AnimationStudioWindow::_update_status() {
	if (!_get_player()) {
		status->set_text(TTR("No AnimationPlayer in the open scene. Add one in the Scene dock, then press Refresh."));
		return;
	}
	if (anim.is_null()) {
		status->set_text(TTR("This player has no animations yet. Press New."));
		return;
	}
	int keys = 0;
	for (int t = 0; t < anim->get_track_count(); t++) {
		keys += anim->track_get_key_count(t);
	}
	status->set_text(vformat(TTR("%d track(s), %d key(s), %d selected. Move the playhead, then use Key... to record the selected node."), anim->get_track_count(), keys, (int)sheet->get_selection().size()));
}

void AnimationStudioWindow::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PROCESS: {
			AnimationPlayer *p = _get_player();
			if (playing && p) {
				if (!p->is_playing()) {
					playing = false;
					play_button->set_text(TTR("Play"));
				}
				const double t = p->get_current_animation_position();
				sheet->set_playhead(t);
				_update_time_label(t);
			}
		} break;
		case NOTIFICATION_PREDELETE: {
			_restore_pose();
		} break;
	}
}

// ---------------------------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------------------------

AnimationStudioWindow::AnimationStudioWindow() {
	set_title(TTR("Animation Studio"));
	set_exclusive(false); // the scene tree and viewport must stay usable while this is open
	set_min_size(Size2i(980, 520));
	set_ok_button_text(TTR("Close"));
	set_hide_on_ok(true);

	VBoxContainer *main = memnew(VBoxContainer);
	add_child(main);

	// Row 1: what am I animating?
	HBoxContainer *top = memnew(HBoxContainer);
	main->add_child(top);
	Label *l = memnew(Label);
	l->set_text(TTR("Player"));
	top->add_child(l);
	player_picker = memnew(OptionButton);
	player_picker->set_custom_minimum_size(Size2(200, 0));
	player_picker->set_tooltip_text(TTR("Which AnimationPlayer of the open scene to edit."));
	player_picker->connect(SceneStringName(item_selected), callable_mp(this, &AnimationStudioWindow::_select_player));
	top->add_child(player_picker);
	refresh_button = memnew(Button);
	refresh_button->set_text(TTR("Refresh"));
	refresh_button->set_tooltip_text(TTR("Look for AnimationPlayers in the open scene again."));
	refresh_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_refresh_players));
	top->add_child(refresh_button);
	top->add_child(memnew(VSeparator));
	l = memnew(Label);
	l->set_text(TTR("Animation"));
	top->add_child(l);
	anim_picker = memnew(OptionButton);
	anim_picker->set_custom_minimum_size(Size2(160, 0));
	anim_picker->connect(SceneStringName(item_selected), callable_mp(this, &AnimationStudioWindow::_select_animation));
	top->add_child(anim_picker);
	new_anim_button = memnew(Button);
	new_anim_button->set_text(TTR("New"));
	new_anim_button->set_tooltip_text(TTR("Create a new empty animation in this player."));
	new_anim_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_open_new_animation));
	top->add_child(new_anim_button);
	top->add_child(memnew(VSeparator));
	l = memnew(Label);
	l->set_text(TTR("Length"));
	top->add_child(l);
	length_spin = memnew(SpinBox);
	length_spin->set_min(0.05);
	length_spin->set_max(3600.0);
	length_spin->set_step(0.05);
	length_spin->set_suffix("s");
	length_spin->set_value(2.0);
	length_spin->connect(SceneStringName(value_changed), callable_mp(this, &AnimationStudioWindow::_on_length_changed));
	top->add_child(length_spin);
	l = memnew(Label);
	l->set_text(TTR("FPS"));
	top->add_child(l);
	fps_spin = memnew(SpinBox);
	fps_spin->set_min(1);
	fps_spin->set_max(240);
	fps_spin->set_step(1);
	fps_spin->set_value(30);
	fps_spin->set_tooltip_text(TTR("Keys snap to whole frames of this rate."));
	fps_spin->connect(SceneStringName(value_changed), callable_mp(this, &AnimationStudioWindow::_on_fps_changed));
	top->add_child(fps_spin);
	loop_picker = memnew(OptionButton);
	loop_picker->add_item(TTR("No loop"));
	loop_picker->add_item(TTR("Loop"));
	loop_picker->add_item(TTR("Ping-pong"));
	loop_picker->connect(SceneStringName(item_selected), callable_mp(this, &AnimationStudioWindow::_on_loop_selected));
	top->add_child(loop_picker);

	// Row 2: transport, snapping, zoom.
	HBoxContainer *transport = memnew(HBoxContainer);
	main->add_child(transport);
	play_button = memnew(Button);
	play_button->set_text(TTR("Play"));
	play_button->set_tooltip_text(TTR("Preview from the playhead (Space). Stop puts the scene back the way it was."));
	play_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_play_pause));
	transport->add_child(play_button);
	stop_button = memnew(Button);
	stop_button->set_text(TTR("Stop"));
	stop_button->set_tooltip_text(TTR("Stop, go back to the start and restore the scene."));
	stop_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_stop));
	transport->add_child(stop_button);
	time_label = memnew(Label);
	time_label->set_text("0:00:00 / 0:00:00");
	transport->add_child(time_label);
	transport->add_child(memnew(VSeparator));
	snap_check = memnew(CheckButton);
	snap_check->set_text(TTR("Snap to frames"));
	snap_check->set_pressed(true);
	snap_check->connect(SceneStringName(toggled), callable_mp(this, &AnimationStudioWindow::_on_snap_toggled));
	transport->add_child(snap_check);
	Control *spacer = memnew(Control);
	spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	transport->add_child(spacer);
	l = memnew(Label);
	l->set_text(TTR("Zoom"));
	transport->add_child(l);
	zoom_slider = memnew(HSlider);
	zoom_slider->set_min(4);
	zoom_slider->set_max(600);
	zoom_slider->set_value(100);
	zoom_slider->set_custom_minimum_size(Size2(150, 0));
	zoom_slider->connect(SceneStringName(value_changed), callable_mp(this, &AnimationStudioWindow::_on_zoom_slider));
	transport->add_child(zoom_slider);
	fit_button = memnew(Button);
	fit_button->set_text(TTR("Fit"));
	fit_button->set_tooltip_text(TTR("Zoom so the whole animation is visible."));
	fit_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_on_fit));
	transport->add_child(fit_button);

	// Row 3: editing tools.
	HBoxContainer *tools = memnew(HBoxContainer);
	main->add_child(tools);
	key_menu = memnew(MenuButton);
	key_menu->set_text(TTR("Key Selected Node"));
	key_menu->set_flat(false);
	key_menu->set_tooltip_text(TTR("Record the node selected in the Scene tree at the playhead. Move the node first, then key it."));
	PopupMenu *pm = key_menu->get_popup();
	pm->add_item(TTR("Position"), KEY_POSITION);
	pm->add_item(TTR("Rotation"), KEY_ROTATION);
	pm->add_item(TTR("Scale"), KEY_SCALE);
	pm->add_item(TTR("Position + Rotation + Scale"), KEY_TRANSFORM);
	pm->add_separator();
	pm->add_item(TTR("Visibility"), KEY_VISIBLE);
	pm->add_item(TTR("Color (modulate)"), KEY_MODULATE);
	pm->add_item(TTR("Any property..."), KEY_CUSTOM);
	pm->connect(SceneStringName(id_pressed), callable_mp(this, &AnimationStudioWindow::_on_key_menu));
	tools->add_child(key_menu);
	key_track_button = memnew(Button);
	key_track_button->set_text(TTR("Key Track"));
	key_track_button->set_tooltip_text(TTR("Add a key to the highlighted track from the node's current value (K)."));
	key_track_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_key_active_track));
	tools->add_child(key_track_button);
	tools->add_child(memnew(VSeparator));
	ease_menu = memnew(MenuButton);
	ease_menu->set_text(TTR("Easing"));
	ease_menu->set_flat(false);
	ease_menu->set_tooltip_text(TTR("How the animation eases out of each selected key."));
	pm = ease_menu->get_popup();
	pm->add_item(TTR("Linear"), EASE_LINEAR);
	pm->add_item(TTR("Ease In (slow start)"), EASE_IN);
	pm->add_item(TTR("Ease Out (slow end)"), EASE_OUT);
	pm->add_item(TTR("Ease In-Out"), EASE_IN_OUT);
	pm->add_item(TTR("Ease Out-In"), EASE_OUT_IN);
	pm->connect(SceneStringName(id_pressed), callable_mp(this, &AnimationStudioWindow::_set_ease));
	tools->add_child(ease_menu);
	interp_menu = memnew(MenuButton);
	interp_menu->set_text(TTR("Track Mode"));
	interp_menu->set_flat(false);
	interp_menu->set_tooltip_text(TTR("How values blend between keys on the highlighted track."));
	pm = interp_menu->get_popup();
	pm->add_item(TTR("Stepped (no blending)"), Animation::INTERPOLATION_NEAREST);
	pm->add_item(TTR("Linear"), Animation::INTERPOLATION_LINEAR);
	pm->add_item(TTR("Smooth (cubic)"), Animation::INTERPOLATION_CUBIC);
	pm->connect(SceneStringName(id_pressed), callable_mp(this, &AnimationStudioWindow::_set_interpolation));
	tools->add_child(interp_menu);
	tools->add_child(memnew(VSeparator));
	copy_button = memnew(Button);
	copy_button->set_text(TTR("Copy"));
	copy_button->set_tooltip_text(TTR("Copy the selected keys (Ctrl+C)."));
	copy_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_copy_keys));
	tools->add_child(copy_button);
	paste_button = memnew(Button);
	paste_button->set_text(TTR("Paste"));
	paste_button->set_tooltip_text(TTR("Paste at the playhead, starting on the highlighted track (Ctrl+V)."));
	paste_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_paste_keys));
	tools->add_child(paste_button);
	delete_keys_button = memnew(Button);
	delete_keys_button->set_text(TTR("Delete Keys"));
	delete_keys_button->set_tooltip_text(TTR("Remove the selected keys (Delete)."));
	delete_keys_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_delete_keys));
	tools->add_child(delete_keys_button);
	delete_track_button = memnew(Button);
	delete_track_button->set_text(TTR("Delete Track"));
	delete_track_button->set_tooltip_text(TTR("Remove the highlighted track and all its keys."));
	delete_track_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_delete_track));
	tools->add_child(delete_track_button);

	// The dope sheet.
	scroll = memnew(ScrollContainer);
	scroll->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	scroll->set_custom_minimum_size(Size2(0, 240));
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	main->add_child(scroll);
	sheet = memnew(AnimationDopesheet);
	sheet->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	sheet->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	sheet->connect("playhead_changed", callable_mp(this, &AnimationStudioWindow::_on_playhead_changed));
	sheet->connect("selection_changed", callable_mp(this, &AnimationStudioWindow::_on_selection_changed));
	sheet->connect("active_track_changed", callable_mp(this, &AnimationStudioWindow::_on_active_track_changed));
	sheet->connect("keys_dragged", callable_mp(this, &AnimationStudioWindow::_on_keys_dragged));
	sheet->connect("zoom_changed", callable_mp(this, &AnimationStudioWindow::_on_zoom_from_sheet));
	sheet->connect("action_requested", callable_mp(this, &AnimationStudioWindow::_on_action));
	scroll->add_child(sheet);

	// Key inspector.
	HBoxContainer *inspector = memnew(HBoxContainer);
	main->add_child(inspector);
	key_info = memnew(Label);
	key_info->set_custom_minimum_size(Size2(250, 0));
	inspector->add_child(key_info);
	l = memnew(Label);
	l->set_text(TTR("Time"));
	inspector->add_child(l);
	key_time_spin = memnew(SpinBox);
	key_time_spin->set_min(0);
	key_time_spin->set_max(3600);
	key_time_spin->set_step(0.001);
	key_time_spin->set_suffix("s");
	inspector->add_child(key_time_spin);
	l = memnew(Label);
	l->set_text(TTR("Value"));
	inspector->add_child(l);
	key_value_edit = memnew(LineEdit);
	key_value_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	key_value_edit->set_tooltip_text(TTR("Edit as text, for example Vector3(1, 2, 3) or 0.5, then press Apply."));
	key_value_edit->connect(SceneStringName(text_submitted), callable_mp(this, &AnimationStudioWindow::_apply_key_edit).unbind(1));
	inspector->add_child(key_value_edit);
	key_apply_button = memnew(Button);
	key_apply_button->set_text(TTR("Apply"));
	key_apply_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioWindow::_apply_key_edit));
	inspector->add_child(key_apply_button);

	status = memnew(Label);
	status->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	status->set_custom_minimum_size(Size2(600, 0));
	main->add_child(status);

	// Small dialogs.
	new_anim_dialog = memnew(ConfirmationDialog);
	new_anim_dialog->set_title(TTR("New Animation"));
	new_anim_dialog->get_ok_button()->set_text(TTR("Create"));
	new_anim_dialog->connect(SceneStringName(confirmed), callable_mp(this, &AnimationStudioWindow::_create_animation));
	new_anim_name = memnew(LineEdit);
	new_anim_name->connect(SceneStringName(text_submitted), callable_mp(this, &AnimationStudioWindow::_on_new_anim_submitted));
	new_anim_dialog->add_child(new_anim_name);
	add_child(new_anim_dialog);

	property_dialog = memnew(ConfirmationDialog);
	property_dialog->set_title(TTR("Key Any Property"));
	property_dialog->get_ok_button()->set_text(TTR("Key"));
	property_dialog->connect(SceneStringName(confirmed), callable_mp(this, &AnimationStudioWindow::_key_node).bind((int)KEY_CUSTOM));
	property_name = memnew(LineEdit);
	property_name->set_placeholder(TTR("Property name, e.g. position or modulate:a"));
	property_dialog->add_child(property_name);
	add_child(property_dialog);

	connect(SceneStringName(visibility_changed), callable_mp(this, &AnimationStudioWindow::_on_visibility_changed));
	_update_ui_state();
	_update_key_inspector();
}

void AnimationStudioWindow::_bind_methods() {
}
