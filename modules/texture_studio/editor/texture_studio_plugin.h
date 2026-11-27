/**************************************************************************/
/*  texture_studio_plugin.h                                               */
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

class TextureStudioWindow;

// A title-bar button that picks its icon from the editor theme (so it follows light/dark themes).
class TextureStudioLaunchButton : public Button {
	GDCLASS(TextureStudioLaunchButton, Button);

	StringName icon_name;

protected:
	void _notification(int p_what);

public:
	void set_icon_name(const StringName &p_name);
};

// Adds a "Textures" button to the editor title bar. Pressing it opens the Texture Studio window.
class TextureStudioPlugin : public EditorPlugin {
	GDCLASS(TextureStudioPlugin, EditorPlugin);

	TextureStudioWindow *window = nullptr;
	TextureStudioLaunchButton *launch_button = nullptr;

	void _open();

public:
	virtual String get_plugin_name() const override { return "TextureStudio"; }
	virtual bool handles(Object *p_object) const override { return false; }

	TextureStudioPlugin();
};
