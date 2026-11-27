/**************************************************************************/
/*  cutscene_studio_dock.cpp                                              */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "cutscene_studio_dock.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_data.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_button.h"
#include "scene/gui/label.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/option_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/separator.h"
#include "scene/gui/slider.h"
#include "scene/scene_string_names.h"

CutscenePlayer *CutsceneStudioDock::_get_player() const {
	return Object::cast_to<CutscenePlayer>(ObjectDB::get_instance(player_id));
}

void CutsceneStudioDock::_collect_players(Node *p_node, Node *p_root, Vector<Node *> &r_out) const {
	if (Object::cast_to<CutscenePlayer>(p_node)) {
		r_out.push_back(p_node);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_players(p_node->get_child(i), p_root, r_out);
	}
}

void CutsceneStudioDock::_refresh_players() {
	const ObjectID previous = player_id;
	player_picker->clear();
	Node *root = EditorNode::get_singleton()->get_edited_scene();
	Vector<Node *> found;
	if (root) {
		_collect_players(root, root, found);
	}
	int select = -1;
	for (int i = 0; i < found.size(); i++) {
		const String path = found[i] == root ? String(found[i]->get_name()) : String(root->get_path_to(found[i]));
		player_picker->add_item(path);
		player_picker->set_item_metadata(i, found[i]->get_instance_id());
		if (found[i]->get_instance_id() == previous) {
			select = i;
		}
	}
	if (found.is_empty()) {
		player_id = ObjectID();
		_select_player(-1);
		return;
	}
	if (select < 0) {
		select = 0;
	}
	player_picker->select(select);
	_select_player(select);
}

void CutsceneStudioDock::_select_player(int p_index) {
	_restore_preview();
	if (timeline.is_valid()) {
		timeline->disconnect_changed(callable_mp(this, &CutsceneStudioDock::_on_timeline_changed));
	}
	timeline.unref();
	player_id = ObjectID();
	if (p_index >= 0 && p_index < player_picker->get_item_count()) {
		player_id = ObjectID((uint64_t)player_picker->get_item_metadata(p_index));
		if (CutscenePlayer *p = _get_player()) {
			timeline = p->get_timeline();
		}
	}
	if (timeline.is_valid()) {
		timeline->connect_changed(callable_mp(this, &CutsceneStudioDock::_on_timeline_changed));
	}
	view->set_timeline(timeline);
	view->set_playhead(0.0);
	_update_time_label(0.0);
	_update_buttons();
	_update_status();
}

void CutsceneStudioDock::_new_timeline() {
	CutscenePlayer *p = _get_player();
	ERR_FAIL_NULL(p);
	Ref<CutsceneTimeline> tl;
	tl.instantiate();
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Create Cutscene Timeline"), UndoRedo::MERGE_DISABLE, p);
	ur->add_do_property(p, "timeline", tl);
	ur->add_undo_property(p, "timeline", p->get_timeline());
	ur->commit_action();
	_select_player(player_picker->get_selected());
}

void CutsceneStudioDock::_update_buttons() {
	const bool has_player = _get_player() != nullptr;
	const bool has_timeline = timeline.is_valid();
	const bool has_selection = has_timeline && view->get_selected() >= 0;
	new_timeline_button->set_visible(has_player && !has_timeline);
	new_timeline_button->set_disabled(!has_player);
	play_button->set_disabled(!has_timeline);
	stop_button->set_disabled(!has_timeline);
	add_menu->set_disabled(!has_timeline);
	split_button->set_disabled(!has_selection);
	duplicate_button->set_disabled(!has_selection);
	delete_button->set_disabled(!has_selection);
	ripple_button->set_disabled(!has_selection);
	fit_button->set_disabled(!has_timeline);
}

void CutsceneStudioDock::_update_status() {
	CutscenePlayer *p = _get_player();
	if (!p) {
		status->set_text(TTR("No CutscenePlayer in this scene. Add one with Add Node (+), then press Refresh."));
	} else if (timeline.is_null()) {
		status->set_text(TTR("This player has no timeline yet. Press \"New Timeline\" to start."));
	} else {
		Node *root = p->get_node_or_null(p->get_root_path());
		const PackedStringArray warnings = timeline->validate(root);
		if (warnings.is_empty()) {
			status->set_text(vformat(TTR("Length %.2f s  |  %d clips  |  Click a clip to edit it in the Inspector.  Drag edges to trim.  Keys: S split, D duplicate, Del delete, Shift+Del delete + close gap, Space play."), timeline->get_duration(), timeline->get_clip_count()));
		} else {
			status->set_text(vformat(TTR("%d issue(s): %s"), warnings.size(), warnings[0]));
		}
	}
}

void CutsceneStudioDock::_update_time_label(double p_time) {
	const int cs = (int)Math::round(p_time * 100.0);
	time_label->set_text(vformat("%02d:%02d.%02d", cs / 6000, (cs / 100) % 60, cs % 100));
}

void CutsceneStudioDock::_begin_edit() {
	ERR_FAIL_COND(timeline.is_null());
	edit_before = timeline->create_snapshot();
}

void CutsceneStudioDock::_commit(const String &p_name) {
	ERR_FAIL_COND(timeline.is_null());
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(p_name, UndoRedo::MERGE_DISABLE, _get_player());
	ur->add_do_method(timeline.ptr(), "restore_snapshot", timeline->create_snapshot());
	ur->add_undo_method(timeline.ptr(), "restore_snapshot", edit_before);
	ur->commit_action(false); // The edit has already been applied.
	_update_status();
}

void CutsceneStudioDock::_add_clip(int p_kind) {
	CutscenePlayer *p = _get_player();
	ERR_FAIL_COND(timeline.is_null() || !p);
	Ref<CutsceneClip> c;
	c.instantiate();
	c->set_kind((CutsceneClip::Kind)p_kind);
	c->set_start(view->get_playhead());
	const int tracks[] = { 0, 1, 2, 3, 3, 3 };
	const double lengths[] = { 2.0, 2.5, 3.0, 0.5, 0.5, 2.0 };
	c->set_track(tracks[p_kind]);
	c->set_duration(lengths[p_kind]);
	// Pre-fill the target with the node selected in the scene tree: fewer clicks, fewer mistakes.
	Node *root = p->get_node_or_null(p->get_root_path());
	const TypedArray<Node> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_nodes();
	if (root && !selected.is_empty()) {
		Node *n = Object::cast_to<Node>(selected[0]);
		if (n && root->is_ancestor_of(n)) {
			c->set_target(root->get_path_to(n));
		} else if (n == root) {
			c->set_target(NodePath("."));
		}
	}
	_begin_edit();
	const int idx = timeline->add_clip(c);
	_commit(TTR("Add Cutscene Clip"));
	view->select(idx);
	_on_selection_changed(idx);
}

void CutsceneStudioDock::_split() {
	const int i = view->get_selected();
	ERR_FAIL_COND(timeline.is_null() || i < 0);
	_begin_edit();
	const int n = timeline->split_clip(i, view->get_playhead());
	if (n < 0) {
		status->set_text(TTR("Move the playhead inside the selected clip (not at its very edge) to split it."));
		return;
	}
	_commit(TTR("Split Cutscene Clip"));
	view->select(n);
}

void CutsceneStudioDock::_duplicate() {
	const int i = view->get_selected();
	ERR_FAIL_COND(timeline.is_null() || i < 0);
	_begin_edit();
	const int n = timeline->duplicate_clip(i);
	_commit(TTR("Duplicate Cutscene Clip"));
	view->select(n);
}

void CutsceneStudioDock::_delete(bool p_ripple) {
	const int i = view->get_selected();
	ERR_FAIL_COND(timeline.is_null() || i < 0);
	_begin_edit();
	if (p_ripple) {
		timeline->ripple_delete_clip(i);
	} else {
		timeline->remove_clip(i);
	}
	_commit(TTR("Delete Cutscene Clip"));
	view->select(-1);
	_update_buttons();
}

void CutsceneStudioDock::_play_pause() {
	CutscenePlayer *p = _get_player();
	if (!p || timeline.is_null()) {
		return;
	}
	if (p->is_playing()) {
		p->pause();
		play_button->set_text(TTR("Play"));
		return;
	}
	p->capture_state();
	p->play(true);
	p->seek(view->get_playhead(), true);
	play_button->set_text(TTR("Pause"));
	set_process(true);
}

void CutsceneStudioDock::_stop() {
	if (CutscenePlayer *p = _get_player()) {
		p->stop();
	}
	_restore_preview();
	view->set_playhead(0.0);
	_update_time_label(0.0);
	play_button->set_text(TTR("Play"));
	set_process(false);
}

// Puts every animated property back to the value it had before previewing, so a preview can never
// leak into the saved scene.
void CutsceneStudioDock::_restore_preview() {
	if (CutscenePlayer *p = _get_player()) {
		if (p->has_captured_state()) {
			p->restore_state();
		}
	}
}

void CutsceneStudioDock::_on_action(const String &p_action) {
	if (timeline.is_null()) {
		return;
	}
	if (p_action == "play_pause") {
		_play_pause();
	} else if (view->get_selected() >= 0) {
		if (p_action == "split") {
			_split();
		} else if (p_action == "duplicate") {
			_duplicate();
		} else if (p_action == "delete") {
			_delete(false);
		} else if (p_action == "ripple_delete") {
			_delete(true);
		}
	}
}

void CutsceneStudioDock::_on_selection_changed(int p_index) {
	_update_buttons();
	if (timeline.is_valid() && p_index >= 0) {
		EditorNode::get_singleton()->push_item(timeline->get_clip(p_index).ptr());
	}
}

void CutsceneStudioDock::_on_playhead_changed(double p_time) {
	_update_time_label(p_time);
	CutscenePlayer *p = _get_player();
	if (p && timeline.is_valid() && !p->is_playing()) {
		p->capture_state();
		p->seek(p_time, true);
	}
}

void CutsceneStudioDock::_on_edit_finished() {
	_commit(TTR("Edit Cutscene Clip"));
}

void CutsceneStudioDock::_on_timeline_changed() {
	_update_buttons();
}

void CutsceneStudioDock::_on_zoom_changed(double p_value) {
	view->set_zoom(p_value);
}

void CutsceneStudioDock::_on_zoom_fit() {
	view->zoom_to_fit();
	zoom_slider->set_value_no_signal(view->get_zoom());
}

void CutsceneStudioDock::_on_snap_toggled(bool p_on) {
	view->set_snap(p_on);
}

void CutsceneStudioDock::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_tree()) {
				_refresh_players();
			} else {
				_restore_preview();
				if (CutscenePlayer *p = _get_player()) {
					p->stop();
				}
				play_button->set_text(TTR("Play"));
				set_process(false);
			}
		} break;
		case NOTIFICATION_PROCESS: {
			CutscenePlayer *p = _get_player();
			if (!p || !p->is_playing()) {
				play_button->set_text(TTR("Play"));
				set_process(false);
				break;
			}
			view->set_playhead(p->get_position());
			_update_time_label(p->get_position());
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_restore_preview();
		} break;
	}
}

CutsceneStudioDock::CutsceneStudioDock() {
	set_title(TTR("Cutscene"));
	set_icon_name("Animation");
	set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN | EditorDock::DOCK_LAYOUT_FLOATING);
	set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);

	VBoxContainer *main = memnew(VBoxContainer);
	add_child(main);

	// Row 1: what am I editing?
	HBoxContainer *top = memnew(HBoxContainer);
	main->add_child(top);
	Label *l = memnew(Label);
	l->set_text(TTR("Cutscene player:"));
	top->add_child(l);
	player_picker = memnew(OptionButton);
	player_picker->set_custom_minimum_size(Size2(220, 0));
	player_picker->set_tooltip_text(TTR("Which CutscenePlayer node of the open scene to edit."));
	player_picker->connect(SceneStringName(item_selected), callable_mp(this, &CutsceneStudioDock::_select_player));
	top->add_child(player_picker);
	refresh_button = memnew(Button);
	refresh_button->set_text(TTR("Refresh"));
	refresh_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_refresh_players));
	top->add_child(refresh_button);
	new_timeline_button = memnew(Button);
	new_timeline_button->set_text(TTR("New Timeline"));
	new_timeline_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_new_timeline));
	top->add_child(new_timeline_button);
	top->add_child(memnew(VSeparator));
	play_button = memnew(Button);
	play_button->set_text(TTR("Play"));
	play_button->set_tooltip_text(TTR("Preview from the playhead (Space). Previews change the open scene temporarily; Stop puts everything back."));
	play_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_play_pause));
	top->add_child(play_button);
	stop_button = memnew(Button);
	stop_button->set_text(TTR("Stop"));
	stop_button->set_tooltip_text(TTR("Stop, go back to the start and restore the scene."));
	stop_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_stop));
	top->add_child(stop_button);
	time_label = memnew(Label);
	time_label->set_text("00:00.00");
	top->add_child(time_label);

	// Row 2: edit tools.
	HBoxContainer *tools = memnew(HBoxContainer);
	main->add_child(tools);
	add_menu = memnew(MenuButton);
	add_menu->set_text(TTR("Add Clip"));
	add_menu->set_flat(false);
	add_menu->set_tooltip_text(TTR("Add a clip at the playhead. The node selected in the scene tree becomes its target."));
	PopupMenu *pm = add_menu->get_popup();
	pm->add_item(TTR("Animate Property (move, rotate, fade...)"), CutsceneClip::KIND_PROPERTY);
	pm->add_item(TTR("Text / Subtitle"), CutsceneClip::KIND_TEXT);
	pm->add_item(TTR("Audio"), CutsceneClip::KIND_AUDIO);
	pm->add_item(TTR("Camera Cut"), CutsceneClip::KIND_CAMERA_CUT);
	pm->add_item(TTR("Call Method"), CutsceneClip::KIND_CALL);
	pm->add_item(TTR("Play Animation"), CutsceneClip::KIND_ANIMATION);
	pm->connect(SceneStringName(id_pressed), callable_mp(this, &CutsceneStudioDock::_add_clip));
	tools->add_child(add_menu);
	tools->add_child(memnew(VSeparator));
	split_button = memnew(Button);
	split_button->set_text(TTR("Split"));
	split_button->set_tooltip_text(TTR("Cut the selected clip at the playhead (S)."));
	split_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_split));
	tools->add_child(split_button);
	duplicate_button = memnew(Button);
	duplicate_button->set_text(TTR("Duplicate"));
	duplicate_button->set_tooltip_text(TTR("Copy the selected clip right after itself (D)."));
	duplicate_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_duplicate));
	tools->add_child(duplicate_button);
	delete_button = memnew(Button);
	delete_button->set_text(TTR("Delete"));
	delete_button->set_tooltip_text(TTR("Remove the selected clip (Del)."));
	delete_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_delete).bind(false));
	tools->add_child(delete_button);
	ripple_button = memnew(Button);
	ripple_button->set_text(TTR("Delete + Close Gap"));
	ripple_button->set_tooltip_text(TTR("Remove the clip and slide later clips on its track back to fill the space (Shift+Del)."));
	ripple_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_delete).bind(true));
	tools->add_child(ripple_button);
	tools->add_child(memnew(VSeparator));
	snap_check = memnew(CheckButton);
	snap_check->set_text(TTR("Snap"));
	snap_check->set_pressed(true);
	snap_check->set_tooltip_text(TTR("Clips stick to other clips, the playhead and the start."));
	snap_check->connect(SceneStringName(toggled), callable_mp(this, &CutsceneStudioDock::_on_snap_toggled));
	tools->add_child(snap_check);
	Control *spacer = memnew(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	tools->add_child(spacer);
	l = memnew(Label);
	l->set_text(TTR("Zoom"));
	tools->add_child(l);
	zoom_slider = memnew(HSlider);
	zoom_slider->set_min(8);
	zoom_slider->set_max(400);
	zoom_slider->set_value(90);
	zoom_slider->set_custom_minimum_size(Size2(140, 0));
	zoom_slider->connect(SceneStringName(value_changed), callable_mp(this, &CutsceneStudioDock::_on_zoom_changed));
	tools->add_child(zoom_slider);
	fit_button = memnew(Button);
	fit_button->set_text(TTR("Fit"));
	fit_button->set_tooltip_text(TTR("Zoom so the whole cutscene is visible."));
	fit_button->connect(SceneStringName(pressed), callable_mp(this, &CutsceneStudioDock::_on_zoom_fit));
	tools->add_child(fit_button);

	// The timeline itself.
	scroll = memnew(ScrollContainer);
	scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	main->add_child(scroll);
	view = memnew(CutsceneTimelineView);
	view->set_h_size_flags(SIZE_EXPAND_FILL);
	view->set_focus_mode(FOCUS_ALL);
	view->connect("playhead_changed", callable_mp(this, &CutsceneStudioDock::_on_playhead_changed));
	view->connect("selection_changed", callable_mp(this, &CutsceneStudioDock::_on_selection_changed));
	view->connect("edit_started", callable_mp(this, &CutsceneStudioDock::_begin_edit));
	view->connect("edit_finished", callable_mp(this, &CutsceneStudioDock::_on_edit_finished));
	view->connect("action_requested", callable_mp(this, &CutsceneStudioDock::_on_action));
	scroll->add_child(view);

	status = memnew(Label);
	status->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	main->add_child(status);

	_update_buttons();
	_update_status();
}
