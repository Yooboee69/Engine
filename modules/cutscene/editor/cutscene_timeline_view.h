/**************************************************************************/
/*  cutscene_timeline_view.h                                              */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "../cutscene_timeline.h"

#include "scene/gui/control.h"

// The CapCut-style timeline: ruler, track lanes, colored clips you can drag, trim from either edge,
// select and scrub with a playhead. Pure view: it edits the timeline through its API and tells the
// owner what happened via signals (so the owner can record undo steps).
class CutsceneTimelineView : public Control {
	GDCLASS(CutsceneTimelineView, Control);

	enum DragMode {
		DRAG_NONE,
		DRAG_MOVE,
		DRAG_TRIM_START,
		DRAG_TRIM_END,
		DRAG_SCRUB,
		DRAG_PAN,
	};

	Ref<CutsceneTimeline> timeline;
	double playhead = 0.0;
	double pixels_per_second = 90.0;
	double scroll = 0.0; // seconds at the left edge of the lanes
	int selected = -1;
	bool snap = true;

	DragMode drag = DRAG_NONE;
	double grab_offset = 0.0;
	Vector2 pan_from;
	double pan_scroll = 0.0;
	bool drag_changed = false;

	int _clip_at(const Point2 &p_pos, DragMode *r_mode = nullptr) const;
	double _x_to_time(float p_x) const;
	float _time_to_x(double p_time) const;
	int _y_to_track(float p_y) const;
	Rect2 _clip_rect(int p_index) const;
	String _fit_text(const Ref<Font> &p_font, int p_size, const String &p_text, float p_width) const;
	void _update_min_size();
	void _on_timeline_changed();
	static Color _kind_color(CutsceneClip::Kind p_kind);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static constexpr float HEADER_WIDTH = 64.0f;
	static constexpr float RULER_HEIGHT = 26.0f;
	static constexpr float TRACK_HEIGHT = 38.0f;
	static constexpr float EDGE_GRAB = 7.0f;

	virtual void gui_input(const Ref<InputEvent> &p_event) override;

	void set_timeline(const Ref<CutsceneTimeline> &p_timeline);
	void set_playhead(double p_time);
	double get_playhead() const { return playhead; }
	void select(int p_index);
	int get_selected() const { return selected; }
	void set_snap(bool p_enabled) { snap = p_enabled; }
	void set_zoom(double p_pixels_per_second);
	double get_zoom() const { return pixels_per_second; }
	void zoom_to_fit();
};
