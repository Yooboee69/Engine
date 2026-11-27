/**************************************************************************/
/*  animation_dopesheet.cpp                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "animation_dopesheet.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "scene/resources/font.h"

using namespace DopesheetCore;

Color AnimationDopesheet::_track_color(Animation::TrackType p_type) {
	switch (p_type) {
		case Animation::TYPE_VALUE:
			return Color(0.35f, 0.62f, 1.0f);
		case Animation::TYPE_POSITION_3D:
			return Color(0.45f, 0.85f, 0.5f);
		case Animation::TYPE_ROTATION_3D:
			return Color(1.0f, 0.65f, 0.3f);
		case Animation::TYPE_SCALE_3D:
			return Color(0.9f, 0.5f, 0.9f);
		case Animation::TYPE_BLEND_SHAPE:
			return Color(0.9f, 0.9f, 0.4f);
		case Animation::TYPE_METHOD:
			return Color(0.85f, 0.85f, 0.85f);
		case Animation::TYPE_BEZIER:
			return Color(0.5f, 0.8f, 0.8f);
		case Animation::TYPE_AUDIO:
			return Color(0.9f, 0.5f, 0.5f);
		default:
			return Color(0.7f, 0.7f, 1.0f);
	}
}

bool AnimationDopesheet::_is_selected(const KeyRef &p_key) const {
	for (const KeyRef &k : selected) {
		if (same_key(k, p_key)) {
			return true;
		}
	}
	return false;
}

int AnimationDopesheet::_y_to_track(float p_y) const {
	if (p_y < RULER_HEIGHT || animation.is_null()) {
		return -1;
	}
	const int row = (int)Math::floor((p_y - RULER_HEIGHT) / ROW_HEIGHT);
	return row >= 0 && row < animation->get_track_count() ? row : -1;
}

float AnimationDopesheet::_track_y(int p_track) const {
	return RULER_HEIGHT + p_track * ROW_HEIGHT;
}

bool AnimationDopesheet::_key_at(const Point2 &p_pos, KeyRef *r_key) const {
	if (animation.is_null() || p_pos.x < HEADER_WIDTH) {
		return false;
	}
	const int track = _y_to_track(p_pos.y);
	if (track < 0) {
		return false;
	}
	float best = KEY_RADIUS + 2.0f;
	bool found = false;
	for (int i = 0; i < animation->track_get_key_count(track); i++) {
		const double t = animation->track_get_key_time(track, i);
		const float d = Math::abs((float)view.time_to_x(t) - p_pos.x);
		if (d <= best) {
			best = d;
			found = true;
			if (r_key) {
				r_key->track = track;
				r_key->time = t;
			}
		}
	}
	return found;
}

std::vector<KeyRef> AnimationDopesheet::collect_keys() const {
	std::vector<KeyRef> out;
	if (animation.is_null()) {
		return out;
	}
	for (int t = 0; t < animation->get_track_count(); t++) {
		for (int i = 0; i < animation->track_get_key_count(t); i++) {
			KeyRef k;
			k.track = t;
			k.time = animation->track_get_key_time(t, i);
			out.push_back(k);
		}
	}
	return out;
}

String AnimationDopesheet::_fit_text(const Ref<Font> &p_font, int p_size, const String &p_text, float p_width) const {
	if (p_width <= 8.0f || p_font.is_null()) {
		return String();
	}
	if (p_font->get_string_size(p_text, HORIZONTAL_ALIGNMENT_LEFT, -1, p_size).x <= p_width) {
		return p_text;
	}
	// Keep the END of a node path: the property name is the part that tells tracks apart.
	String s = p_text;
	while (s.length() > 1 && p_font->get_string_size(String::utf8("…") + s, HORIZONTAL_ALIGNMENT_LEFT, -1, p_size).x > p_width) {
		s = s.substr(1);
	}
	return String::utf8("…") + s;
}

void AnimationDopesheet::_update_min_size() {
	const int tracks = animation.is_valid() ? animation->get_track_count() : 0;
	set_custom_minimum_size(Size2(HEADER_WIDTH + 240.0f, RULER_HEIGHT + MAX(tracks, 4) * ROW_HEIGHT + 6.0f));
}

void AnimationDopesheet::_prune_selection() {
	// Keep only selected keys that still exist (an undo or an outside edit may have removed them).
	std::vector<KeyRef> keep;
	if (animation.is_valid()) {
		for (const KeyRef &k : selected) {
			if (k.track >= 0 && k.track < animation->get_track_count() && animation->track_find_key(k.track, k.time, Animation::FIND_MODE_EXACT) >= 0) {
				keep.push_back(k);
			}
		}
	}
	if (keep.size() != selected.size()) {
		selected = keep;
		emit_signal(SNAME("selection_changed"));
	}
}

void AnimationDopesheet::_on_animation_changed() {
	_prune_selection();
	_update_min_size();
	queue_redraw();
}

void AnimationDopesheet::set_animation(const Ref<Animation> &p_animation) {
	if (animation == p_animation) {
		return;
	}
	if (animation.is_valid()) {
		animation->disconnect_changed(callable_mp(this, &AnimationDopesheet::_on_animation_changed));
	}
	animation = p_animation;
	if (animation.is_valid()) {
		animation->connect_changed(callable_mp(this, &AnimationDopesheet::_on_animation_changed));
	}
	selected.clear();
	active_track = (animation.is_valid() && animation->get_track_count() > 0) ? 0 : -1;
	_update_min_size();
	emit_signal(SNAME("selection_changed"));
	queue_redraw();
}

void AnimationDopesheet::set_playhead(double p_time) {
	playhead = MAX(0.0, p_time);
	queue_redraw();
}

void AnimationDopesheet::set_fps(double p_fps) {
	fps = p_fps;
	queue_redraw();
}

void AnimationDopesheet::set_zoom(double p_pixels_per_second) {
	view.pps = CLAMP(p_pixels_per_second, 4.0, 4000.0);
	queue_redraw();
}

void AnimationDopesheet::zoom_to_fit() {
	const double length = animation.is_valid() ? animation->get_length() : 1.0;
	view.scroll = 0.0;
	view.pps = fit_zoom(length, MAX(1.0f, get_size().x - HEADER_WIDTH), 16.0);
	queue_redraw();
}

void AnimationDopesheet::set_active_track(int p_track) {
	active_track = p_track;
	queue_redraw();
}

void AnimationDopesheet::set_selection(const std::vector<KeyRef> &p_selection) {
	selected = p_selection;
	emit_signal(SNAME("selection_changed"));
	queue_redraw();
}

void AnimationDopesheet::select_all() {
	selected = collect_keys();
	emit_signal(SNAME("selection_changed"));
	queue_redraw();
}

void AnimationDopesheet::clear_selection() {
	if (!selected.empty()) {
		selected.clear();
		emit_signal(SNAME("selection_changed"));
		queue_redraw();
	}
}

void AnimationDopesheet::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_focus_mode(FOCUS_CLICK);
			set_clip_contents(true);
			view.origin_x = HEADER_WIDTH;
			_update_min_size();
		} break;
		case NOTIFICATION_RESIZED: {
			queue_redraw();
		} break;
		case NOTIFICATION_DRAW: {
			const Ref<Font> font = get_theme_default_font();
			const int fs = get_theme_default_font_size();
			const Size2 size = get_size();
			const Color bg(0.09f, 0.09f, 0.11f), lane_a(0.12f, 0.12f, 0.145f), lane_b(0.105f, 0.105f, 0.13f);
			const Color text(0.82f, 0.84f, 0.9f), dim(0.5f, 0.52f, 0.6f);
			const int tracks = animation.is_valid() ? animation->get_track_count() : 0;
			view.origin_x = HEADER_WIDTH;

			draw_rect(Rect2(Point2(), size), bg);

			// Rows and track names.
			const int visible_rows = MAX(tracks, (int)Math::ceil((size.y - RULER_HEIGHT) / ROW_HEIGHT));
			for (int t = 0; t < visible_rows; t++) {
				const float y = _track_y(t);
				draw_rect(Rect2(0, y, size.x, ROW_HEIGHT), t % 2 ? lane_b : lane_a);
				if (t == active_track && t < tracks) {
					draw_rect(Rect2(0, y, size.x, ROW_HEIGHT), Color(1, 1, 1, 0.06f));
				}
			}
			draw_rect(Rect2(0, RULER_HEIGHT, HEADER_WIDTH, size.y), Color(0.075f, 0.075f, 0.095f));
			for (int t = 0; t < tracks; t++) {
				const float y = _track_y(t);
				const Color c = _track_color(animation->track_get_type(t));
				draw_rect(Rect2(0, y + 3, 4, ROW_HEIGHT - 6), c);
				const String name = _fit_text(font, fs - 1, String(animation->track_get_path(t)), HEADER_WIDTH - 18.0f);
				draw_string(font, Point2(10, y + ROW_HEIGHT * 0.5f + fs * 0.32f), name, HORIZONTAL_ALIGNMENT_LEFT, -1, fs - 1, t == active_track ? Color(1, 1, 1) : text);
			}

			// Time past the end of the animation is shaded.
			if (animation.is_valid()) {
				const float end_x = (float)view.time_to_x(animation->get_length());
				if (end_x < size.x) {
					draw_rect(Rect2(MAX(end_x, HEADER_WIDTH), RULER_HEIGHT, size.x - MAX(end_x, HEADER_WIDTH), size.y - RULER_HEIGHT), Color(0, 0, 0, 0.35f));
				}
			}

			// Ruler: adaptive tick spacing + a frame grid when zoomed in far enough.
			draw_rect(Rect2(0, 0, size.x, RULER_HEIGHT), Color(0.07f, 0.07f, 0.09f));
			if (fps > 0.0 && view.pps / fps >= 7.0) {
				const double frame_dt = 1.0 / fps;
				const double first_frame = Math::floor(MAX(0.0, view.x_to_time(HEADER_WIDTH)) / frame_dt) * frame_dt;
				for (double t = first_frame; view.time_to_x(t) < size.x; t += frame_dt) {
					const float x = (float)view.time_to_x(t);
					if (x >= HEADER_WIDTH) {
						draw_line(Point2(x, RULER_HEIGHT - 4), Point2(x, RULER_HEIGHT), dim);
						draw_line(Point2(x, RULER_HEIGHT), Point2(x, size.y), Color(1, 1, 1, 0.025f));
					}
				}
			}
			const double step = choose_tick_step(view.pps);
			const double first = Math::floor(MAX(0.0, view.x_to_time(HEADER_WIDTH)) / step) * step;
			for (double t = first; view.time_to_x(t) < size.x; t += step) {
				const float x = (float)view.time_to_x(t);
				if (x < HEADER_WIDTH) {
					continue;
				}
				draw_line(Point2(x, RULER_HEIGHT - 9), Point2(x, RULER_HEIGHT), dim);
				draw_line(Point2(x, RULER_HEIGHT), Point2(x, size.y), Color(1, 1, 1, 0.05f));
				draw_string(font, Point2(x + 4, RULER_HEIGHT - 12), String(format_timecode(t, fps).c_str()), HORIZONTAL_ALIGNMENT_LEFT, -1, fs - 2, dim);
			}

			// Keys.
			if (animation.is_valid()) {
				const bool dragging_keys = drag == DRAG_KEYS && Math::abs(drag_delta) > TIME_EPS;
				for (int t = 0; t < tracks; t++) {
					const Color col = _track_color(animation->track_get_type(t));
					const float cy = _track_y(t) + ROW_HEIGHT * 0.5f;
					for (int i = 0; i < animation->track_get_key_count(t); i++) {
						KeyRef k;
						k.track = t;
						k.time = animation->track_get_key_time(t, i);
						const bool sel = _is_selected(k);
						const float x = (float)view.time_to_x(k.time);
						if (x < HEADER_WIDTH - KEY_RADIUS || x > size.x + KEY_RADIUS) {
							continue;
						}
						Vector<Vector2> d;
						d.push_back(Vector2(x, cy - KEY_RADIUS));
						d.push_back(Vector2(x + KEY_RADIUS, cy));
						d.push_back(Vector2(x, cy + KEY_RADIUS));
						d.push_back(Vector2(x - KEY_RADIUS, cy));
						// While dragging, the selected keys are drawn dim where they were; ghosts show where they go.
						draw_colored_polygon(d, (sel && dragging_keys) ? Color(col, 0.3f) : (sel ? col.lightened(0.35f) : col.darkened(0.1f)));
						if (sel) {
							draw_polyline(Vector<Point2>({ d[0], d[1], d[2], d[3], d[0] }), Color(1, 1, 1), 1.5f);
						}
						if (animation->track_get_key_transition(t, i) != 1.0 && animation->track_get_type(t) != Animation::TYPE_METHOD) {
							draw_rect(Rect2(x - 3, cy + KEY_RADIUS + 1, 6, 2), Color(1, 1, 1, 0.55f)); // eased key
						}
					}
				}
				if (dragging_keys) {
					for (const KeyRef &k : selected) {
						const float x = (float)view.time_to_x(k.time + drag_delta);
						const float cy = _track_y(k.track) + ROW_HEIGHT * 0.5f;
						Vector<Vector2> d;
						d.push_back(Vector2(x, cy - KEY_RADIUS));
						d.push_back(Vector2(x + KEY_RADIUS, cy));
						d.push_back(Vector2(x, cy + KEY_RADIUS));
						d.push_back(Vector2(x - KEY_RADIUS, cy));
						draw_colored_polygon(d, Color(1, 1, 1, 0.7f));
					}
				}
			}

			// Box selection.
			if (drag == DRAG_BOX) {
				const Rect2 r = Rect2(box_from, Size2()).expand(box_to);
				draw_rect(r, Color(0.4f, 0.65f, 1.0f, 0.18f));
				draw_rect(r, Color(0.4f, 0.65f, 1.0f, 0.8f), false, 1.0f);
			}

			// Playhead.
			const float px = (float)view.time_to_x(playhead);
			if (px >= HEADER_WIDTH) {
				const Color ph(1.0f, 0.32f, 0.36f);
				draw_line(Point2(px, 0), Point2(px, size.y), ph, 2.0f);
				Vector<Vector2> tri;
				tri.push_back(Vector2(px - 6, 0));
				tri.push_back(Vector2(px + 6, 0));
				tri.push_back(Vector2(px, 11));
				draw_colored_polygon(tri, ph);
			}
			draw_line(Point2(HEADER_WIDTH, 0), Point2(HEADER_WIDTH, size.y), Color(0, 0, 0, 0.6f), 1.0f);
		} break;
	}
}

void AnimationDopesheet::gui_input(const Ref<InputEvent> &p_event) {
	if (animation.is_null()) {
		return;
	}

	const Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid()) {
		const Point2 pos = mb->get_position();
		if (mb->is_pressed()) {
			switch (mb->get_button_index()) {
				case MouseButton::WHEEL_UP:
				case MouseButton::WHEEL_DOWN: {
					const bool up = mb->get_button_index() == MouseButton::WHEEL_UP;
					if (mb->is_command_or_control_pressed()) {
						const double anchor = view.x_to_time(pos.x);
						view.pps = CLAMP(view.pps * (up ? 1.15 : 1.0 / 1.15), 4.0, 4000.0);
						view.scroll = MAX(0.0, anchor - (pos.x - HEADER_WIDTH) / view.pps);
						emit_signal(SNAME("zoom_changed"), view.pps);
						queue_redraw();
						accept_event();
					} else if (mb->is_shift_pressed()) {
						view.scroll = MAX(0.0, view.scroll + (up ? -60.0 : 60.0) / view.pps);
						queue_redraw();
						accept_event();
					}
				} break;
				case MouseButton::MIDDLE: {
					drag = DRAG_PAN;
					pan_from = pos;
					pan_scroll = view.scroll;
					accept_event();
				} break;
				case MouseButton::LEFT: {
					grab_focus();
					if (pos.x < HEADER_WIDTH && pos.y >= RULER_HEIGHT) {
						const int t = _y_to_track(pos.y);
						if (t >= 0) {
							active_track = t;
							emit_signal(SNAME("active_track_changed"), t);
							queue_redraw();
						}
					} else if (pos.y < RULER_HEIGHT && pos.x >= HEADER_WIDTH) {
						drag = DRAG_SCRUB;
						double t = MAX(0.0, view.x_to_time(pos.x));
						if (snap) {
							t = snap_to_frame(t, fps);
						}
						set_playhead(t);
						emit_signal(SNAME("playhead_changed"), playhead);
					} else if (pos.x >= HEADER_WIDTH) {
						KeyRef hit;
						if (_key_at(pos, &hit)) {
							if (active_track != hit.track) {
								active_track = hit.track;
								emit_signal(SNAME("active_track_changed"), hit.track);
							}
							if (mb->is_shift_pressed()) {
								// Shift toggles a key in or out of the selection.
								std::vector<KeyRef> next;
								bool was = false;
								for (const KeyRef &k : selected) {
									if (same_key(k, hit)) {
										was = true;
									} else {
										next.push_back(k);
									}
								}
								if (!was) {
									next.push_back(hit);
								}
								selected = next;
								emit_signal(SNAME("selection_changed"));
							} else if (!_is_selected(hit)) {
								selected.clear();
								selected.push_back(hit);
								emit_signal(SNAME("selection_changed"));
							}
							if (_is_selected(hit)) {
								drag = DRAG_KEYS;
								press_time = view.x_to_time(pos.x);
								drag_delta = 0.0;
							}
						} else {
							drag = DRAG_BOX;
							box_additive = mb->is_shift_pressed();
							box_from = pos;
							box_to = pos;
							if (!box_additive) {
								clear_selection();
							}
							const int t = _y_to_track(pos.y);
							if (t >= 0 && t != active_track) {
								active_track = t;
								emit_signal(SNAME("active_track_changed"), t);
							}
						}
						queue_redraw();
					}
					accept_event();
				} break;
				default:
					break;
			}
		} else {
			if (mb->get_button_index() == MouseButton::LEFT || mb->get_button_index() == MouseButton::MIDDLE) {
				const DragMode finished = drag;
				drag = DRAG_NONE;
				if (finished == DRAG_KEYS) {
					const double delta = drag_delta;
					drag_delta = 0.0;
					if (Math::abs(delta) > TIME_EPS) {
						emit_signal(SNAME("keys_dragged"), delta);
					}
				} else if (finished == DRAG_BOX) {
					const std::vector<KeyRef> all = collect_keys();
					const double t0 = view.x_to_time(box_from.x), t1 = view.x_to_time(box_to.x);
					const int r0 = (int)Math::floor((box_from.y - RULER_HEIGHT) / ROW_HEIGHT);
					const int r1 = (int)Math::floor((box_to.y - RULER_HEIGHT) / ROW_HEIGHT);
					const std::vector<size_t> hits = box_select(all, t0, t1, r0, r1);
					std::vector<KeyRef> next = box_additive ? selected : std::vector<KeyRef>();
					for (size_t idx : hits) {
						bool already = false;
						for (const KeyRef &k : next) {
							if (same_key(k, all[idx])) {
								already = true;
								break;
							}
						}
						if (!already) {
							next.push_back(all[idx]);
						}
					}
					selected = next;
					emit_signal(SNAME("selection_changed"));
				}
				queue_redraw();
				accept_event();
			}
		}
		return;
	}

	const Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid()) {
		const Point2 pos = mm->get_position();
		switch (drag) {
			case DRAG_PAN: {
				view.scroll = MAX(0.0, pan_scroll - (pos.x - pan_from.x) / view.pps);
				queue_redraw();
			} break;
			case DRAG_SCRUB: {
				double t = MAX(0.0, view.x_to_time(pos.x));
				if (snap) {
					t = snap_to_frame(t, fps);
				}
				set_playhead(t);
				emit_signal(SNAME("playhead_changed"), playhead);
			} break;
			case DRAG_KEYS: {
				const double raw = view.x_to_time(pos.x) - press_time;
				const EditPlan plan = plan_move(collect_keys(), selected, raw, fps, snap, 0.0, animation->get_length());
				drag_delta = plan.applied_delta;
				queue_redraw();
			} break;
			case DRAG_BOX: {
				box_to = pos;
				queue_redraw();
			} break;
			case DRAG_NONE: {
				KeyRef hit;
				set_default_cursor_shape(_key_at(pos, &hit) ? CURSOR_MOVE : CURSOR_ARROW);
			} break;
		}
		return;
	}

	const Ref<InputEventKey> k = p_event;
	if (k.is_valid() && k->is_pressed() && !k->is_echo()) {
		String action;
		const bool ctrl = k->is_command_or_control_pressed();
		switch (k->get_keycode()) {
			case Key::KEY_DELETE:
			case Key::BACKSPACE:
				action = "delete";
				break;
			case Key::A:
				if (ctrl) {
					action = "select_all";
				}
				break;
			case Key::C:
				if (ctrl) {
					action = "copy";
				}
				break;
			case Key::V:
				if (ctrl) {
					action = "paste";
				}
				break;
			case Key::D:
				if (ctrl) {
					action = "duplicate";
				}
				break;
			case Key::K:
				action = "key";
				break;
			case Key::SPACE:
				action = "play_pause";
				break;
			case Key::LEFT:
				action = "step_back";
				break;
			case Key::RIGHT:
				action = "step_forward";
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

void AnimationDopesheet::_bind_methods() {
	ADD_SIGNAL(MethodInfo("playhead_changed", PropertyInfo(Variant::FLOAT, "time")));
	ADD_SIGNAL(MethodInfo("selection_changed"));
	ADD_SIGNAL(MethodInfo("active_track_changed", PropertyInfo(Variant::INT, "track")));
	ADD_SIGNAL(MethodInfo("keys_dragged", PropertyInfo(Variant::FLOAT, "delta")));
	ADD_SIGNAL(MethodInfo("zoom_changed", PropertyInfo(Variant::FLOAT, "pixels_per_second")));
	ADD_SIGNAL(MethodInfo("action_requested", PropertyInfo(Variant::STRING, "action")));
}
