/**************************************************************************/
/*  texture_canvas.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "texture_canvas.h"

#include "core/input/input_event.h"
#include "core/os/keyboard.h"

#include <algorithm>

// ---------------------------------------------------------------------------------------------
// Document / texture plumbing
// ---------------------------------------------------------------------------------------------

void TextureCanvas::set_document(TextureCore::Document *p_doc) {
	doc = p_doc;
	view_initialised = false;
	refresh_all();
	if (get_size().x > 8 && get_size().y > 8) {
		fit_view();
	}
}

void TextureCanvas::refresh_all() {
	if (!doc) {
		buffer.clear();
		buffer_w = buffer_h = 0;
		texture_dirty = true;
		queue_redraw();
		return;
	}
	if (buffer_w != doc->width || buffer_h != doc->height) {
		buffer.resize((int64_t)doc->width * doc->height * 4);
		buffer_w = doc->width;
		buffer_h = doc->height;
	}
	doc->composite(doc->canvas_rect(), buffer.ptrw());
	texture_dirty = true;
	queue_redraw();
}

void TextureCanvas::refresh(const TextureCore::Rect &p_region) {
	if (!doc) {
		return;
	}
	if (buffer_w != doc->width || buffer_h != doc->height) {
		refresh_all();
		return;
	}
	if (p_region.empty()) {
		return;
	}
	doc->composite(p_region, buffer.ptrw());
	texture_dirty = true;
	queue_redraw();
}

void TextureCanvas::_sync_texture() {
	if (!texture_dirty || buffer_w <= 0 || buffer_h <= 0) {
		return;
	}
	texture_dirty = false;
	image = Image::create_from_data(buffer_w, buffer_h, false, Image::FORMAT_RGBA8, buffer);
	if (texture.is_null() || texture->get_width() != buffer_w || texture->get_height() != buffer_h) {
		texture = ImageTexture::create_from_image(image);
	} else {
		texture->update(image);
	}
}

Ref<Image> TextureCanvas::get_composite_image() const {
	if (!doc || buffer_w <= 0 || buffer_h <= 0) {
		return Ref<Image>();
	}
	return Image::create_from_data(buffer_w, buffer_h, false, Image::FORMAT_RGBA8, buffer);
}

// ---------------------------------------------------------------------------------------------
// View
// ---------------------------------------------------------------------------------------------

void TextureCanvas::fit_view() {
	if (!doc) {
		return;
	}
	const Size2 sz = get_size();
	if (sz.x < 8 || sz.y < 8) {
		return;
	}
	const float fit = MIN((sz.x - 24.0f) / doc->width, (sz.y - 24.0f) / doc->height);
	zoom = CLAMP(fit >= 1.0f ? Math::floor(fit) : fit, MIN_ZOOM, MAX_ZOOM);
	offset = (sz - Size2(doc->width, doc->height) * zoom) * 0.5f;
	view_initialised = true;
	emit_signal(SNAME("view_changed"));
	queue_redraw();
}

void TextureCanvas::set_zoom(float p_zoom, const Point2 &p_anchor) {
	if (!doc) {
		return;
	}
	const Point2 anchor_image = screen_to_image(p_anchor);
	zoom = CLAMP(p_zoom, MIN_ZOOM, MAX_ZOOM);
	offset = p_anchor - anchor_image * zoom;
	_clamp_view();
	emit_signal(SNAME("view_changed"));
	queue_redraw();
}

void TextureCanvas::set_zoom_centered(float p_zoom) {
	set_zoom(p_zoom, get_size() * 0.5f);
}

// Keeps at least a corner of the image reachable so it cannot be panned out of sight.
void TextureCanvas::_clamp_view() {
	if (!doc) {
		return;
	}
	const Size2 sz = get_size();
	const Size2 isz = Size2(doc->width, doc->height) * zoom;
	const float keep = 48.0f;
	offset.x = CLAMP(offset.x, keep - isz.x, MAX(sz.x - keep, keep - isz.x));
	offset.y = CLAMP(offset.y, keep - isz.y, MAX(sz.y - keep, keep - isz.y));
}

void TextureCanvas::set_show_grid(bool p_on) {
	show_grid = p_on;
	queue_redraw();
}

void TextureCanvas::set_tiling_preview(bool p_on) {
	tiling = p_on;
	queue_redraw();
}

void TextureCanvas::set_symmetry_guides(TextureCore::Symmetry p_symmetry, int p_radial_count) {
	symmetry = p_symmetry;
	radial_count = MAX(p_radial_count, 1);
	queue_redraw();
}

void TextureCanvas::set_cursor_brush(int p_diameter_pixels, bool p_pixel_art) {
	cursor_size = MAX(p_diameter_pixels, 1);
	cursor_pixel = p_pixel_art;
	queue_redraw();
}

// ---------------------------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------------------------

void TextureCanvas::_draw_checkerboard(const Rect2 &p_visible, const Rect2 &p_image_rect) {
	const Color a(0.20f, 0.20f, 0.22f), b(0.27f, 0.27f, 0.30f);
	draw_rect(p_visible, a);
	float cell = 8.0f;
	// Keep the number of rectangles bounded for very large views.
	while ((p_visible.size.x / cell + 1.0f) * (p_visible.size.y / cell + 1.0f) > 4000.0f) {
		cell *= 2.0f;
	}
	const int cx0 = (int)Math::floor((p_visible.position.x - p_image_rect.position.x) / cell);
	const int cx1 = (int)Math::ceil((p_visible.get_end().x - p_image_rect.position.x) / cell);
	const int cy0 = (int)Math::floor((p_visible.position.y - p_image_rect.position.y) / cell);
	const int cy1 = (int)Math::ceil((p_visible.get_end().y - p_image_rect.position.y) / cell);
	for (int cy = cy0; cy < cy1; cy++) {
		for (int cx = cx0; cx < cx1; cx++) {
			if (((cx + cy) & 1) == 0) {
				continue;
			}
			const Rect2 r(p_image_rect.position + Point2(cx * cell, cy * cell), Size2(cell, cell));
			const Rect2 clipped = r.intersection(p_visible);
			if (clipped.has_area()) {
				draw_rect(clipped, b);
			}
		}
	}
}

void TextureCanvas::_draw_grid(const Rect2 &p_visible, const Rect2 &p_image_rect) {
	const Color c(1, 1, 1, 0.13f);
	const int ix0 = (int)Math::floor((p_visible.position.x - p_image_rect.position.x) / zoom);
	const int ix1 = (int)Math::ceil((p_visible.get_end().x - p_image_rect.position.x) / zoom);
	const int iy0 = (int)Math::floor((p_visible.position.y - p_image_rect.position.y) / zoom);
	const int iy1 = (int)Math::ceil((p_visible.get_end().y - p_image_rect.position.y) / zoom);
	for (int ix = MAX(ix0, 0); ix <= MIN(ix1, doc->width); ix++) {
		const float x = p_image_rect.position.x + ix * zoom;
		draw_line(Point2(x, p_visible.position.y), Point2(x, p_visible.get_end().y), c);
	}
	for (int iy = MAX(iy0, 0); iy <= MIN(iy1, doc->height); iy++) {
		const float y = p_image_rect.position.y + iy * zoom;
		draw_line(Point2(p_visible.position.x, y), Point2(p_visible.get_end().x, y), c);
	}
}

void TextureCanvas::_draw_symmetry_guides(const Rect2 &p_image_rect) {
	if (symmetry == TextureCore::SYM_NONE) {
		return;
	}
	const Color c(0.35f, 0.8f, 1.0f, 0.75f);
	const Point2 centre = p_image_rect.position + p_image_rect.size * 0.5f;
	const Rect2 r = p_image_rect;
	if (symmetry == TextureCore::SYM_MIRROR_X || symmetry == TextureCore::SYM_MIRROR_BOTH) {
		draw_line(Point2(centre.x, r.position.y), Point2(centre.x, r.get_end().y), c, 1.0f);
	}
	if (symmetry == TextureCore::SYM_MIRROR_Y || symmetry == TextureCore::SYM_MIRROR_BOTH) {
		draw_line(Point2(r.position.x, centre.y), Point2(r.get_end().x, centre.y), c, 1.0f);
	}
	if (symmetry == TextureCore::SYM_RADIAL) {
		const float len = r.size.length();
		for (int k = 0; k < radial_count; k++) {
			const float a = Math::TAU * k / radial_count;
			draw_line(centre, centre + Vector2(Math::cos(a), Math::sin(a)) * len * 0.5f, c, 1.0f);
		}
	}
}

void TextureCanvas::_draw_cursor() {
	if (!cursor_visible || !doc) {
		return;
	}
	const Color outer(0, 0, 0, 0.85f), inner(1, 1, 1, 0.9f);
	if (cursor_pixel) {
		// Same pixels as the core's square brush: x0 = ceil(cx - half) with cx = floor(x) + 0.5.
		const float half = cursor_size * 0.5f;
		const float fx = Math::floor(cursor_pos.x) + 0.5f, fy = Math::floor(cursor_pos.y) + 0.5f;
		const float x0 = Math::ceil(fx - half - 0.5f), y0 = Math::ceil(fy - half - 0.5f);
		const Rect2 r(offset + Point2(x0, y0) * zoom, Size2(cursor_size, cursor_size) * zoom);
		draw_rect(r.grow(1.0f), outer, false, 1.0f);
		draw_rect(r, inner, false, 1.0f);
	} else {
		const Point2 c = offset + cursor_pos * zoom;
		const float rad = MAX(cursor_size * 0.5f * zoom, 1.5f);
		draw_arc(c, rad + 1.0f, 0, Math::TAU, 48, outer, 1.0f);
		draw_arc(c, rad, 0, Math::TAU, 48, inner, 1.0f);
	}
}

void TextureCanvas::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_focus_mode(FOCUS_CLICK);
			set_clip_contents(true);
			set_texture_filter(TEXTURE_FILTER_NEAREST);
			set_default_cursor_shape(CURSOR_CROSS);
		} break;
		case NOTIFICATION_RESIZED: {
			if (!view_initialised && doc) {
				fit_view();
			}
			queue_redraw();
		} break;
		case NOTIFICATION_MOUSE_ENTER: {
			// So the tool shortcuts work while the pointer is over the picture.
			grab_focus();
		} break;
		case NOTIFICATION_MOUSE_EXIT: {
			cursor_visible = false;
			queue_redraw();
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_FOCUS_EXIT: {
			// A stroke or pan interrupted by hiding the window never receives its button release.
			if (!is_visible_in_tree()) {
				active_button = 0;
				panning = false;
				pan_button = 0;
				cursor_visible = false;
			}
			space_held = false;
		} break;
		case NOTIFICATION_DRAW: {
			const Size2 sz = get_size();
			draw_rect(Rect2(Point2(), sz), Color(0.1f, 0.1f, 0.12f));
			if (!doc || doc->width <= 0 || doc->height <= 0) {
				return;
			}
			_sync_texture();
			const Size2 isz = Size2(doc->width, doc->height) * zoom;
			const Rect2 img_rect(offset, isz);
			const Rect2 vis = img_rect.intersection(Rect2(Point2(), sz));
			if (vis.has_area()) {
				_draw_checkerboard(vis, img_rect);
			}
			if (tiling && texture.is_valid()) {
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						if (dx == 0 && dy == 0) {
							continue;
						}
						draw_texture_rect(texture, Rect2(offset + Point2(dx * isz.x, dy * isz.y), isz), false, Color(1, 1, 1, 0.55f));
					}
				}
			}
			if (texture.is_valid()) {
				draw_texture_rect(texture, img_rect, false);
			}
			draw_rect(img_rect.grow(1.0f), Color(0, 0, 0, 0.9f), false, 1.0f);
			if (show_grid && zoom >= 6.0f && vis.has_area()) {
				_draw_grid(vis, img_rect);
			}
			_draw_symmetry_guides(img_rect);
			_draw_cursor();
		} break;
	}
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void TextureCanvas::gui_input(const Ref<InputEvent> &p_event) {
	if (!doc) {
		return;
	}

	const Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid()) {
		const Point2 pos = mb->get_position();
		const int button = (int)mb->get_button_index();
		if (mb->is_pressed()) {
			switch (mb->get_button_index()) {
				case MouseButton::WHEEL_UP:
				case MouseButton::WHEEL_DOWN: {
					const bool up = mb->get_button_index() == MouseButton::WHEEL_UP;
					set_zoom(zoom * (up ? 1.25f : 0.8f), pos);
					accept_event();
				} break;
				case MouseButton::MIDDLE: {
					panning = true;
					pan_button = button;
					pan_from = pos;
					pan_start_offset = offset;
					accept_event();
				} break;
				case MouseButton::LEFT:
				case MouseButton::RIGHT: {
					if (space_held && mb->get_button_index() == MouseButton::LEFT) {
						panning = true;
						pan_button = button;
						pan_from = pos;
						pan_start_offset = offset;
					} else if (active_button == 0 && !panning) {
						active_button = button;
						last_image_pos = screen_to_image(pos);
						emit_signal(SNAME("canvas_pressed"), last_image_pos, button, mb->is_shift_pressed(), mb->is_alt_pressed());
					}
					accept_event();
				} break;
				default:
					break;
			}
		} else {
			if (panning && button == pan_button) {
				panning = false;
				pan_button = 0;
				accept_event();
			} else if (active_button != 0 && button == active_button) {
				active_button = 0;
				emit_signal(SNAME("canvas_released"), screen_to_image(pos), button);
				accept_event();
			}
		}
		return;
	}

	const Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid()) {
		const Point2 pos = mm->get_position();
		if (panning) {
			offset = pan_start_offset + (pos - pan_from);
			_clamp_view();
			queue_redraw();
			accept_event();
			return;
		}
		const Point2 img = screen_to_image(pos);
		cursor_pos = img;
		cursor_visible = true;
		emit_signal(SNAME("canvas_hovered"), img);
		if (active_button != 0) {
			emit_signal(SNAME("canvas_dragged"), last_image_pos, img, active_button);
			last_image_pos = img;
		}
		queue_redraw();
		accept_event();
		return;
	}

	const Ref<InputEventKey> k = p_event;
	if (k.is_valid()) {
		if (k->get_keycode() == Key::SPACE) {
			space_held = k->is_pressed();
			set_default_cursor_shape(space_held ? CURSOR_DRAG : CURSOR_CROSS);
			accept_event();
			return;
		}
		if (!k->is_pressed() || k->is_echo()) {
			return;
		}
		String action;
		const bool ctrl = k->is_command_or_control_pressed();
		switch (k->get_keycode()) {
			case Key::Z:
				action = ctrl ? (k->is_shift_pressed() ? "redo" : "undo") : "";
				break;
			case Key::Y:
				action = ctrl ? "redo" : "";
				break;
			case Key::B:
				action = ctrl ? "" : "tool_brush";
				break;
			case Key::E:
				action = ctrl ? "" : "tool_eraser";
				break;
			case Key::G:
				action = ctrl ? "" : "tool_fill";
				break;
			case Key::I:
				action = ctrl ? "" : "tool_picker";
				break;
			case Key::L:
				action = ctrl ? "" : "tool_line";
				break;
			case Key::R:
				action = ctrl ? "" : "tool_rect";
				break;
			case Key::O:
				action = ctrl ? "" : "tool_ellipse";
				break;
			case Key::BRACKETLEFT:
				action = "size_down";
				break;
			case Key::BRACKETRIGHT:
				action = "size_up";
				break;
			case Key::F:
				action = ctrl ? "" : "fit";
				break;
			case Key::KEY_1:
				action = ctrl ? "" : "zoom_100";
				break;
			case Key::ESCAPE:
				action = "cancel";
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

void TextureCanvas::_bind_methods() {
	ADD_SIGNAL(MethodInfo("canvas_pressed", PropertyInfo(Variant::VECTOR2, "position"), PropertyInfo(Variant::INT, "button"), PropertyInfo(Variant::BOOL, "shift"), PropertyInfo(Variant::BOOL, "alt")));
	ADD_SIGNAL(MethodInfo("canvas_dragged", PropertyInfo(Variant::VECTOR2, "from"), PropertyInfo(Variant::VECTOR2, "to"), PropertyInfo(Variant::INT, "button")));
	ADD_SIGNAL(MethodInfo("canvas_released", PropertyInfo(Variant::VECTOR2, "position"), PropertyInfo(Variant::INT, "button")));
	ADD_SIGNAL(MethodInfo("canvas_hovered", PropertyInfo(Variant::VECTOR2, "position")));
	ADD_SIGNAL(MethodInfo("view_changed"));
	ADD_SIGNAL(MethodInfo("action_requested", PropertyInfo(Variant::STRING, "action")));
}
