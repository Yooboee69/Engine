/**************************************************************************/
/*  performance_monitor.h                                                 */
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
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"
#include "scene/main/node.h"

class PerformanceMonitor : public Node {
	GDCLASS(PerformanceMonitor, Node);

	vxdbg::FrameStats stats;
	uint64_t last_usec = 0;
	int spike_count = 0;
	int window_size = 300;
	double spike_multiplier = 2.5;
	double spike_min_ms = 20.0;
	bool register_editor_monitors = true;
	Vector<StringName> owned_monitors;

	double _monitor_value(int p_which) const;
	void _register_monitors();
	void _unregister_monitors();
	void _apply_rule();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_window_size(int p_size);
	int get_window_size() const { return window_size; }
	void set_spike_multiplier(double p_multiplier);
	double get_spike_multiplier() const { return spike_multiplier; }
	void set_spike_min_ms(double p_ms);
	double get_spike_min_ms() const { return spike_min_ms; }
	void set_register_editor_monitors(bool p_enable);
	bool get_register_editor_monitors() const { return register_editor_monitors; }

	Dictionary get_frame_stats() const;
	Dictionary get_counters() const;
	PackedFloat32Array get_frame_times_ms() const;
	double get_last_frame_ms() const;
	int get_spike_count() const { return spike_count; }
	void reset();

	PerformanceMonitor();
};
