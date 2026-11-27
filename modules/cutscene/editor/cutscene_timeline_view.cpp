/**************************************************************************/
/*  cutscene_timeline_view.cpp                                            */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "cutscene_timeline_view.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "scene/resources/font.h"

static const double MIN_ZOOM = 8.0;
static const double MAX_ZOOM = 600.0;

Color CutsceneTimelineView::_kind_color(CutsceneClip::Kind p_kind) {
	switch (p_kind) {
		case CutsceneClip::KIND_PROPERTY:
			return Color(0.25f, 0.52f, 0.96f);
		case CutsceneClip::KIND_TEXT:
			return Color(0.96f, 0.62f, 0.18f);
		case CutsceneClip::KIND_AUDIO:
			return Color(0.20f, 0.74f, 0.52f);
		case CutsceneClip::KIND_CAMERA_CUT:
			return Color(0.86f, 0.32f, 0.42f);
		case CutsceneClip::KIND_CALL:
			return Color(0.62f, 0.45f, 0.92f);
		case CutsceneClip::KIND_ANIMATION:
			return Color(0.20f, 0.72f, 0.82f);
	}
	return Color(0.5f, 0.5f, 0.5f);
}

double CutsceneTimelineView::_x_to_time(float p_x) const {
	return scroll + (p_x - HEADER_WIDTH) / pixels_per_second;
}

float CutsceneTimelineView::_time_to_x(double p_time) const {
	return (float)(HEADER_WIDTH + (p_time - scroll) * pixels_per_second);
}

int CutsceneTimelineView::_y_to_track(float p_y) const {
	return (int)Math::floor((p_y - RULER_HEIGHT) / TRACK_HEIGHT);
}

Rect2 CutsceneTimelineView::_clip_rect(int p_index) const {
	const Ref<CutsceneClip> c = timeline->get_clip(p_index);
	const float x0 = _time_to_x(c->get_start());
	const float x1 = _time_to_x(c->get_end());
	return Rect2(x0, RULER_HEIGHT + c->get_track() * TRACK_HEIGHT + 3, MAX(x1 - x0, 3.0f), TRACK_HEIGHT - 6);
}

int CutsceneTimelineView::_clip_at(const Point2 &p_pos, DragMode *r_mode) const {
	if (timeline.is_null()) {
		return -1;
	}
	// Later clips are drawn on top, so test from the end.
	for (int i = timeline->get_clip_count() - 1; i >= 0; i--) {
		const Rect2 r = _clip_rect(i);
		if (r.has_point(p_pos)) {
			if (r_mode) {
				const float edge = MIN(EDGE_GRAB, r.size.x * 0.33f);
				*r_mode = p_pos.x < r.position.x + edge ? DRAG_TRIM_START : (p_pos.x > r.position.x + r.size.x - edge ? DRAG_TRIM_END : DRAG_MOVE);
			}
			return i;
		}
	}
	return -1;
}

void CutsceneTimelineView::_update_min_size() {
	const int tracks = timeline.is_valid() ? timeline->get_track_count() : 4;
	set_custom_minimum_size(Size2(200, RULER_HEIGHT + tracks * TRACK_HEIGHT + 6));
}

void CutsceneTimelineView::_on_timeline_changed() {
	if (timeline.is_valid() && selected >= timeline->get_clip_count()) {
		selected = -1;
	}
	_update_min_size();
	queue_redraw();
}

void CutsceneTimelineView::set_timeline(const Ref<CutsceneTimeline> &p_timeline) {
	if (timeline.is_valid()) {
		timeline->disconnect_changed(callable_mp(this, &CutsceneTimelineView::_on_timeline_changed));
	}
	timeline = p_timeline;
	if (timeline.is_valid()) {
		timeline->connect_changed(callable_mp(this, &CutsceneTimelineView::_on_timeline_changed));
	}
	selected = -1;
	scroll = 0.0;
	_update_min_size();
	queue_redraw();
}

void CutsceneTimelineView::set_playhead(double p_time) {
	playhead = MAX(0.0, p_time);
	queue_redraw();
}

void CutsceneTimelineView::select(int p_index) {
	selected = p_index;
	queue_redraw();
}

void CutsceneTimelineView::set_zoom(double p_pixels_per_second) {
	pixels_per_second = CLAMP(p_pixels_per_second, MIN_ZOOM, MAX_ZOOM);
	queue_redraw();
}

void CutsceneTimelineView::zoom_to_fit() {
	const double dur = timeline.is_valid() ? MAX(timeline->get_duration(), 1.0) : 10.0;
	set_zoom((get_size().x - HEADER_WIDTH - 24.0f) / dur);
	scroll = 0.0;
	queue_redraw();
}

String CutsceneTimelineView::_fit_text(const Ref<Font> &p_font, int p_size, const String &p_text, float p_width) const {
	if (p_font->get_string_size(p_text, HORIZONTAL_ALIGNMENT_LEFT, -1, p_size).x <= p_width) {
		return p_text;
	}
	String t = p_text;
	while (t.length() > 1 && p_font->get_string_size(t + String::utf8("…"), HORIZONTAL_ALIGNMENT_LEFT, -1, p_size).x > p_width) {
		t = t.substr(0, t.length() - 1);
	}
	return p_width < 14 ? String() : t + String::utf8("…");
}

void CutsceneTimelineView::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_DRAW: {
			const Ref<Font> font = get_theme_default_font();
			const int fs = get_theme_default_font_size();
			const Size2 size = get_size();
			const int tracks = timeline.is_valid() ? timeline->get_track_count() : 4;
			const Color bg(0.09f, 0.09f, 0.11f), lane_a(0.12f, 0.12f, 0.145f), lane_b(0.105f, 0.105f, 0.13f);
			const Color text(0.82f, 0.84f, 0.9f), dim(0.5f, 0.52f, 0.6f);

			draw_rect(Rect2(Point2(), size), bg);
			// Track lanes and headers.
			for (int t = 0; t < tracks; t++) {
				const float y = RULER_HEIGHT + t * TRACK_HEIGHT;
				draw_rect(Rect2(HEADER_WIDTH, y, size.x - HEADER_WIDTH, TRACK_HEIGHT), t % 2 ? lane_b : lane_a);
			}

			// Ruler with adaptive tick spacing.
			draw_rect(Rect2(0, 0, size.x, RULER_HEIGHT), Color(0.07f, 0.07f, 0.09f));
			const double steps[] = { 0.05, 0.1, 0.25, 0.5, 1, 2, 5, 10, 30, 60, 300 };
			double step = 60;
			for (double s : steps) {
				if (s * pixels_per_second >= 70.0) {
					step = s;
					break;
				}
			}
			const double first = Math::floor(scroll / step) * step;
			for (double t = first; _time_to_x(t) < size.x; t += step) {
				const float x = _time_to_x(t);
				if (x < HEADER_WIDTH) {
					continue;
				}
				draw_line(Point2(x, RULER_HEIGHT - 8), Point2(x, RULER_HEIGHT), dim);
				draw_line(Point2(x, RULER_HEIGHT), Point2(x, size.y), Color(1, 1, 1, 0.04f));
				const int total = (int)Math::round(t * 100.0);
				draw_string(font, Point2(x + 4, RULER_HEIGHT - 10), vformat("%d:%02d.%02d", total / 6000, (total / 100) % 60, total % 100), HORIZONTAL_ALIGNMENT_LEFT, -1, fs - 2, dim);
			}

			// Clips.
			if (timeline.is_valid()) {
				for (int i = 0; i < timeline->get_clip_count(); i++) {
					const Ref<CutsceneClip> c = timeline->get_clip(i);
					const Rect2 r = _clip_rect(i);
					if (r.position.x + r.size.x < HEADER_WIDTH || r.position.x > size.x) {
						continue;
					}
					Rect2 vis = r;
					if (vis.position.x < HEADER_WIDTH) {
						vis.size.x -= HEADER_WIDTH - vis.position.x;
						vis.position.x = HEADER_WIDTH;
					}
					const Color col = _kind_color(c->get_kind());
					draw_rect(vis, col.darkened(0.15f));
					draw_rect(Rect2(vis.position, Size2(vis.size.x, 3)), col.lightened(0.25f));
					draw_rect(Rect2(vis.position.x, vis.position.y, 4, vis.size.y), col.lightened(0.1f)); // left trim grip
					draw_rect(Rect2(vis.position.x + vis.size.x - 4, vis.position.y, 4, vis.size.y), col.lightened(0.1f)); // right trim grip
					if (i == selected) {
						draw_rect(vis.grow(1), Color(1, 1, 1), false, 2.0f);
					}
					const String label = _fit_text(font, fs - 1, c->get_display_label(), vis.size.x - 14);
					if (!label.is_empty()) {
						draw_string(font, Point2(vis.position.x + 8, vis.position.y + vis.size.y * 0.5f + fs * 0.3f), label, HORIZONTAL_ALIGNMENT_LEFT, -1, fs - 1, Color(1, 1, 1, 0.95f));
					}
				}
			}

			// Playhead.
			const float px = _time_to_x(playhead);
			if (px >= HEADER_WIDTH) {
				const Color ph(1.0f, 0.32f, 0.36f);
				draw_line(Point2(px, 0), Point2(px, size.y), ph, 2.0f);
				Vector<Vector2> tri;
				tri.push_back(Vector2(px - 6, 0));
				tri.push_back(Vector2(px + 6, 0));
				tri.push_back(Vector2(px, 11));
				draw_colored_polygon(tri, ph);
			}
			// Header cover so clips scrolled left never show under the labels.
			draw_rect(Rect2(0, RULER_HEIGHT, HEADER_WIDTH, size.y - RULER_HEIGHT), Color(0.07f, 0.07f, 0.09f));
			for (int t = 0; t < tracks; t++) {
				const float y = RULER_HEIGHT + t * TRACK_HEIGHT;
				draw_string(font, Point2(10, y + TRACK_HEIGHT * 0.5f + fs * 0.35f), vformat(TTR("Track %d"), t + 1), HORIZONTAL_ALIGNMENT_LEFT, HEADER_WIDTH - 12, fs - 1, text);
			}
			if (timeline.is_valid() && timeline->get_clip_count() == 0) {
				draw_string(font, Point2(HEADER_WIDTH + 18, RULER_HEIGHT + TRACK_HEIGHT * 0.5f + fs * 0.35f), TTR("Empty timeline - use \"Add Clip\" above to start."), HORIZONTAL_ALIGNMENT_LEFT, -1, fs, dim);
			}
		} break;
		case NOTIFICATION_RESIZED: {
			queue_redraw();
		} break;
	}
}

void CutsceneTimelineView::gui_input(const Ref<InputEvent> &p_event) {
	if (timeline.is_null()) {
		return;
	}
	const double snap_threshold = snap ? 9.0 / pixels_per_second : 0.0;
	const Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid()) {
		const Point2 pos = mb->get_position();
		if (mb->is_pressed() && (mb->get_button_index() == MouseButton::WHEEL_UP || mb->get_button_index() == MouseButton::WHEEL_DOWN)) {
			const bool up = mb->get_button_index() == MouseButton::WHEEL_UP;
			if (mb->is_ctrl_pressed()) {
				const double anchor = _x_to_time(pos.x);
				set_zoom(pixels_per_second * (up ? 1.15 : 1.0 / 1.15));
				scroll = MAX(0.0, anchor - (pos.x - HEADER_WIDTH) / pixels_per_second);
			} else {
				scroll = MAX(0.0, scroll + (up ? -1 : 1) * 60.0 / pixels_per_second);
			}
			accept_event();
			queue_redraw();
			return;
		}
		if (mb->get_button_index() == MouseButton::MIDDLE) {
			if (mb->is_pressed()) {
				drag = DRAG_PAN;
				pan_from = pos;
				pan_scroll = scroll;
			} else if (drag == DRAG_PAN) {
				drag = DRAG_NONE;
			}
			accept_event();
			return;
		}
		if (mb->get_button_index() != MouseButton::LEFT) {
			return;
		}
		if (mb->is_pressed()) {
			grab_focus();
			drag_changed = false;
			if (pos.y < RULER_HEIGHT || pos.x < HEADER_WIDTH) {
				if (pos.x >= HEADER_WIDTH) {
					drag = DRAG_SCRUB;
					set_playhead(_x_to_time(pos.x));
					emit_signal(SNAME("playhead_changed"), playhead);
				}
				accept_event();
				return;
			}
			DragMode mode = DRAG_NONE;
			const int hit = _clip_at(pos, &mode);
			if (hit >= 0) {
				if (hit != selected) {
					selected = hit;
					emit_signal(SNAME("selection_changed"), selected);
				}
				drag = mode;
				grab_offset = _x_to_time(pos.x) - timeline->get_clip(hit)->get_start();
				emit_signal(SNAME("edit_started"));
			} else {
				if (selected != -1) {
					selected = -1;
					emit_signal(SNAME("selection_changed"), -1);
				}
				drag = DRAG_SCRUB;
				set_playhead(_x_to_time(pos.x));
				emit_signal(SNAME("playhead_changed"), playhead);
			}
			queue_redraw();
			accept_event();
		} else if (drag != DRAG_NONE) {
			const bool edited = drag_changed && (drag == DRAG_MOVE || drag == DRAG_TRIM_START || drag == DRAG_TRIM_END);
			drag = DRAG_NONE;
			if (edited) {
				emit_signal(SNAME("edit_finished"));
			}
			accept_event();
		}
		return;
	}

	const Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid()) {
		const Point2 pos = mm->get_position();
		switch (drag) {
			case DRAG_PAN: {
				scroll = MAX(0.0, pan_scroll - (pos.x - pan_from.x) / pixels_per_second);
				queue_redraw();
			} break;
			case DRAG_SCRUB: {
				set_playhead(_x_to_time(pos.x));
				emit_signal(SNAME("playhead_changed"), playhead);
			} break;
			case DRAG_MOVE: {
				if (selected >= 0) {
					const int track = CLAMP(_y_to_track(pos.y), 0, 31);
					timeline->move_clip(selected, _x_to_time(pos.x) - grab_offset, track, snap_threshold, playhead);
					drag_changed = true;
				}
			} break;
			case DRAG_TRIM_START: {
				if (selected >= 0) {
					timeline->trim_clip_start(selected, _x_to_time(pos.x), snap_threshold, playhead);
					drag_changed = true;
				}
			} break;
			case DRAG_TRIM_END: {
				if (selected >= 0) {
					timeline->trim_clip_end(selected, _x_to_time(pos.x), snap_threshold, playhead);
					drag_changed = true;
				}
			} break;
			case DRAG_NONE: {
				DragMode mode = DRAG_NONE;
				const int hit = _clip_at(pos, &mode);
				set_default_cursor_shape(hit >= 0 && mode != DRAG_MOVE ? CURSOR_HSIZE : (hit >= 0 ? CURSOR_MOVE : CURSOR_ARROW));
			} break;
		}
		return;
	}

	const Ref<InputEventKey> k = p_event;
	if (k.is_valid() && k->is_pressed() && !k->is_echo()) {
		String action;
		switch (k->get_keycode()) {
			case Key::KEY_DELETE:
			case Key::BACKSPACE:
				action = k->is_shift_pressed() ? "ripple_delete" : "delete";
				break;
			case Key::S:
				action = "split";
				break;
			case Key::D:
				action = "duplicate";
				break;
			case Key::SPACE:
				action = "play_pause";
				break;
			default:
				break;
		}
		if (!action.is_empty()) {
			emit_signal(SNAME("action_requested"), action);
			accept_event();
		}
	}
}

void CutsceneTimelineView::_bind_methods() {
	ADD_SIGNAL(MethodInfo("playhead_changed", PropertyInfo(Variant::FLOAT, "time")));
	ADD_SIGNAL(MethodInfo("selection_changed", PropertyInfo(Variant::INT, "index")));
	ADD_SIGNAL(MethodInfo("edit_started"));
	ADD_SIGNAL(MethodInfo("edit_finished"));
	ADD_SIGNAL(MethodInfo("action_requested", PropertyInfo(Variant::STRING, "action")));
}
