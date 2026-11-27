/**************************************************************************/
/*  cutscene_player.h                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "cutscene_timeline.h"

#include "core/object/class_db.h"
#include "scene/animation/animation_player.h"
#include "scene/main/node.h"

// Plays a CutsceneTimeline. The timeline is compiled into an Animation and run by an internal
// AnimationPlayer, so playback uses the engine's tested animation system.
class CutscenePlayer : public Node {
	GDCLASS(CutscenePlayer, Node);

	Ref<CutsceneTimeline> timeline;
	NodePath root_path = NodePath("..");
	bool autoplay = false;
	bool loop = false;
	double speed_scale = 1.0;

	AnimationPlayer *player = nullptr;
	bool dirty = true;
	bool finished_emitted = false;
	Array saved_state;

	void _on_timeline_changed();
	void _on_animation_finished(const StringName &p_name);
	bool _rebuild();
	Node *_get_root() const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_timeline(const Ref<CutsceneTimeline> &p_timeline);
	Ref<CutsceneTimeline> get_timeline() const { return timeline; }
	void set_root_path(const NodePath &p_path);
	NodePath get_root_path() const { return root_path; }
	void set_autoplay(bool p_enabled) { autoplay = p_enabled; }
	bool is_autoplay() const { return autoplay; }
	void set_loop(bool p_enabled);
	bool is_loop() const { return loop; }
	void set_speed_scale(double p_speed);
	double get_speed_scale() const { return speed_scale; }

	void play(bool p_from_start = true);
	void pause();
	void stop();
	void seek(double p_time, bool p_update = true);
	void skip_to_end();
	bool is_playing() const;
	double get_position() const;
	double get_duration() const;

	void capture_state();
	void restore_state();
	bool has_captured_state() const { return !saved_state.is_empty(); }
};
