/**************************************************************************/
/*  debug_overlay.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "core/object/class_db.h"
#include "scene/gui/control.h"

class DebugOverlay : public Control {
	GDCLASS(DebugOverlay, Control);

	bool hotkeys_enabled = true;
	bool show_graph = true;
	bool show_counters = true;
	float ui_scale = 1.0f;
	float panel_opacity = 0.65f;
	int toggle_key = 0;
	int pause_key = 0;
	int step_key = 0;
	int time_scale_key = 0;
	int scrub_back_key = 0;
	int scrub_forward_key = 0;

	void _draw_overlay();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	virtual void input(const Ref<InputEvent> &p_event) override;

	void set_hotkeys_enabled(bool p_enable) { hotkeys_enabled = p_enable; }
	bool are_hotkeys_enabled() const { return hotkeys_enabled; }
	void set_show_graph(bool p_show);
	bool get_show_graph() const { return show_graph; }
	void set_show_counters(bool p_show);
	bool get_show_counters() const { return show_counters; }
	void set_ui_scale(float p_scale);
	float get_ui_scale() const { return ui_scale; }
	void set_panel_opacity(float p_opacity);
	float get_panel_opacity() const { return panel_opacity; }

	void set_toggle_key(int p_key) { toggle_key = p_key; }
	int get_toggle_key() const { return toggle_key; }
	void set_pause_key(int p_key) { pause_key = p_key; }
	int get_pause_key() const { return pause_key; }
	void set_step_key(int p_key) { step_key = p_key; }
	int get_step_key() const { return step_key; }
	void set_time_scale_key(int p_key) { time_scale_key = p_key; }
	int get_time_scale_key() const { return time_scale_key; }
	void set_scrub_back_key(int p_key) { scrub_back_key = p_key; }
	int get_scrub_back_key() const { return scrub_back_key; }
	void set_scrub_forward_key(int p_key) { scrub_forward_key = p_key; }
	int get_scrub_forward_key() const { return scrub_forward_key; }

	DebugOverlay();
};
