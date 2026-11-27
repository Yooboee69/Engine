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

#include "attribute_set.h"
#include "debug_console.h"
#include "event_bus.h"
#include "node_pool.h"
#include "save_system.h"
#include "time_manager.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

static EventBus *event_bus = nullptr;
static SaveSystem *save_system = nullptr;
static DebugConsole *debug_console = nullptr;

void initialize_game_framework_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(EventBus);
	GDREGISTER_CLASS(SaveSystem);
	GDREGISTER_CLASS(DebugConsole);
	GDREGISTER_CLASS(NodePool);
	GDREGISTER_CLASS(TimeManager);
	GDREGISTER_CLASS(AttributeSet);

	event_bus = memnew(EventBus);
	save_system = memnew(SaveSystem);
	debug_console = memnew(DebugConsole);
	Engine::get_singleton()->add_singleton(Engine::Singleton("EventBus", event_bus));
	Engine::get_singleton()->add_singleton(Engine::Singleton("SaveSystem", save_system));
	Engine::get_singleton()->add_singleton(Engine::Singleton("DebugConsole", debug_console));
}

void uninitialize_game_framework_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	Engine::get_singleton()->remove_singleton("EventBus");
	Engine::get_singleton()->remove_singleton("SaveSystem");
	Engine::get_singleton()->remove_singleton("DebugConsole");
	memdelete(event_bus);
	memdelete(save_system);
	memdelete(debug_console);
	event_bus = nullptr;
	save_system = nullptr;
	debug_console = nullptr;
}
