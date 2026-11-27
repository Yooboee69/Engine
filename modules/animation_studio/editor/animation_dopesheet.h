/**************************************************************************/
/*  animation_dopesheet.h                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "../dopesheet_core.h"

#include "scene/gui/control.h"
#include "scene/resources/animation.h"

#include <vector>

// The key grid of the Animation Studio: one row per track, a diamond per key, a ruler and a
// playhead. It is a view: it never edits the Animation. Drags and shortcuts are reported through
// signals so the owner can apply them as undoable actions.
class AnimationDopesheet : public Control {
	GDCLASS(AnimationDopesheet, Control);

	enum DragMode {
		DRAG_NONE,
		DRAG_KEYS,
		DRAG_BOX,
		DRAG_SCRUB,
		DRAG_PAN,
	};

	Ref<Animation> animation;
	DopesheetCore::ViewMap view;
	double playhead = 0.0;
	double fps = 30.0;
	bool snap = true;
	int active_track = -1;
	std::vector<DopesheetCore::KeyRef> selected;

	DragMode drag = DRAG_NONE;
	double press_time = 0.0; // time under the mouse when a key drag began
	double drag_delta = 0.0; // snapped + clamped shift that a release would apply
	Point2 box_from;
	Point2 box_to;
	bool box_additive = false;
	Point2 pan_from;
	double pan_scroll = 0.0;

	bool _is_selected(const DopesheetCore::KeyRef &p_key) const;
	bool _key_at(const Point2 &p_pos, DopesheetCore::KeyRef *r_key) const;
	int _y_to_track(float p_y) const;
	float _track_y(int p_track) const;
	String _fit_text(const Ref<Font> &p_font, int p_size, const String &p_text, float p_width) const;
	void _update_min_size();
	void _on_animation_changed();
	void _prune_selection();
	static Color _track_color(Animation::TrackType p_type);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static constexpr float HEADER_WIDTH = 210.0f;
	static constexpr float RULER_HEIGHT = 28.0f;
	static constexpr float ROW_HEIGHT = 26.0f;
	static constexpr float KEY_RADIUS = 7.0f;

	virtual void gui_input(const Ref<InputEvent> &p_event) override;

	void set_animation(const Ref<Animation> &p_animation);
	Ref<Animation> get_animation() const { return animation; }
	void set_playhead(double p_time);
	double get_playhead() const { return playhead; }
	void set_fps(double p_fps);
	void set_snap(bool p_enabled) { snap = p_enabled; }
	void set_zoom(double p_pixels_per_second);
	double get_zoom() const { return view.pps; }
	void zoom_to_fit();
	void set_active_track(int p_track);
	int get_active_track() const { return active_track; }

	std::vector<DopesheetCore::KeyRef> collect_keys() const;
	const std::vector<DopesheetCore::KeyRef> &get_selection() const { return selected; }
	void set_selection(const std::vector<DopesheetCore::KeyRef> &p_selection);
	void select_all();
	void clear_selection();
};
