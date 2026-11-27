/**************************************************************************/
/*  rewind_recorder.h                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "debug_core.h"

#include "core/object/class_db.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "scene/main/node.h"

class RewindRecorder : public Node {
	GDCLASS(RewindRecorder, Node);

	struct Watch {
		NodePath path;
		StringName property;
	};

	struct Snapshot {
		uint64_t tick = 0;
		Vector<Variant> values;
	};

	Vector<Watch> watches;
	vxdbg::Ring<Snapshot> history;
	int max_snapshots = 900;
	int capture_interval = 2;
	bool recording = true;
	int frame_counter = 0;
	uint64_t tick_counter = 0; // Recorded physics steps; paused or scrubbed time does not count.
	int scrub_index = -1; // -1 = live

	Node *_resolve(const NodePath &p_path) const;
	void _capture();
	void _apply(int p_index);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_max_snapshots(int p_max);
	int get_max_snapshots() const { return max_snapshots; }
	void set_capture_interval(int p_frames);
	int get_capture_interval() const { return capture_interval; }
	void set_recording(bool p_enable);
	bool is_recording() const { return recording; }

	void watch(const NodePath &p_path, const StringName &p_property);
	void watch_node(Node *p_node, const StringName &p_property);
	void unwatch(const NodePath &p_path, const StringName &p_property);
	void clear_watches();
	Array get_watches() const;
	Dictionary get_watch_values() const;

	int get_snapshot_count() const { return (int)history.size(); }
	int get_scrub_index() const { return scrub_index; }
	bool is_scrubbing() const { return scrub_index >= 0; }
	double get_snapshot_age_seconds(int p_index) const;
	void scrub_to(int p_index);
	void scrub_by(int p_delta);
	void go_live();
	void resume_here();
	void clear_history();

	RewindRecorder();
};
