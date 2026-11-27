/**************************************************************************/
/*  register_types.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "register_types.h"

#include "debug_overlay.h"
#include "input_recorder.h"
#include "performance_monitor.h"
#include "rewind_recorder.h"
#include "simulation_clock.h"
#include "simulation_controller.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/main/scene_tree.h"

static SimulationController *simulation_controller = nullptr;

void initialize_sim_debug_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(PerformanceMonitor);
	GDREGISTER_CLASS(InputRecorder);
	GDREGISTER_CLASS(RewindRecorder);
	GDREGISTER_CLASS(DebugOverlay);
	GDREGISTER_CLASS(SimulationClock);
	GDREGISTER_CLASS(SimulationController);

	simulation_controller = memnew(SimulationController);
	Engine::get_singleton()->add_singleton(Engine::Singleton("SimulationController", simulation_controller));

	// Lets the controller start from project settings once the scene tree is running.
	SceneTree::add_idle_callback(&SimulationController::boot_callback);
}

void uninitialize_sim_debug_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	Engine::get_singleton()->remove_singleton("SimulationController");
	memdelete(simulation_controller);
	simulation_controller = nullptr;
}
