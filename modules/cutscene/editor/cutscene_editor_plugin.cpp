/**************************************************************************/
/*  cutscene_editor_plugin.cpp                                            */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "cutscene_editor_plugin.h"

#include "cutscene_studio_dock.h"

#include "editor/docks/editor_dock_manager.h"

CutsceneEditorPlugin::CutsceneEditorPlugin() {
	dock = memnew(CutsceneStudioDock);
	EditorDockManager::get_singleton()->add_dock(dock);
}
