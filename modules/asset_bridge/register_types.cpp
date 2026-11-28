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

#include "core/object/class_db.h"

#ifdef TOOLS_ENABLED
#include "editor/import_hub_window.h"
#include "editor/import_hub_plugin.h"
#include "editor/plugins/editor_plugin.h"
#endif

void initialize_asset_bridge_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		GDREGISTER_INTERNAL_CLASS(ImportHubWindow);
		GDREGISTER_INTERNAL_CLASS(ImportHubLaunchButton);
		GDREGISTER_INTERNAL_CLASS(ImportHubPlugin);
		EditorPlugins::add_by_type<ImportHubPlugin>();
	}
#endif
}

void uninitialize_asset_bridge_module(ModuleInitializationLevel p_level) {
	// Nothing to do here.
}
