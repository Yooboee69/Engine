/**************************************************************************/
/*  texture_studio_window.cpp                                             */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "texture_studio_window.h"

#include "core/object/callable_mp.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/gui/editor_file_dialog.h"
#include "scene/2d/sprite_2d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/sprite_3d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/color_picker.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/option_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/separator.h"
#include "scene/gui/slider.h"
#include "scene/gui/spin_box.h"
#include "scene/gui/texture_rect.h"
#include "scene/resources/material.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"

#include <cstring>

namespace TC = TextureCore;

static const int MAX_CANVAS_SIZE = 4096;

// ---------------------------------------------------------------------------------------------
// Small widget helpers
// ---------------------------------------------------------------------------------------------

static Label *make_label(const String &p_text) {
	Label *l = memnew(Label);
	l->set_text(p_text);
	return l;
}

static Label *make_heading(const String &p_text) {
	Label *l = memnew(Label);
	l->set_text(p_text);
	l->add_theme_color_override("font_color", Color(0.62f, 0.78f, 1.0f));
	return l;
}

static HSlider *make_slider(double p_min, double p_max, double p_value, double p_step) {
	HSlider *s = memnew(HSlider);
	s->set_min(p_min);
	s->set_max(p_max);
	s->set_step(p_step);
	s->set_value(p_value);
	s->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	return s;
}

static SpinBox *make_spin(double p_min, double p_max, double p_value, double p_step, const String &p_suffix = String()) {
	SpinBox *s = memnew(SpinBox);
	s->set_min(p_min);
	s->set_max(p_max);
	s->set_step(p_step);
	s->set_value(p_value);
	s->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	if (!p_suffix.is_empty()) {
		s->set_suffix(p_suffix);
	}
	return s;
}

static HBoxContainer *make_row(const String &p_label, Control *p_control) {
	HBoxContainer *row = memnew(HBoxContainer);
	Label *l = make_label(p_label);
	l->set_custom_minimum_size(Size2(78, 0));
	row->add_child(l);
	p_control->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	row->add_child(p_control);
	return row;
}

static String stdstr_to_string(const std::string &p_s) {
	return String::utf8(p_s.c_str());
}

// ---------------------------------------------------------------------------------------------
// Building the tool state into core structures
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_color_to_bytes(uint8_t &r_r, uint8_t &r_g, uint8_t &r_b) const {
	const Color c = color_button->get_pick_color();
	r_r = (uint8_t)CLAMP((int)Math::round(c.r * 255.0f), 0, 255);
	r_g = (uint8_t)CLAMP((int)Math::round(c.g * 255.0f), 0, 255);
	r_b = (uint8_t)CLAMP((int)Math::round(c.b * 255.0f), 0, 255);
}

TC::Brush TextureStudioWindow::_make_brush(bool p_erase) const {
	TC::Brush b;
	b.radius = (float)size_spin->get_value() * 0.5f; // the pixel-art brush is round(2 * radius) pixels wide
	b.hardness = (float)hardness_slider->get_value() / 100.0f;
	b.opacity = (float)opacity_slider->get_value() / 100.0f;
	_color_to_bytes(b.r, b.g, b.b);
	b.erase = p_erase;
	b.pixel_art = pixel_art_check->is_pressed();
	return b;
}

TC::PaintOptions TextureStudioWindow::_make_options() const {
	TC::PaintOptions o;
	o.symmetry = (TC::Symmetry)symmetry_picker->get_selected();
	o.radial_count = (int)radial_spin->get_value();
	o.wrap = wrap_check->is_pressed();
	return o;
}

TC::ShapeStyle TextureStudioWindow::_make_shape_style(bool p_erase) const {
	TC::ShapeStyle s;
	_color_to_bytes(s.r, s.g, s.b);
	s.opacity = (float)opacity_slider->get_value() / 100.0f;
	s.filled = fill_shapes_check->is_pressed();
	s.thickness = (int)thickness_spin->get_value();
	s.erase = p_erase;
	return s;
}

TC::FillStyle TextureStudioWindow::_make_fill_style() const {
	TC::FillStyle s;
	_color_to_bytes(s.r, s.g, s.b);
	s.opacity = (float)opacity_slider->get_value() / 100.0f;
	s.tolerance = (int)tolerance_spin->get_value();
	s.contiguous = contiguous_check->is_pressed();
	return s;
}

// ---------------------------------------------------------------------------------------------
// Painting (canvas events)
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_draw_shape_preview(const Point2i &p_to) {
	// Shapes are redrawn from scratch inside the open edit session on every mouse move.
	const TC::Rect reverted = doc.revert_edit();
	const TC::ShapeStyle style = _make_shape_style(stroke_button == (int)MouseButton::RIGHT);
	const TC::PaintOptions options = _make_options();
	TC::Rect drawn;
	switch (tool) {
		case TOOL_LINE:
			drawn = doc.draw_line(stroke_start.x, stroke_start.y, p_to.x, p_to.y, style, options);
			break;
		case TOOL_RECT:
			drawn = doc.draw_rect(stroke_start.x, stroke_start.y, p_to.x, p_to.y, style, options);
			break;
		case TOOL_ELLIPSE:
			drawn = doc.draw_ellipse(stroke_start.x, stroke_start.y, p_to.x, p_to.y, style, options);
			break;
		default:
			break;
	}
	canvas->refresh(reverted.united(drawn));
}

void TextureStudioWindow::_on_canvas_pressed(const Vector2 &p_pos, int p_button, bool p_shift, bool p_alt) {
	if (stroking || adjust_active) {
		return;
	}
	const bool right = p_button == (int)MouseButton::RIGHT;
	switch (tool) {
		case TOOL_BRUSH:
		case TOOL_ERASER: {
			const bool erase = tool == TOOL_ERASER || right;
			if (!doc.begin_edit(erase ? "Erase" : "Paint")) {
				return;
			}
			stroking = true;
			stroke_button = p_button;
			const TC::Rect r = doc.paint_stroke_tool(p_pos.x, p_pos.y, p_pos.x, p_pos.y, _make_brush(erase), _make_options());
			canvas->refresh(r);
		} break;
		case TOOL_FILL: {
			const TC::Rect r = doc.flood_fill((int)Math::floor(p_pos.x), (int)Math::floor(p_pos.y), _make_fill_style(), _make_options());
			canvas->refresh(r);
			_update_history_buttons();
		} break;
		case TOOL_PICKER: {
			_pick_color_at(p_pos, p_alt);
		} break;
		case TOOL_LINE:
		case TOOL_RECT:
		case TOOL_ELLIPSE: {
			const char *label = tool == TOOL_LINE ? "Line" : (tool == TOOL_RECT ? "Rectangle" : "Ellipse");
			if (!doc.begin_edit(label)) {
				return;
			}
			stroking = true;
			stroke_button = p_button;
			stroke_start = Point2i((int)Math::floor(p_pos.x), (int)Math::floor(p_pos.y));
			_draw_shape_preview(stroke_start);
		} break;
		default:
			break;
	}
}

void TextureStudioWindow::_on_canvas_dragged(const Vector2 &p_from, const Vector2 &p_to, int p_button) {
	if (tool == TOOL_PICKER) {
		_pick_color_at(p_to, false);
		return;
	}
	if (!stroking) {
		return;
	}
	switch (tool) {
		case TOOL_BRUSH:
		case TOOL_ERASER: {
			const bool erase = tool == TOOL_ERASER || stroke_button == (int)MouseButton::RIGHT;
			const TC::Rect r = doc.paint_stroke_tool(p_from.x, p_from.y, p_to.x, p_to.y, _make_brush(erase), _make_options());
			canvas->refresh(r);
		} break;
		case TOOL_LINE:
		case TOOL_RECT:
		case TOOL_ELLIPSE:
			_draw_shape_preview(Point2i((int)Math::floor(p_to.x), (int)Math::floor(p_to.y)));
			break;
		default:
			break;
	}
}

void TextureStudioWindow::_on_canvas_released(const Vector2 &p_pos, int p_button) {
	if (!stroking) {
		return;
	}
	if (tool == TOOL_LINE || tool == TOOL_RECT || tool == TOOL_ELLIPSE) {
		_draw_shape_preview(Point2i((int)Math::floor(p_pos.x), (int)Math::floor(p_pos.y)));
	}
	doc.end_edit();
	stroking = false;
	stroke_button = 0;
	_update_history_buttons();
}

void TextureStudioWindow::_cancel_stroke() {
	if (!stroking) {
		return;
	}
	const TC::Rect r = doc.cancel_edit();
	canvas->refresh(r);
	stroking = false;
	stroke_button = 0;
	_update_history_buttons();
}

void TextureStudioWindow::_pick_color_at(const Vector2 &p_pos, bool p_layer_only) {
	const int x = (int)Math::floor(p_pos.x), y = (int)Math::floor(p_pos.y);
	const TC::Color c = p_layer_only ? doc.sample_active(x, y) : doc.sample_all(x, y);
	if (c.a == 0) {
		return; // nothing there to pick
	}
	color_button->set_pick_color(Color(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f));
}

void TextureStudioWindow::_on_canvas_hovered(const Vector2 &p_pos) {
	_update_status(p_pos, true);
}

void TextureStudioWindow::_on_canvas_view_changed() {
	zoom_label->set_text(vformat("%d%%", (int)Math::round(canvas->get_zoom() * 100.0f)));
}

void TextureStudioWindow::_on_canvas_action(const String &p_action) {
	if (p_action == "undo") {
		_undo();
	} else if (p_action == "redo") {
		_redo();
	} else if (p_action == "tool_brush") {
		_select_tool(TOOL_BRUSH);
	} else if (p_action == "tool_eraser") {
		_select_tool(TOOL_ERASER);
	} else if (p_action == "tool_fill") {
		_select_tool(TOOL_FILL);
	} else if (p_action == "tool_picker") {
		_select_tool(TOOL_PICKER);
	} else if (p_action == "tool_line") {
		_select_tool(TOOL_LINE);
	} else if (p_action == "tool_rect") {
		_select_tool(TOOL_RECT);
	} else if (p_action == "tool_ellipse") {
		_select_tool(TOOL_ELLIPSE);
	} else if (p_action == "size_up") {
		size_spin->set_value(size_spin->get_value() + MAX(1.0, Math::floor(size_spin->get_value() / 8.0)));
	} else if (p_action == "size_down") {
		size_spin->set_value(size_spin->get_value() - MAX(1.0, Math::floor(size_spin->get_value() / 8.0)));
	} else if (p_action == "fit") {
		_on_fit();
	} else if (p_action == "zoom_100") {
		_on_zoom_100();
	} else if (p_action == "cancel") {
		_cancel_stroke();
	}
}

// ---------------------------------------------------------------------------------------------
// Tools and options
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_select_tool(int p_tool) {
	if (p_tool < 0 || p_tool >= TOOL_COUNT) {
		return;
	}
	_cancel_stroke();
	tool = (Tool)p_tool;
	tool_buttons[p_tool]->set_pressed_no_signal(true);
	_update_cursor();
}

void TextureStudioWindow::_update_cursor() {
	if (tool == TOOL_BRUSH || tool == TOOL_ERASER) {
		canvas->set_cursor_brush((int)size_spin->get_value(), pixel_art_check->is_pressed());
	} else {
		canvas->set_cursor_brush(1, true);
	}
}

void TextureStudioWindow::_on_option_changed() {
	_update_cursor();
	canvas->set_symmetry_guides((TC::Symmetry)symmetry_picker->get_selected(), (int)radial_spin->get_value());
}

void TextureStudioWindow::_on_option_changed_value(double p_value) {
	_on_option_changed();
}

void TextureStudioWindow::_on_symmetry_changed(int p_index) {
	radial_spin->set_editable(p_index == (int)TC::SYM_RADIAL);
	_on_option_changed();
}

void TextureStudioWindow::_on_grid_toggled(bool p_on) {
	canvas->set_show_grid(p_on);
}

void TextureStudioWindow::_on_tile_view_toggled(bool p_on) {
	canvas->set_tiling_preview(p_on);
}

void TextureStudioWindow::_on_palette_pressed(int p_index) {
	static const uint32_t PALETTE[16] = {
		0x000000, 0xffffff, 0x7f7f7f, 0xc3c3c3, 0xb83a3a, 0xf08a2c, 0xf5d742, 0x4caf50,
		0x1f7a3d, 0x2ec4c4, 0x3b6fd8, 0x7a4bd8, 0xe56bb0, 0x7a4a2a, 0xe0ac8a, 0x8a5a3a
	};
	if (p_index < 0 || p_index >= 16) {
		return;
	}
	const uint32_t c = PALETTE[p_index];
	color_button->set_pick_color(Color(((c >> 16) & 0xff) / 255.0f, ((c >> 8) & 0xff) / 255.0f, (c & 0xff) / 255.0f, 1.0f));
}

void TextureStudioWindow::_on_zoom_in() {
	canvas->set_zoom_centered(canvas->get_zoom() * 1.5f);
}

void TextureStudioWindow::_on_zoom_out() {
	canvas->set_zoom_centered(canvas->get_zoom() / 1.5f);
}

void TextureStudioWindow::_on_zoom_100() {
	canvas->set_zoom_centered(1.0f);
}

void TextureStudioWindow::_on_fit() {
	canvas->fit_view();
}

// ---------------------------------------------------------------------------------------------
// History
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_undo() {
	if (adjust_active) {
		return;
	}
	_cancel_stroke();
	_after_history(doc.undo());
}

void TextureStudioWindow::_redo() {
	if (adjust_active) {
		return;
	}
	_cancel_stroke();
	_after_history(doc.redo());
}

void TextureStudioWindow::_after_history(const TC::UndoResult &p_result) {
	if (!p_result.applied) {
		return;
	}
	if (p_result.layer >= 0) {
		doc.set_active(p_result.layer);
	}
	if (p_result.structure_changed || p_result.rect.empty()) {
		_after_structure_change();
	} else {
		canvas->refresh(p_result.rect);
		_rebuild_layers();
		_update_history_buttons();
	}
	status->set_text(vformat(TTR("Undo / redo: %s"), stdstr_to_string(p_result.label)));
}

void TextureStudioWindow::_after_structure_change() {
	canvas->refresh_all();
	if (doc.width != shown_width || doc.height != shown_height) {
		shown_width = doc.width;
		shown_height = doc.height;
		canvas->fit_view();
	}
	_rebuild_layers();
	_update_history_buttons();
	_update_status(Vector2(), false);
}

void TextureStudioWindow::_update_history_buttons() {
	undo_button->set_disabled(!doc.can_undo());
	redo_button->set_disabled(!doc.can_redo());
	undo_button->set_tooltip_text(doc.can_undo() ? vformat(TTR("Undo %s (Ctrl+Z)"), stdstr_to_string(doc.undo_label())) : TTR("Nothing to undo"));
	redo_button->set_tooltip_text(doc.can_redo() ? vformat(TTR("Redo %s (Ctrl+Y)"), stdstr_to_string(doc.redo_label())) : TTR("Nothing to redo"));
}

// ---------------------------------------------------------------------------------------------
// Layers
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_rebuild_layers() {
	updating_ui = true;
	layer_list->clear();
	for (int i = (int)doc.layers.size() - 1; i >= 0; i--) {
		const TC::Layer &l = doc.layers[i];
		const int item = layer_list->add_item(stdstr_to_string(l.name), get_editor_theme_icon(l.visible ? SNAME("GuiVisibilityVisible") : SNAME("GuiVisibilityHidden")));
		layer_list->set_item_metadata(item, i);
		if (i == doc.active) {
			layer_list->select(item);
		}
	}
	updating_ui = false;
	_update_layer_controls();
}

void TextureStudioWindow::_update_layer_controls() {
	if (doc.active < 0 || doc.active >= (int)doc.layers.size()) {
		return;
	}
	const TC::Layer &l = doc.layers[doc.active];
	updating_ui = true;
	layer_visible_check->set_pressed_no_signal(l.visible);
	layer_name_edit->set_text(stdstr_to_string(l.name));
	layer_opacity_slider->set_value_no_signal(l.opacity * 100.0f);
	layer_blend_picker->select((int)l.blend);
	updating_ui = false;
}

void TextureStudioWindow::_on_layer_selected(int p_item) {
	if (updating_ui || p_item < 0) {
		return;
	}
	const int index = layer_list->get_item_metadata(p_item);
	_cancel_stroke();
	doc.set_active(index);
	_update_layer_controls();
	_update_status(Vector2(), false);
}

void TextureStudioWindow::_commit_layer_props() {
	if (updating_ui || doc.active < 0 || doc.active >= (int)doc.layers.size()) {
		return;
	}
	TC::LayerProps p = doc.layers[doc.active].props();
	p.name = layer_name_edit->get_text().utf8().get_data();
	p.visible = layer_visible_check->is_pressed();
	p.opacity = (float)layer_opacity_slider->get_value() / 100.0f;
	p.blend = (TC::BlendMode)layer_blend_picker->get_selected();
	doc.set_layer_props(doc.active, p);
	canvas->refresh_all();
	_rebuild_layers();
	_update_history_buttons();
}

void TextureStudioWindow::_on_layer_name_submitted(const String &p_text) {
	_commit_layer_props();
}

void TextureStudioWindow::_on_layer_property_changed(int p_index) {
	_commit_layer_props();
}

void TextureStudioWindow::_on_layer_visible_toggled(bool p_on) {
	_commit_layer_props();
}

void TextureStudioWindow::_on_layer_opacity_changed(double p_value) {
	if (updating_ui || doc.active < 0 || doc.active >= (int)doc.layers.size()) {
		return;
	}
	if (layer_slider_dragging) {
		// Live preview while dragging; the single undo step is recorded when the drag ends.
		doc.layers[doc.active].opacity = (float)p_value / 100.0f;
		canvas->refresh_all();
	} else {
		_commit_layer_props();
	}
}

void TextureStudioWindow::_on_layer_opacity_drag_started() {
	if (doc.active < 0 || doc.active >= (int)doc.layers.size()) {
		return;
	}
	layer_slider_dragging = true;
	layer_opacity_original = doc.layers[doc.active].opacity;
}

void TextureStudioWindow::_on_layer_opacity_drag_ended(bool p_changed) {
	if (!layer_slider_dragging) {
		return;
	}
	layer_slider_dragging = false;
	if (doc.active >= 0 && doc.active < (int)doc.layers.size()) {
		// Put the original back so that the history entry stores the right "before" value.
		doc.layers[doc.active].opacity = layer_opacity_original;
	}
	_commit_layer_props();
}

// ---------------------------------------------------------------------------------------------
// Menus
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_on_menu(int p_id) {
	if (adjust_active) {
		return;
	}
	switch (p_id) {
		case FILE_NEW:
			_open_new_dialog();
			break;
		case FILE_OPEN:
			_open_file_dialog(FILE_ACTION_OPEN);
			break;
		case FILE_SAVE_PNG:
			_open_file_dialog(FILE_ACTION_SAVE);
			break;
		case FILE_USE_ON_NODE:
			_use_on_selected_node();
			break;
		case EDIT_UNDO:
			_undo();
			break;
		case EDIT_REDO:
			_redo();
			break;
		case IMAGE_RESIZE:
			_open_resize_dialog();
			break;
		case IMAGE_ROTATE_CW:
			_cancel_stroke();
			doc.rotate_canvas(true);
			_after_structure_change();
			break;
		case IMAGE_ROTATE_CCW:
			_cancel_stroke();
			doc.rotate_canvas(false);
			_after_structure_change();
			break;
		case IMAGE_FLIP_H:
			_cancel_stroke();
			doc.flip_canvas(true);
			_after_structure_change();
			break;
		case IMAGE_FLIP_V:
			_cancel_stroke();
			doc.flip_canvas(false);
			_after_structure_change();
			break;
		case LAYER_ADD:
			_cancel_stroke();
			doc.add_layer();
			_after_structure_change();
			break;
		case LAYER_DUPLICATE:
			_cancel_stroke();
			doc.duplicate_layer(doc.active);
			_after_structure_change();
			break;
		case LAYER_DELETE:
			_cancel_stroke();
			if (!doc.delete_layer(doc.active)) {
				_show_message(TTR("A texture needs at least one layer."));
			}
			_after_structure_change();
			break;
		case LAYER_MERGE_DOWN:
			_cancel_stroke();
			if (!doc.merge_down(doc.active)) {
				_show_message(TTR("Select a layer that has another layer below it to merge down."));
			}
			_after_structure_change();
			break;
		case LAYER_MOVE_UP:
			_cancel_stroke();
			doc.move_layer(doc.active, doc.active + 1);
			_after_structure_change();
			break;
		case LAYER_MOVE_DOWN:
			_cancel_stroke();
			doc.move_layer(doc.active, doc.active - 1);
			_after_structure_change();
			break;
		case LAYER_CLEAR:
			_cancel_stroke();
			doc.clear_active();
			canvas->refresh_all();
			_update_history_buttons();
			break;
		case LAYER_FLIP_H:
			_cancel_stroke();
			doc.flip_active(true);
			canvas->refresh_all();
			_update_history_buttons();
			break;
		case LAYER_FLIP_V:
			_cancel_stroke();
			doc.flip_active(false);
			canvas->refresh_all();
			_update_history_buttons();
			break;
		case ADJUST_INVERT:
			_cancel_stroke();
			doc.invert_active();
			canvas->refresh_all();
			_update_history_buttons();
			break;
		case ADJUST_GRAYSCALE:
			_cancel_stroke();
			doc.grayscale_active();
			canvas->refresh_all();
			_update_history_buttons();
			break;
		case ADJUST_BRIGHTNESS_CONTRAST:
		case ADJUST_HUE_SATURATION:
			_open_adjust_dialog(p_id);
			break;
		default:
			break;
	}
}

// ---------------------------------------------------------------------------------------------
// Documents
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_request_replace(const Callable &p_then) {
	_cancel_stroke();
	if (!doc.can_undo()) {
		p_then.callv(Array());
		return;
	}
	pending_replace = p_then;
	discard_dialog->popup_centered();
}

void TextureStudioWindow::_run_pending_replace() {
	const Callable c = pending_replace;
	pending_replace = Callable();
	if (c.is_valid()) {
		c.callv(Array());
	}
}

void TextureStudioWindow::_open_new_dialog() {
	new_dialog->popup_centered();
}

void TextureStudioWindow::_on_new_preset_selected(int p_index) {
	const std::vector<TC::SizePreset> &presets = TC::size_presets();
	if (p_index >= 0 && p_index < (int)presets.size()) {
		new_width_spin->set_value(presets[p_index].width);
		new_height_spin->set_value(presets[p_index].height);
	}
}

void TextureStudioWindow::_create_new() {
	_request_replace(callable_mp(this, &TextureStudioWindow::_new_document).bind((int)new_width_spin->get_value(), (int)new_height_spin->get_value()));
}

void TextureStudioWindow::_new_document(int p_w, int p_h) {
	_cancel_stroke();
	doc.init(CLAMP(p_w, 1, MAX_CANVAS_SIZE), CLAMP(p_h, 1, MAX_CANVAS_SIZE));
	last_saved_path = String();
	shown_width = doc.width;
	shown_height = doc.height;
	canvas->set_document(&doc);
	_rebuild_layers();
	_update_history_buttons();
	_update_status(Vector2(), false);
}

void TextureStudioWindow::_open_resize_dialog() {
	resize_width_spin->set_value(doc.width);
	resize_height_spin->set_value(doc.height);
	resize_dialog->popup_centered();
}

void TextureStudioWindow::_apply_resize() {
	_cancel_stroke();
	const int w = CLAMP((int)resize_width_spin->get_value(), 1, MAX_CANVAS_SIZE);
	const int h = CLAMP((int)resize_height_spin->get_value(), 1, MAX_CANVAS_SIZE);
	doc.resize_canvas(w, h);
	_after_structure_change();
}

void TextureStudioWindow::_open_file_dialog(FileAction p_action) {
	file_action = p_action;
	file_dialog->clear_filters();
	file_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	if (p_action == FILE_ACTION_OPEN) {
		file_dialog->set_title(TTR("Open Image"));
		file_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
		file_dialog->add_filter("*.png,*.jpg,*.jpeg,*.webp,*.bmp,*.tga", TTR("Images"));
	} else {
		file_dialog->set_title(TTR("Save PNG"));
		file_dialog->set_file_mode(FileDialog::FILE_MODE_SAVE_FILE);
		file_dialog->add_filter("*.png", TTR("PNG image"));
		file_dialog->set_current_file(last_saved_path.is_empty() ? String("texture.png") : last_saved_path.get_file());
	}
	file_dialog->popup_file_dialog();
}

void TextureStudioWindow::_on_file_selected(const String &p_path) {
	if (file_action == FILE_ACTION_OPEN) {
		_request_replace(callable_mp(this, &TextureStudioWindow::_load_image_file).bind(p_path));
	} else {
		_save_png(p_path);
	}
}

void TextureStudioWindow::_load_image_file(const String &p_path) {
	Ref<Image> img = Image::load_from_file(p_path);
	if (img.is_null() || img->is_empty()) {
		_show_message(vformat(TTR("Could not read the image \"%s\"."), p_path));
		return;
	}
	if (img->is_compressed()) {
		img->decompress();
	}
	if (img->get_width() > MAX_CANVAS_SIZE || img->get_height() > MAX_CANVAS_SIZE) {
		_show_message(vformat(TTR("This image is %d x %d pixels. The largest supported size is %d x %d."), img->get_width(), img->get_height(), MAX_CANVAS_SIZE, MAX_CANVAS_SIZE));
		return;
	}
	img->convert(Image::FORMAT_RGBA8);
	_cancel_stroke();
	doc.init(img->get_width(), img->get_height());
	const Vector<uint8_t> data = img->get_data();
	std::vector<uint8_t> &dst = doc.layers[0].rgba;
	if ((size_t)data.size() == dst.size()) {
		std::memcpy(dst.data(), data.ptr(), dst.size());
	}
	doc.layers[0].name = p_path.get_file().get_basename().utf8().get_data();
	last_saved_path = String();
	shown_width = doc.width;
	shown_height = doc.height;
	canvas->set_document(&doc);
	_rebuild_layers();
	_update_history_buttons();
	status->set_text(vformat(TTR("Opened %s"), p_path.get_file()));
}

void TextureStudioWindow::_save_png(const String &p_path) {
	String path = p_path;
	if (path.get_extension().to_lower() != "png") {
		path += ".png";
	}
	const Ref<Image> img = canvas->get_composite_image();
	if (img.is_null()) {
		_show_message(TTR("There is nothing to save."));
		return;
	}
	const Error err = img->save_png(path);
	if (err != OK) {
		_show_message(vformat(TTR("Could not save \"%s\" (error %d)."), path, (int)err));
		return;
	}
	last_saved_path = path;
	status->set_text(vformat(TTR("Saved %s"), path));
}

void TextureStudioWindow::_use_on_selected_node() {
	_cancel_stroke();
	if (!EditorNode::get_singleton()->get_edited_scene()) {
		_show_message(TTR("Open a scene and select a node first."));
		return;
	}
	const TypedArray<Node> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_nodes();
	Node *node = selected.is_empty() ? nullptr : Object::cast_to<Node>(selected[0]);
	if (!node) {
		_show_message(TTR("Select a MeshInstance3D, Sprite2D, Sprite3D or TextureRect in the Scene tree first."));
		return;
	}
	const Ref<Image> img = canvas->get_composite_image();
	if (img.is_null()) {
		return;
	}
	const Ref<ImageTexture> tex = ImageTexture::create_from_image(img);
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();

	if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(node)) {
		if (mi->get_mesh().is_null() || mi->get_surface_override_material_count() < 1) {
			_show_message(TTR("This MeshInstance3D has no mesh, so there is no surface to put the texture on."));
			return;
		}
		const Ref<Material> old_material = mi->get_surface_override_material(0);
		Ref<StandardMaterial3D> material;
		const Ref<StandardMaterial3D> old_standard = old_material;
		if (old_standard.is_valid()) {
			material = old_standard->duplicate(); // keep the other settings of the existing material
		} else {
			material.instantiate();
		}
		material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, tex);
		material->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_NEAREST); // keeps pixel art crisp
		ur->create_action(TTR("Apply Texture Studio Texture"), UndoRedo::MERGE_DISABLE, mi);
		ur->add_do_method(mi, "set_surface_override_material", 0, material);
		ur->add_undo_method(mi, "set_surface_override_material", 0, old_material);
		ur->commit_action();
		status->set_text(TTR("Applied to the albedo of surface 0 of the selected MeshInstance3D (as an embedded texture)."));
		return;
	}
	if (Object::cast_to<Sprite2D>(node) || Object::cast_to<Sprite3D>(node) || Object::cast_to<TextureRect>(node)) {
		ur->create_action(TTR("Apply Texture Studio Texture"), UndoRedo::MERGE_DISABLE, node);
		ur->add_do_property(node, "texture", tex);
		ur->add_undo_property(node, "texture", node->get("texture"));
		ur->commit_action();
		status->set_text(TTR("Applied to the texture of the selected node (as an embedded texture)."));
		return;
	}
	_show_message(vformat(TTR("%s is not supported here. Select a MeshInstance3D, Sprite2D, Sprite3D or TextureRect."), node->get_class()));
}

void TextureStudioWindow::_show_message(const String &p_text) {
	message_dialog->set_text(p_text);
	message_dialog->popup_centered();
}

// ---------------------------------------------------------------------------------------------
// Adjustments with live preview
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_open_adjust_dialog(int p_kind) {
	_cancel_stroke();
	_cancel_adjust();
	adjust_kind = p_kind;
	const bool bc = p_kind == ADJUST_BRIGHTNESS_CONTRAST;
	if (!doc.begin_edit(bc ? "Brightness / Contrast" : "Hue / Saturation")) {
		return;
	}
	adjust_active = true;
	adjust_dialog->set_title(bc ? TTR("Brightness / Contrast") : TTR("Hue / Saturation"));
	adjust_label_a->set_text(bc ? TTR("Brightness") : TTR("Hue (degrees)"));
	adjust_label_b->set_text(bc ? TTR("Contrast") : TTR("Saturation"));
	adjust_slider_a->set_min(bc ? -100 : -180);
	adjust_slider_a->set_max(bc ? 100 : 180);
	adjust_slider_a->set_value_no_signal(0);
	adjust_slider_b->set_min(-100);
	adjust_slider_b->set_max(100);
	adjust_slider_b->set_value_no_signal(0);
	adjust_dialog->popup_centered();
}

void TextureStudioWindow::_on_adjust_changed(double p_value) {
	_apply_adjust_preview();
}

void TextureStudioWindow::_apply_adjust_preview() {
	if (!adjust_active || doc.active < 0 || doc.active >= (int)doc.layers.size()) {
		return;
	}
	TC::Layer &layer = doc.layers[doc.active];
	doc.revert_edit(); // back to the pixels from when the dialog opened
	const float a = (float)adjust_slider_a->get_value(), b = (float)adjust_slider_b->get_value();
	if (adjust_kind == ADJUST_BRIGHTNESS_CONTRAST) {
		TC::adjust_brightness_contrast(layer, a / 100.0f, b / 100.0f);
	} else {
		TC::adjust_hue_saturation(layer, a, b / 100.0f);
	}
	doc.mark_dirty(doc.canvas_rect());
	canvas->refresh_all();
}

void TextureStudioWindow::_confirm_adjust() {
	if (!adjust_active) {
		return;
	}
	doc.end_edit();
	adjust_active = false;
	adjust_kind = -1;
	canvas->refresh_all();
	_update_history_buttons();
}

void TextureStudioWindow::_cancel_adjust() {
	if (!adjust_active) {
		return;
	}
	doc.cancel_edit();
	adjust_active = false;
	adjust_kind = -1;
	canvas->refresh_all();
	_update_history_buttons();
}

// ---------------------------------------------------------------------------------------------
// Status, theme, visibility
// ---------------------------------------------------------------------------------------------

void TextureStudioWindow::_update_status(const Vector2 &p_pos, bool p_have_pos) {
	String text = vformat(TTR("%d x %d px   |   Layer %d of %d"), doc.width, doc.height, doc.active + 1, (int)doc.layers.size());
	if (p_have_pos) {
		const int x = (int)Math::floor(p_pos.x), y = (int)Math::floor(p_pos.y);
		if (x >= 0 && y >= 0 && x < doc.width && y < doc.height) {
			const TC::Color c = doc.sample_all(x, y);
			text += vformat("   |   x %d  y %d   |   RGBA %d, %d, %d, %d", x, y, (int)c.r, (int)c.g, (int)c.b, (int)c.a);
		}
	}
	status->set_text(text);
}

void TextureStudioWindow::_update_theme_icons() {
	static const char *ICONS[TOOL_COUNT] = { "Paint", "Eraser", "Bucket", "ColorPick", "Line", "Rectangle", "CircleShape2D" };
	for (int i = 0; i < TOOL_COUNT; i++) {
		if (tool_buttons[i]) {
			tool_buttons[i]->set_button_icon(get_editor_theme_icon(ICONS[i]));
		}
	}
	_rebuild_layers();
}

void TextureStudioWindow::_on_visibility_changed() {
	if (!is_visible()) {
		_cancel_stroke();
		_cancel_adjust();
	}
}

void TextureStudioWindow::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme_icons();
		} break;
	}
}

// ---------------------------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------------------------

TextureStudioWindow::TextureStudioWindow() {
	set_title(TTR("Texture Studio"));
	set_exclusive(false); // the scene tree and viewport must stay usable while this is open
	set_min_size(Size2i(1100, 640));
	set_ok_button_text(TTR("Close"));
	set_hide_on_ok(true);
	set_close_on_escape(false); // Escape cancels a stroke in progress instead

	const TC::SizePreset &first_preset = TC::size_presets()[0];
	doc.init(first_preset.width, first_preset.height);
	shown_width = doc.width;
	shown_height = doc.height;

	VBoxContainer *main = memnew(VBoxContainer);
	add_child(main);

	// ----- Menu bar -----
	HBoxContainer *menus = memnew(HBoxContainer);
	main->add_child(menus);

	struct MenuItem {
		const char *text;
		int id; // -1 = separator
	};
	auto add_menu = [&](const char *p_title, const char *p_tooltip, const std::vector<MenuItem> &p_items) {
		MenuButton *mb = memnew(MenuButton);
		mb->set_text(TTR(p_title));
		mb->set_flat(false);
		mb->set_tooltip_text(TTR(p_tooltip));
		PopupMenu *pm = mb->get_popup();
		for (const MenuItem &it : p_items) {
			if (it.id < 0) {
				pm->add_separator();
			} else {
				pm->add_item(TTR(it.text), it.id);
			}
		}
		pm->connect(SceneStringName(id_pressed), callable_mp(this, &TextureStudioWindow::_on_menu));
		menus->add_child(mb);
	};
	add_menu("File", "New, open and save.", { { "New...", FILE_NEW }, { "Open Image...", FILE_OPEN }, { "Save PNG...", FILE_SAVE_PNG }, { "", -1 }, { "Use on Selected Node", FILE_USE_ON_NODE } });
	add_menu("Edit", "Undo and redo.", { { "Undo", EDIT_UNDO }, { "Redo", EDIT_REDO } });
	add_menu("Image", "Whole-texture changes.", { { "Resize Canvas...", IMAGE_RESIZE }, { "", -1 }, { "Rotate Clockwise", IMAGE_ROTATE_CW }, { "Rotate Counter-clockwise", IMAGE_ROTATE_CCW }, { "Flip Horizontally", IMAGE_FLIP_H }, { "Flip Vertically", IMAGE_FLIP_V } });
	add_menu("Layer", "Layer actions.", { { "Add Layer", LAYER_ADD }, { "Duplicate Layer", LAYER_DUPLICATE }, { "Delete Layer", LAYER_DELETE }, { "Merge Down", LAYER_MERGE_DOWN }, { "", -1 }, { "Move Up", LAYER_MOVE_UP }, { "Move Down", LAYER_MOVE_DOWN }, { "", -1 }, { "Clear Layer", LAYER_CLEAR }, { "Flip Layer Horizontally", LAYER_FLIP_H }, { "Flip Layer Vertically", LAYER_FLIP_V } });
	add_menu("Adjust", "Colour adjustments of the active layer.", { { "Invert", ADJUST_INVERT }, { "Grayscale", ADJUST_GRAYSCALE }, { "Brightness / Contrast...", ADJUST_BRIGHTNESS_CONTRAST }, { "Hue / Saturation...", ADJUST_HUE_SATURATION } });

	menus->add_child(memnew(VSeparator));
	undo_button = memnew(Button);
	undo_button->set_text(TTR("Undo"));
	undo_button->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_undo));
	menus->add_child(undo_button);
	redo_button = memnew(Button);
	redo_button->set_text(TTR("Redo"));
	redo_button->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_redo));
	menus->add_child(redo_button);
	Control *menu_spacer = memnew(Control);
	menu_spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	menus->add_child(menu_spacer);
	Button *use_button = memnew(Button);
	use_button->set_text(TTR("Use on Selected Node"));
	use_button->set_tooltip_text(TTR("Put the texture on the node selected in the Scene tree: a MeshInstance3D (albedo of surface 0), Sprite2D, Sprite3D or TextureRect. One undoable step."));
	use_button->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_use_on_selected_node));
	menus->add_child(use_button);

	// ----- Body -----
	HBoxContainer *body = memnew(HBoxContainer);
	body->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main->add_child(body);

	// Left column: tools and options.
	ScrollContainer *left_scroll = memnew(ScrollContainer);
	left_scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	left_scroll->set_custom_minimum_size(Size2(260, 0));
	body->add_child(left_scroll);
	VBoxContainer *left = memnew(VBoxContainer);
	left->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	left_scroll->add_child(left);

	left->add_child(make_heading(TTR("Tools")));
	GridContainer *tool_grid = memnew(GridContainer);
	tool_grid->set_columns(2);
	left->add_child(tool_grid);
	tool_group.instantiate();
	static const char *TOOL_NAMES[TOOL_COUNT] = { "Brush (B)", "Eraser (E)", "Fill (G)", "Picker (I)", "Line (L)", "Rectangle (R)", "Ellipse (O)" };
	static const char *TOOL_TIPS[TOOL_COUNT] = {
		"Paint. Right mouse button erases.",
		"Erase to transparent.",
		"Fill a region of similar colour. Uses the tolerance and contiguous options below.",
		"Pick a colour from the picture. Alt picks from the active layer only.",
		"Drag to draw a line. Right mouse button erases.",
		"Drag to draw a rectangle (outline or filled).",
		"Drag to draw an ellipse (outline or filled).",
	};
	for (int i = 0; i < TOOL_COUNT; i++) {
		Button *b = memnew(Button);
		b->set_text(TTR(TOOL_NAMES[i]));
		b->set_tooltip_text(TTR(TOOL_TIPS[i]));
		b->set_toggle_mode(true);
		b->set_button_group(tool_group);
		b->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		b->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
		b->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_select_tool).bind(i));
		tool_grid->add_child(b);
		tool_buttons[i] = b;
	}
	tool_buttons[TOOL_BRUSH]->set_pressed(true);

	left->add_child(make_heading(TTR("Colour")));
	color_button = memnew(ColorPickerButton);
	color_button->set_custom_minimum_size(Size2(0, 30));
	color_button->set_edit_alpha(false);
	color_button->set_pick_color(Color(0.23f, 0.55f, 0.9f));
	color_button->set_tooltip_text(TTR("The painting colour. Use Opacity below for see-through paint."));
	left->add_child(color_button);
	GridContainer *palette = memnew(GridContainer);
	palette->set_columns(8);
	left->add_child(palette);
	static const uint32_t SWATCHES[16] = {
		0x000000, 0xffffff, 0x7f7f7f, 0xc3c3c3, 0xb83a3a, 0xf08a2c, 0xf5d742, 0x4caf50,
		0x1f7a3d, 0x2ec4c4, 0x3b6fd8, 0x7a4bd8, 0xe56bb0, 0x7a4a2a, 0xe0ac8a, 0x8a5a3a
	};
	for (int i = 0; i < 16; i++) {
		Button *sw = memnew(Button);
		sw->set_custom_minimum_size(Size2(26, 22));
		const uint32_t c = SWATCHES[i];
		const Color col(((c >> 16) & 0xff) / 255.0f, ((c >> 8) & 0xff) / 255.0f, (c & 0xff) / 255.0f);
		Ref<StyleBoxFlat> sb;
		sb.instantiate();
		sb->set_bg_color(col);
		sb->set_border_width_all(1);
		sb->set_border_color(Color(0, 0, 0, 0.6f));
		sw->add_theme_style_override("normal", sb);
		Ref<StyleBoxFlat> sb_hover = sb->duplicate();
		sb_hover->set_border_width_all(2);
		sb_hover->set_border_color(Color(1, 1, 1, 0.9f));
		sw->add_theme_style_override("hover", sb_hover);
		sw->add_theme_style_override("pressed", sb_hover);
		sw->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_on_palette_pressed).bind(i));
		palette->add_child(sw);
	}

	left->add_child(make_heading(TTR("Brush")));
	size_spin = make_spin(1, 256, 1, 1, " px");
	size_spin->set_tooltip_text(TTR("Brush width in pixels. [ and ] change it."));
	size_spin->connect(SceneStringName(value_changed), callable_mp(this, &TextureStudioWindow::_on_option_changed_value));
	left->add_child(make_row(TTR("Size"), size_spin));
	hardness_slider = make_slider(0, 100, 80, 1);
	hardness_slider->set_tooltip_text(TTR("Edge softness of the round brush. Ignored by the pixel-art brush."));
	left->add_child(make_row(TTR("Hardness"), hardness_slider));
	opacity_slider = make_slider(1, 100, 100, 1);
	opacity_slider->set_tooltip_text(TTR("How strongly one brush stamp, shape or fill paints."));
	left->add_child(make_row(TTR("Opacity"), opacity_slider));
	pixel_art_check = memnew(CheckBox);
	pixel_art_check->set_text(TTR("Pixel-art brush (hard square)"));
	pixel_art_check->set_pressed(true);
	pixel_art_check->set_tooltip_text(TTR("Hard square brush with no smoothing and gap-free strokes. Turn off for a soft round brush."));
	pixel_art_check->connect(SceneStringName(toggled), callable_mp(this, &TextureStudioWindow::_on_option_changed).unbind(1));
	left->add_child(pixel_art_check);

	left->add_child(make_heading(TTR("Symmetry")));
	symmetry_picker = memnew(OptionButton);
	symmetry_picker->add_item(TTR("None"), TC::SYM_NONE);
	symmetry_picker->add_item(TTR("Mirror left / right"), TC::SYM_MIRROR_X);
	symmetry_picker->add_item(TTR("Mirror up / down"), TC::SYM_MIRROR_Y);
	symmetry_picker->add_item(TTR("Mirror both"), TC::SYM_MIRROR_BOTH);
	symmetry_picker->add_item(TTR("Radial"), TC::SYM_RADIAL);
	symmetry_picker->connect(SceneStringName(item_selected), callable_mp(this, &TextureStudioWindow::_on_symmetry_changed));
	left->add_child(symmetry_picker);
	radial_spin = make_spin(2, 16, 4, 1, TTR(" copies"));
	radial_spin->set_editable(false);
	radial_spin->connect(SceneStringName(value_changed), callable_mp(this, &TextureStudioWindow::_on_option_changed_value));
	left->add_child(make_row(TTR("Radial"), radial_spin));

	left->add_child(make_heading(TTR("Tiling")));
	wrap_check = memnew(CheckBox);
	wrap_check->set_text(TTR("Paint wraps around the edges"));
	wrap_check->set_tooltip_text(TTR("Paint that leaves one edge comes back on the opposite edge, so the texture tiles without seams."));
	left->add_child(wrap_check);
	tile_view_check = memnew(CheckBox);
	tile_view_check->set_text(TTR("Show 3 x 3 tiles"));
	tile_view_check->connect(SceneStringName(toggled), callable_mp(this, &TextureStudioWindow::_on_tile_view_toggled));
	left->add_child(tile_view_check);

	left->add_child(make_heading(TTR("Shapes and fill")));
	fill_shapes_check = memnew(CheckBox);
	fill_shapes_check->set_text(TTR("Filled shapes"));
	left->add_child(fill_shapes_check);
	thickness_spin = make_spin(1, 64, 1, 1, " px");
	left->add_child(make_row(TTR("Thickness"), thickness_spin));
	tolerance_spin = make_spin(0, 255, 0, 1);
	tolerance_spin->set_tooltip_text(TTR("How different (per channel) a pixel may be and still be filled."));
	left->add_child(make_row(TTR("Tolerance"), tolerance_spin));
	contiguous_check = memnew(CheckBox);
	contiguous_check->set_text(TTR("Contiguous fill"));
	contiguous_check->set_pressed(true);
	contiguous_check->set_tooltip_text(TTR("On: only touching pixels. Off: every matching pixel of the layer."));
	left->add_child(contiguous_check);

	left->add_child(make_heading(TTR("View")));
	grid_check = memnew(CheckBox);
	grid_check->set_text(TTR("Pixel grid (zoomed in)"));
	grid_check->set_pressed(true);
	grid_check->connect(SceneStringName(toggled), callable_mp(this, &TextureStudioWindow::_on_grid_toggled));
	left->add_child(grid_check);

	// Centre: canvas.
	canvas = memnew(TextureCanvas);
	canvas->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	canvas->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	canvas->set_custom_minimum_size(Size2(480, 360));
	canvas->connect("canvas_pressed", callable_mp(this, &TextureStudioWindow::_on_canvas_pressed));
	canvas->connect("canvas_dragged", callable_mp(this, &TextureStudioWindow::_on_canvas_dragged));
	canvas->connect("canvas_released", callable_mp(this, &TextureStudioWindow::_on_canvas_released));
	canvas->connect("canvas_hovered", callable_mp(this, &TextureStudioWindow::_on_canvas_hovered));
	canvas->connect("view_changed", callable_mp(this, &TextureStudioWindow::_on_canvas_view_changed));
	canvas->connect("action_requested", callable_mp(this, &TextureStudioWindow::_on_canvas_action));
	body->add_child(canvas);
	canvas->set_document(&doc);

	// Right column: layers.
	VBoxContainer *right = memnew(VBoxContainer);
	right->set_custom_minimum_size(Size2(240, 0));
	body->add_child(right);
	right->add_child(make_heading(TTR("Layers (top first)")));
	layer_list = memnew(ItemList);
	layer_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	layer_list->set_custom_minimum_size(Size2(0, 160));
	layer_list->connect(SceneStringName(item_selected), callable_mp(this, &TextureStudioWindow::_on_layer_selected));
	right->add_child(layer_list);

	struct LayerButton {
		const char *text;
		const char *tip;
		int id;
	};
	const LayerButton layer_buttons[] = {
		{ "Add", "Add an empty layer above the selected one.", LAYER_ADD },
		{ "Copy", "Duplicate the selected layer.", LAYER_DUPLICATE },
		{ "Delete", "Delete the selected layer.", LAYER_DELETE },
		{ "Merge", "Merge the selected layer into the one below it.", LAYER_MERGE_DOWN },
		{ "Up", "Move the layer up in the stack.", LAYER_MOVE_UP },
		{ "Down", "Move the layer down in the stack.", LAYER_MOVE_DOWN },
	};
	GridContainer *layer_grid = memnew(GridContainer);
	layer_grid->set_columns(3);
	right->add_child(layer_grid);
	for (const LayerButton &lb : layer_buttons) {
		Button *b = memnew(Button);
		b->set_text(TTR(lb.text));
		b->set_tooltip_text(TTR(lb.tip));
		b->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		b->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_on_menu).bind(lb.id));
		layer_grid->add_child(b);
	}

	right->add_child(make_heading(TTR("Selected layer")));
	layer_name_edit = memnew(LineEdit);
	layer_name_edit->connect(SceneStringName(text_submitted), callable_mp(this, &TextureStudioWindow::_on_layer_name_submitted));
	right->add_child(make_row(TTR("Name"), layer_name_edit));
	layer_visible_check = memnew(CheckBox);
	layer_visible_check->set_text(TTR("Visible"));
	layer_visible_check->set_pressed(true);
	layer_visible_check->connect(SceneStringName(toggled), callable_mp(this, &TextureStudioWindow::_on_layer_visible_toggled));
	right->add_child(layer_visible_check);
	layer_opacity_slider = make_slider(0, 100, 100, 1);
	layer_opacity_slider->connect(SceneStringName(value_changed), callable_mp(this, &TextureStudioWindow::_on_layer_opacity_changed));
	layer_opacity_slider->connect("drag_started", callable_mp(this, &TextureStudioWindow::_on_layer_opacity_drag_started));
	layer_opacity_slider->connect("drag_ended", callable_mp(this, &TextureStudioWindow::_on_layer_opacity_drag_ended));
	right->add_child(make_row(TTR("Opacity"), layer_opacity_slider));
	layer_blend_picker = memnew(OptionButton);
	for (int i = 0; i < TC::BLEND_COUNT; i++) {
		layer_blend_picker->add_item(TTR(TC::blend_mode_name((TC::BlendMode)i)), i);
	}
	layer_blend_picker->connect(SceneStringName(item_selected), callable_mp(this, &TextureStudioWindow::_on_layer_property_changed));
	right->add_child(make_row(TTR("Blend"), layer_blend_picker));

	// ----- Bottom bar -----
	HBoxContainer *bottom = memnew(HBoxContainer);
	main->add_child(bottom);
	status = memnew(Label);
	status->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	status->set_clip_text(true);
	bottom->add_child(status);
	Button *zoom_out = memnew(Button);
	zoom_out->set_text("-");
	zoom_out->set_tooltip_text(TTR("Zoom out (mouse wheel)"));
	zoom_out->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_on_zoom_out));
	bottom->add_child(zoom_out);
	zoom_label = make_label("100%");
	zoom_label->set_custom_minimum_size(Size2(56, 0));
	zoom_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	bottom->add_child(zoom_label);
	Button *zoom_in = memnew(Button);
	zoom_in->set_text("+");
	zoom_in->set_tooltip_text(TTR("Zoom in (mouse wheel)"));
	zoom_in->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_on_zoom_in));
	bottom->add_child(zoom_in);
	Button *zoom_100 = memnew(Button);
	zoom_100->set_text("1:1");
	zoom_100->set_tooltip_text(TTR("Actual size (1)"));
	zoom_100->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_on_zoom_100));
	bottom->add_child(zoom_100);
	Button *fit = memnew(Button);
	fit->set_text(TTR("Fit"));
	fit->set_tooltip_text(TTR("Fit the picture in the window (F). Hold Space and drag, or use the middle mouse button, to pan."));
	fit->connect(SceneStringName(pressed), callable_mp(this, &TextureStudioWindow::_on_fit));
	bottom->add_child(fit);

	// ----- Dialogs -----
	new_dialog = memnew(ConfirmationDialog);
	new_dialog->set_title(TTR("New Texture"));
	new_dialog->get_ok_button()->set_text(TTR("Create"));
	new_dialog->connect(SceneStringName(confirmed), callable_mp(this, &TextureStudioWindow::_create_new));
	VBoxContainer *new_box = memnew(VBoxContainer);
	new_dialog->add_child(new_box);
	new_preset_picker = memnew(OptionButton);
	{
		const std::vector<TC::SizePreset> &presets = TC::size_presets();
		for (size_t i = 0; i < presets.size(); i++) {
			new_preset_picker->add_item(TTR(presets[i].name), (int)i);
		}
	}
	new_preset_picker->connect(SceneStringName(item_selected), callable_mp(this, &TextureStudioWindow::_on_new_preset_selected));
	new_box->add_child(make_row(TTR("Preset"), new_preset_picker));
	new_width_spin = make_spin(1, MAX_CANVAS_SIZE, 64, 1, " px");
	new_box->add_child(make_row(TTR("Width"), new_width_spin));
	new_height_spin = make_spin(1, MAX_CANVAS_SIZE, 64, 1, " px");
	new_box->add_child(make_row(TTR("Height"), new_height_spin));
	add_child(new_dialog);

	resize_dialog = memnew(ConfirmationDialog);
	resize_dialog->set_title(TTR("Resize Canvas"));
	resize_dialog->get_ok_button()->set_text(TTR("Resize"));
	resize_dialog->connect(SceneStringName(confirmed), callable_mp(this, &TextureStudioWindow::_apply_resize));
	VBoxContainer *resize_box = memnew(VBoxContainer);
	resize_dialog->add_child(resize_box);
	resize_box->add_child(make_label(TTR("Scales every layer (nearest neighbour, so pixel art stays crisp).")));
	resize_width_spin = make_spin(1, MAX_CANVAS_SIZE, 64, 1, " px");
	resize_box->add_child(make_row(TTR("Width"), resize_width_spin));
	resize_height_spin = make_spin(1, MAX_CANVAS_SIZE, 64, 1, " px");
	resize_box->add_child(make_row(TTR("Height"), resize_height_spin));
	add_child(resize_dialog);

	adjust_dialog = memnew(ConfirmationDialog);
	adjust_dialog->get_ok_button()->set_text(TTR("Apply"));
	adjust_dialog->set_exclusive(true);
	adjust_dialog->connect(SceneStringName(confirmed), callable_mp(this, &TextureStudioWindow::_confirm_adjust));
	adjust_dialog->connect("canceled", callable_mp(this, &TextureStudioWindow::_cancel_adjust));
	VBoxContainer *adjust_box = memnew(VBoxContainer);
	adjust_box->set_custom_minimum_size(Size2(360, 0));
	adjust_dialog->add_child(adjust_box);
	adjust_label_a = make_label("");
	adjust_box->add_child(adjust_label_a);
	adjust_slider_a = make_slider(-100, 100, 0, 1);
	adjust_slider_a->connect(SceneStringName(value_changed), callable_mp(this, &TextureStudioWindow::_on_adjust_changed));
	adjust_box->add_child(adjust_slider_a);
	adjust_label_b = make_label("");
	adjust_box->add_child(adjust_label_b);
	adjust_slider_b = make_slider(-100, 100, 0, 1);
	adjust_slider_b->connect(SceneStringName(value_changed), callable_mp(this, &TextureStudioWindow::_on_adjust_changed));
	adjust_box->add_child(adjust_slider_b);
	add_child(adjust_dialog);

	discard_dialog = memnew(ConfirmationDialog);
	discard_dialog->set_title(TTR("Discard Texture?"));
	discard_dialog->set_text(TTR("The current texture has changes that are not saved. Replace it anyway?\n(Use File > Save PNG first to keep it.)"));
	discard_dialog->get_ok_button()->set_text(TTR("Replace"));
	discard_dialog->connect(SceneStringName(confirmed), callable_mp(this, &TextureStudioWindow::_run_pending_replace));
	add_child(discard_dialog);

	message_dialog = memnew(AcceptDialog);
	message_dialog->set_title(TTR("Texture Studio"));
	add_child(message_dialog);

	file_dialog = memnew(EditorFileDialog);
	file_dialog->connect("file_selected", callable_mp(this, &TextureStudioWindow::_on_file_selected));
	add_child(file_dialog);

	connect(SceneStringName(visibility_changed), callable_mp(this, &TextureStudioWindow::_on_visibility_changed));

	// The layer list needs theme icons, which do not exist yet in a constructor (the first real run warned
	// "Attempting to access theme items too early"). NOTIFICATION_ENTER_TREE calls _update_theme_icons(), which
	// calls _rebuild_layers(), so the list is filled as soon as the window is in the tree.
	_update_history_buttons();
	_update_cursor();
	_update_status(Vector2(), false);
}

void TextureStudioWindow::_bind_methods() {
}
