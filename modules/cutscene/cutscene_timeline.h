/**************************************************************************/
/*  cutscene_timeline.h                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "cutscene_clip.h"

#include "core/io/resource.h"
#include "core/object/class_db.h"
#include "scene/main/node.h"
#include "scene/resources/animation.h"

// An ordered set of clips on numbered tracks. Editing rules live in timeline_core.h; compile()
// turns the clips into a regular Animation that an AnimationPlayer can run.
class CutsceneTimeline : public Resource {
	GDCLASS(CutsceneTimeline, Resource);

	Vector<Ref<CutsceneClip>> clips;
	int min_tracks = 4;

	void _on_clip_changed();
	void _connect_clip(const Ref<CutsceneClip> &p_clip);
	void _disconnect_clip(const Ref<CutsceneClip> &p_clip);
	void _apply(const void *p_core_clips); // std::vector<TimelineCore::Clip> *

protected:
	static void _bind_methods();

public:
	void set_clips(const Array &p_clips);
	Array get_clips() const;
	void set_min_tracks(int p_tracks);
	int get_min_tracks() const { return min_tracks; }

	int add_clip(const Ref<CutsceneClip> &p_clip);
	void remove_clip(int p_index);
	int get_clip_count() const { return clips.size(); }
	Ref<CutsceneClip> get_clip(int p_index) const;
	int get_track_count() const;
	double get_duration() const;
	Array get_clips_at(double p_time) const;

	double move_clip(int p_index, double p_start, int p_track, double p_snap_threshold = 0.0, double p_playhead = -1.0);
	double trim_clip_start(int p_index, double p_start, double p_snap_threshold = 0.0, double p_playhead = -1.0);
	void trim_clip_end(int p_index, double p_end, double p_snap_threshold = 0.0, double p_playhead = -1.0);
	int split_clip(int p_index, double p_time);
	int duplicate_clip(int p_index);
	void ripple_delete_clip(int p_index);

	Array create_snapshot() const;
	void restore_snapshot(const Array &p_snapshot);

	Ref<Animation> compile() const;
	PackedStringArray validate(Node *p_root) const;
};
