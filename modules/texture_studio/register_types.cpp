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
#include "editor/plugins/editor_plugin.h"
#include "editor/texture_canvas.h"
#include "editor/texture_studio_window.h"
#include "editor/texture_studio_plugin.h"
#endif

void initialize_texture_studio_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		GDREGISTER_INTERNAL_CLASS(TextureCanvas);
		GDREGISTER_INTERNAL_CLASS(TextureStudioWindow);
		GDREGISTER_INTERNAL_CLASS(TextureStudioLaunchButton);
		GDREGISTER_INTERNAL_CLASS(TextureStudioPlugin);
		EditorPlugins::add_by_type<TextureStudioPlugin>();
	}
#endif
}

void uninitialize_texture_studio_module(ModuleInitializationLevel p_level) {
	// Nothing to do here.
}
