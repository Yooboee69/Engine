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
#include "editor/animation_dopesheet.h"
#include "editor/animation_studio_window.h"
#include "editor/animation_studio_plugin.h"
#include "editor/plugins/editor_plugin.h"
#endif

void initialize_animation_studio_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		GDREGISTER_INTERNAL_CLASS(AnimationDopesheet);
		GDREGISTER_INTERNAL_CLASS(AnimationStudioWindow);
		GDREGISTER_INTERNAL_CLASS(StudioLaunchButton);
		GDREGISTER_INTERNAL_CLASS(AnimationStudioPlugin);
		EditorPlugins::add_by_type<AnimationStudioPlugin>();
	}
#endif
}

void uninitialize_animation_studio_module(ModuleInitializationLevel p_level) {
	// Nothing to do here.
}
