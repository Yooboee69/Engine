/**************************************************************************/
/*  import_hub_plugin.h                                                   */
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
#include "scene/gui/button.h"

class ImportHubWindow;

// A title-bar button that picks its icon from the editor theme (so it follows light/dark themes).
class ImportHubLaunchButton : public Button {
	GDCLASS(ImportHubLaunchButton, Button);

	StringName icon_name;

protected:
	void _notification(int p_what);

public:
	void set_icon_name(const StringName &p_name);
};

// Adds an "Import Assets" button to the editor title bar. Pressing it opens the import window.
class ImportHubPlugin : public EditorPlugin {
	GDCLASS(ImportHubPlugin, EditorPlugin);

	ImportHubWindow *window = nullptr;
	ImportHubLaunchButton *launch_button = nullptr;

	void _open();

public:
	virtual String get_plugin_name() const override { return "AssetImportHub"; }
	virtual bool handles(Object *p_object) const override { return false; }

	ImportHubPlugin();
};
