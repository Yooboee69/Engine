/**************************************************************************/
/*  simulation_clock.cpp                                                  */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "simulation_clock.h"

void SimulationClock::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_step_seconds", "seconds"), &SimulationClock::set_step_seconds);
	ClassDB::bind_method(D_METHOD("get_step_seconds"), &SimulationClock::get_step_seconds);
	ClassDB::bind_method(D_METHOD("set_time_scale", "scale"), &SimulationClock::set_time_scale);
	ClassDB::bind_method(D_METHOD("get_time_scale"), &SimulationClock::get_time_scale);
	ClassDB::bind_method(D_METHOD("set_max_substeps", "max"), &SimulationClock::set_max_substeps);
	ClassDB::bind_method(D_METHOD("get_max_substeps"), &SimulationClock::get_max_substeps);
	ClassDB::bind_method(D_METHOD("set_paused", "paused"), &SimulationClock::set_paused);
	ClassDB::bind_method(D_METHOD("is_paused"), &SimulationClock::is_paused);

	ClassDB::bind_method(D_METHOD("advance", "delta"), &SimulationClock::advance);
	ClassDB::bind_method(D_METHOD("request_step", "count"), &SimulationClock::request_step);
	ClassDB::bind_method(D_METHOD("get_tick_count"), &SimulationClock::get_tick_count);
	ClassDB::bind_method(D_METHOD("get_simulated_seconds"), &SimulationClock::get_simulated_seconds);
	ClassDB::bind_method(D_METHOD("get_dropped_seconds"), &SimulationClock::get_dropped_seconds);
	ClassDB::bind_method(D_METHOD("get_alpha"), &SimulationClock::get_alpha);
	ClassDB::bind_method(D_METHOD("reset"), &SimulationClock::reset);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "step_seconds", PROPERTY_HINT_RANGE, "0.0001,1,0.0001,or_greater,suffix:s"), "set_step_seconds", "get_step_seconds");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_scale", PROPERTY_HINT_RANGE, "0,100,0.01"), "set_time_scale", "get_time_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_substeps", PROPERTY_HINT_RANGE, "1,1000,1,or_greater"), "set_max_substeps", "get_max_substeps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "paused"), "set_paused", "is_paused");
}
