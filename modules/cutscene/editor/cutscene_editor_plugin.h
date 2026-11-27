/**************************************************************************/
/*  cutscene_editor_plugin.h                                              */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "editor/plugins/editor_plugin.h"

class CutsceneStudioDock;

class CutsceneEditorPlugin : public EditorPlugin {
	GDCLASS(CutsceneEditorPlugin, EditorPlugin);

	CutsceneStudioDock *dock = nullptr;

public:
	virtual String get_plugin_name() const override { return "Cutscene"; }
	virtual bool handles(Object *p_object) const override { return false; }

	CutsceneEditorPlugin();
};
