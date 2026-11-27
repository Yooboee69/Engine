/**************************************************************************/
/*  simulation_clock.h                                                    */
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
#include "core/object/ref_counted.h"

class SimulationClock : public RefCounted {
	GDCLASS(SimulationClock, RefCounted);

	vxdbg::FixedStepClock clock;

protected:
	static void _bind_methods();

public:
	void set_step_seconds(double p_seconds) { clock.set_step_seconds(p_seconds); }
	double get_step_seconds() const { return clock.step_seconds(); }
	void set_time_scale(double p_scale) { clock.set_time_scale(p_scale); }
	double get_time_scale() const { return clock.get_time_scale(); }
	void set_max_substeps(int p_max) { clock.set_max_substeps(p_max); }
	int get_max_substeps() const { return clock.get_max_substeps(); }
	void set_paused(bool p_paused) { clock.set_paused(p_paused); }
	bool is_paused() const { return clock.is_paused(); }

	int advance(double p_delta) { return clock.advance(p_delta); }
	void request_step(int p_count) { clock.request_step(p_count); }
	int64_t get_tick_count() const { return (int64_t)clock.tick_count(); }
	double get_simulated_seconds() const { return clock.simulated_seconds(); }
	double get_dropped_seconds() const { return clock.dropped_seconds(); }
	double get_alpha() const { return clock.alpha(); }
	void reset() { clock.reset(); }
};
