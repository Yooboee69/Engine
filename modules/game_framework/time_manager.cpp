/**************************************************************************/
/*  time_manager.cpp                                                      */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "time_manager.h"

#include "framework_core.h"

#include "core/config/engine.h"
#include "core/os/os.h"

TimeManager::TimeManager() {
	// Effects are measured in real time and must keep running while the tree is paused.
	set_process_mode(PROCESS_MODE_ALWAYS);
}

void TimeManager::set_base_time_scale(double p_scale) {
	base_time_scale = MAX(0.0, p_scale);
	_apply();
}

double TimeManager::_compute_scale() const {
	double lowest = 1.0;
	for (const Effect &e : effects) {
		lowest = MIN(lowest, FrameworkCore::effect_scale(e.scale, e.remaining, e.fade_out));
	}
	return base_time_scale * lowest;
}

void TimeManager::_apply() {
	if (!is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const double s = _compute_scale();
	if (s != applied_scale) {
		applied_scale = s;
		Engine::get_singleton()->set_time_scale(s);
	}
}

int TimeManager::slow_motion(double p_scale, double p_duration, double p_fade_out) {
	ERR_FAIL_COND_V_MSG(p_duration <= 0.0, -1, "TimeManager: duration must be greater than zero.");
	Effect e;
	e.id = next_id++;
	e.scale = CLAMP(p_scale, 0.0, 1.0);
	e.remaining = p_duration;
	e.fade_out = CLAMP(p_fade_out, 0.0, p_duration);
	effects.push_back(e);
	_apply();
	emit_signal(SNAME("effect_started"), e.id);
	return e.id;
}

int TimeManager::hit_stop(double p_duration, double p_scale) {
	return slow_motion(p_scale, p_duration, 0.0);
}

bool TimeManager::is_effect_active(int p_id) const {
	for (const Effect &e : effects) {
		if (e.id == p_id) {
			return true;
		}
	}
	return false;
}

void TimeManager::cancel_effect(int p_id) {
	for (uint32_t i = 0; i < effects.size(); i++) {
		if (effects[i].id == p_id) {
			effects.remove_at(i);
			_apply();
			emit_signal(SNAME("effect_finished"), p_id);
			return;
		}
	}
}

void TimeManager::cancel_all_effects() {
	LocalVector<int> ids;
	for (const Effect &e : effects) {
		ids.push_back(e.id);
	}
	effects.clear();
	_apply();
	for (int id : ids) {
		emit_signal(SNAME("effect_finished"), id);
	}
}

void TimeManager::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			last_ticks = OS::get_singleton()->get_ticks_usec();
			applied_scale = Engine::get_singleton()->get_time_scale();
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_process(true);
			}
		} break;
		case NOTIFICATION_PROCESS: {
			const uint64_t now = OS::get_singleton()->get_ticks_usec();
			const double dt = (double)(now - last_ticks) / 1000000.0;
			last_ticks = now;
			LocalVector<int> finished;
			for (uint32_t i = 0; i < effects.size();) {
				effects[i].remaining -= dt;
				if (effects[i].remaining <= 0.0) {
					finished.push_back(effects[i].id);
					effects.remove_at(i);
				} else {
					i++;
				}
			}
			_apply();
			for (int id : finished) {
				emit_signal(SNAME("effect_finished"), id);
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				effects.clear();
				Engine::get_singleton()->set_time_scale(1.0);
				applied_scale = 1.0;
			}
		} break;
	}
}

void TimeManager::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_base_time_scale", "scale"), &TimeManager::set_base_time_scale);
	ClassDB::bind_method(D_METHOD("get_base_time_scale"), &TimeManager::get_base_time_scale);
	ClassDB::bind_method(D_METHOD("get_effective_time_scale"), &TimeManager::get_effective_time_scale);
	ClassDB::bind_method(D_METHOD("slow_motion", "scale", "duration", "fade_out"), &TimeManager::slow_motion, DEFVAL(0.15));
	ClassDB::bind_method(D_METHOD("hit_stop", "duration", "scale"), &TimeManager::hit_stop, DEFVAL(0.02));
	ClassDB::bind_method(D_METHOD("is_effect_active", "id"), &TimeManager::is_effect_active);
	ClassDB::bind_method(D_METHOD("cancel_effect", "id"), &TimeManager::cancel_effect);
	ClassDB::bind_method(D_METHOD("cancel_all_effects"), &TimeManager::cancel_all_effects);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "base_time_scale", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_base_time_scale", "get_base_time_scale");

	ADD_SIGNAL(MethodInfo("effect_started", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("effect_finished", PropertyInfo(Variant::INT, "id")));
}
