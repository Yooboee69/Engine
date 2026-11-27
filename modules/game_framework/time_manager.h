/**************************************************************************/
/*  time_manager.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "core/object/class_db.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"

class TimeManager : public Node {
	GDCLASS(TimeManager, Node);

	struct Effect {
		int id = 0;
		double scale = 1.0;
		double remaining = 0.0;
		double fade_out = 0.0;
	};

	LocalVector<Effect> effects;
	double base_time_scale = 1.0;
	int next_id = 1;
	uint64_t last_ticks = 0;
	double applied_scale = 1.0;

	double _compute_scale() const;
	void _apply();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_base_time_scale(double p_scale);
	double get_base_time_scale() const { return base_time_scale; }
	double get_effective_time_scale() const { return _compute_scale(); }

	int slow_motion(double p_scale, double p_duration, double p_fade_out = 0.15);
	int hit_stop(double p_duration, double p_scale = 0.02);
	bool is_effect_active(int p_id) const;
	void cancel_effect(int p_id);
	void cancel_all_effects();

	TimeManager();
};
