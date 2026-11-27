/**************************************************************************/
/*  animation_studio_plugin.cpp                                           */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "animation_studio_plugin.h"

#include "animation_studio_window.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "scene/scene_string_names.h"

void StudioLaunchButton::set_icon_name(const StringName &p_name) {
	icon_name = p_name;
	if (is_inside_tree()) {
		set_button_icon(get_editor_theme_icon(icon_name));
	}
}

void StudioLaunchButton::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
		case NOTIFICATION_THEME_CHANGED: {
			if (icon_name != StringName()) {
				set_button_icon(get_editor_theme_icon(icon_name));
			}
		} break;
	}
}

void AnimationStudioPlugin::_open() {
	if (window->is_visible()) {
		window->move_to_foreground();
		window->grab_focus();
	} else {
		window->popup_centered_ratio(0.85);
	}
}

AnimationStudioPlugin::AnimationStudioPlugin() {
	window = memnew(AnimationStudioWindow);
	EditorNode::get_singleton()->get_gui_base()->add_child(window);

	launch_button = memnew(StudioLaunchButton);
	launch_button->set_text(TTR("Animation"));
	launch_button->set_icon_name("Animation");
	launch_button->set_flat(true);
	launch_button->set_tooltip_text(TTR("Open the Animation Studio: a separate window for keying and arranging animations."));
	launch_button->connect(SceneStringName(pressed), callable_mp(this, &AnimationStudioPlugin::_open));
	add_control_to_container(EditorPlugin::CONTAINER_TOOLBAR, launch_button);
}
