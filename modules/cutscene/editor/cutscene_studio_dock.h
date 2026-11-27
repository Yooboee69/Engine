/**************************************************************************/
/*  cutscene_studio_dock.h                                                */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "../cutscene_player.h"
#include "cutscene_timeline_view.h"

#include "editor/docks/editor_dock.h"

class Button;
class CheckButton;
class HSlider;
class Label;
class MenuButton;
class OptionButton;
class ScrollContainer;

// The "Cutscene" main screen: pick a CutscenePlayer from the open scene, then arrange clips on a
// timeline like in a video editor. Every edit is an undoable action.
class CutsceneStudioDock : public EditorDock {
	GDCLASS(CutsceneStudioDock, EditorDock);

	OptionButton *player_picker = nullptr;
	Button *refresh_button = nullptr;
	Button *new_timeline_button = nullptr;
	Button *play_button = nullptr;
	Button *stop_button = nullptr;
	Label *time_label = nullptr;
	MenuButton *add_menu = nullptr;
	Button *split_button = nullptr;
	Button *duplicate_button = nullptr;
	Button *delete_button = nullptr;
	Button *ripple_button = nullptr;
	CheckButton *snap_check = nullptr;
	HSlider *zoom_slider = nullptr;
	Button *fit_button = nullptr;
	ScrollContainer *scroll = nullptr;
	CutsceneTimelineView *view = nullptr;
	Label *status = nullptr;

	ObjectID player_id;
	Ref<CutsceneTimeline> timeline;
	Array edit_before;

	CutscenePlayer *_get_player() const;
	void _collect_players(Node *p_node, Node *p_root, Vector<Node *> &r_out) const;
	void _refresh_players();
	void _select_player(int p_index);
	void _new_timeline();
	void _update_buttons();
	void _update_status();
	void _update_time_label(double p_time);

	void _begin_edit();
	void _commit(const String &p_name);
	void _add_clip(int p_kind);
	void _split();
	void _duplicate();
	void _delete(bool p_ripple);
	void _play_pause();
	void _stop();
	void _on_action(const String &p_action);
	void _on_selection_changed(int p_index);
	void _on_playhead_changed(double p_time);
	void _on_edit_finished();
	void _on_timeline_changed();
	void _on_zoom_changed(double p_value);
	void _on_snap_toggled(bool p_on);
	void _on_zoom_fit();
	void _restore_preview();

protected:
	void _notification(int p_what);

public:
	CutsceneStudioDock();
};
