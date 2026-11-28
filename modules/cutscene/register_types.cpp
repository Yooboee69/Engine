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

#include "cutscene_clip.h"
#include "cutscene_player.h"
#include "cutscene_timeline.h"

#include "core/object/class_db.h"

#ifdef TOOLS_ENABLED
#include "editor/cutscene_studio_dock.h"
#include "editor/cutscene_timeline_view.h"
#include "editor/cutscene_editor_plugin.h"
#include "editor/plugins/editor_plugin.h"
#endif

void initialize_cutscene_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		GDREGISTER_CLASS(CutsceneClip);
		GDREGISTER_CLASS(CutsceneTimeline);
		GDREGISTER_CLASS(CutscenePlayer);
	}
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		GDREGISTER_INTERNAL_CLASS(CutsceneTimelineView);
		GDREGISTER_INTERNAL_CLASS(CutsceneStudioDock);
		GDREGISTER_INTERNAL_CLASS(CutsceneEditorPlugin);
		EditorPlugins::add_by_type<CutsceneEditorPlugin>();
	}
#endif
}

void uninitialize_cutscene_module(ModuleInitializationLevel p_level) {
	// Nothing to do here.
}
