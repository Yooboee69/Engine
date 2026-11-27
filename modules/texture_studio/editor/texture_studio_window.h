/**************************************************************************/
/*  texture_studio_window.h                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "../texture_core.h"
#include "texture_canvas.h"

#include "scene/gui/dialogs.h"

class Button;
class ButtonGroup;
class CheckBox;
class ColorPickerButton;
class EditorFileDialog;
class HSlider;
class ItemList;
class Label;
class LineEdit;
class MenuButton;
class OptionButton;
class SpinBox;

// A stand-alone texture painting window, opened from the "Textures" button in the title bar. Paint
// pixel art or textures on layers, with mirror / radial symmetry and seamless tiling, then save a PNG
// or put the texture straight onto the selected node.
class TextureStudioWindow : public AcceptDialog {
	GDCLASS(TextureStudioWindow, AcceptDialog);

	enum Tool {
		TOOL_BRUSH,
		TOOL_ERASER,
		TOOL_FILL,
		TOOL_PICKER,
		TOOL_LINE,
		TOOL_RECT,
		TOOL_ELLIPSE,
		TOOL_COUNT,
	};

	enum MenuId {
		FILE_NEW,
		FILE_OPEN,
		FILE_SAVE_PNG,
		FILE_USE_ON_NODE,
		EDIT_UNDO,
		EDIT_REDO,
		IMAGE_RESIZE,
		IMAGE_ROTATE_CW,
		IMAGE_ROTATE_CCW,
		IMAGE_FLIP_H,
		IMAGE_FLIP_V,
		LAYER_ADD,
		LAYER_DUPLICATE,
		LAYER_DELETE,
		LAYER_MERGE_DOWN,
		LAYER_MOVE_UP,
		LAYER_MOVE_DOWN,
		LAYER_CLEAR,
		LAYER_FLIP_H,
		LAYER_FLIP_V,
		ADJUST_INVERT,
		ADJUST_GRAYSCALE,
		ADJUST_BRIGHTNESS_CONTRAST,
		ADJUST_HUE_SATURATION,
	};

	enum FileAction {
		FILE_ACTION_OPEN,
		FILE_ACTION_SAVE,
	};

	TextureCore::Document doc;
	TextureCanvas *canvas = nullptr;
	Tool tool = TOOL_BRUSH;
	Ref<ButtonGroup> tool_group;
	Button *tool_buttons[TOOL_COUNT] = {};

	// Left column.
	ColorPickerButton *color_button = nullptr;
	SpinBox *size_spin = nullptr;
	HSlider *hardness_slider = nullptr;
	HSlider *opacity_slider = nullptr;
	CheckBox *pixel_art_check = nullptr;
	OptionButton *symmetry_picker = nullptr;
	SpinBox *radial_spin = nullptr;
	CheckBox *wrap_check = nullptr;
	CheckBox *tile_view_check = nullptr;
	CheckBox *grid_check = nullptr;
	CheckBox *fill_shapes_check = nullptr;
	SpinBox *thickness_spin = nullptr;
	SpinBox *tolerance_spin = nullptr;
	CheckBox *contiguous_check = nullptr;

	// Right column.
	ItemList *layer_list = nullptr;
	CheckBox *layer_visible_check = nullptr;
	LineEdit *layer_name_edit = nullptr;
	HSlider *layer_opacity_slider = nullptr;
	OptionButton *layer_blend_picker = nullptr;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;

	Label *status = nullptr;
	Label *zoom_label = nullptr;

	// Dialogs.
	ConfirmationDialog *new_dialog = nullptr;
	OptionButton *new_preset_picker = nullptr;
	SpinBox *new_width_spin = nullptr;
	SpinBox *new_height_spin = nullptr;
	ConfirmationDialog *resize_dialog = nullptr;
	SpinBox *resize_width_spin = nullptr;
	SpinBox *resize_height_spin = nullptr;
	ConfirmationDialog *adjust_dialog = nullptr;
	Label *adjust_label_a = nullptr;
	Label *adjust_label_b = nullptr;
	HSlider *adjust_slider_a = nullptr;
	HSlider *adjust_slider_b = nullptr;
	ConfirmationDialog *discard_dialog = nullptr;
	AcceptDialog *message_dialog = nullptr;
	EditorFileDialog *file_dialog = nullptr;

	// State.
	bool stroking = false;
	int stroke_button = 0;
	Point2i stroke_start;
	bool updating_ui = false;
	bool layer_slider_dragging = false;
	float layer_opacity_original = 1.0f;
	int adjust_kind = -1; // ADJUST_BRIGHTNESS_CONTRAST or ADJUST_HUE_SATURATION while the dialog is open
	bool adjust_active = false;
	FileAction file_action = FILE_ACTION_OPEN;
	Callable pending_replace;
	String last_saved_path;
	int shown_width = 0;
	int shown_height = 0;

	// Building blocks.
	TextureCore::Brush _make_brush(bool p_erase) const;
	TextureCore::PaintOptions _make_options() const;
	TextureCore::ShapeStyle _make_shape_style(bool p_erase) const;
	TextureCore::FillStyle _make_fill_style() const;
	void _color_to_bytes(uint8_t &r_r, uint8_t &r_g, uint8_t &r_b) const;
	void _draw_shape_preview(const Point2i &p_to);

	// Canvas events.
	void _on_canvas_pressed(const Vector2 &p_pos, int p_button, bool p_shift, bool p_alt);
	void _on_canvas_dragged(const Vector2 &p_from, const Vector2 &p_to, int p_button);
	void _on_canvas_released(const Vector2 &p_pos, int p_button);
	void _on_canvas_hovered(const Vector2 &p_pos);
	void _on_canvas_view_changed();
	void _on_canvas_action(const String &p_action);
	void _pick_color_at(const Vector2 &p_pos, bool p_layer_only);
	void _cancel_stroke();

	// Tools and options.
	void _select_tool(int p_tool);
	void _on_option_changed();
	void _on_option_changed_value(double p_value);
	void _on_symmetry_changed(int p_index);
	void _on_grid_toggled(bool p_on);
	void _on_tile_view_toggled(bool p_on);
	void _on_palette_pressed(int p_index);
	void _update_cursor();
	void _on_zoom_in();
	void _on_zoom_out();
	void _on_zoom_100();
	void _on_fit();

	// Menus and history.
	void _on_menu(int p_id);
	void _undo();
	void _redo();
	void _after_history(const TextureCore::UndoResult &p_result);
	void _after_structure_change();
	void _update_history_buttons();

	// Layers.
	void _rebuild_layers();
	void _update_layer_controls();
	void _on_layer_selected(int p_item);
	void _commit_layer_props();
	void _on_layer_name_submitted(const String &p_text);
	void _on_layer_property_changed(int p_index);
	void _on_layer_visible_toggled(bool p_on);
	void _on_layer_opacity_changed(double p_value);
	void _on_layer_opacity_drag_started();
	void _on_layer_opacity_drag_ended(bool p_changed);

	// Documents and files.
	void _request_replace(const Callable &p_then);
	void _run_pending_replace();
	void _open_new_dialog();
	void _on_new_preset_selected(int p_index);
	void _create_new();
	void _new_document(int p_w, int p_h);
	void _open_resize_dialog();
	void _apply_resize();
	void _open_file_dialog(FileAction p_action);
	void _on_file_selected(const String &p_path);
	void _load_image_file(const String &p_path);
	void _save_png(const String &p_path);
	void _use_on_selected_node();
	void _show_message(const String &p_text);

	// Adjustments with live preview.
	void _open_adjust_dialog(int p_kind);
	void _on_adjust_changed(double p_value);
	void _apply_adjust_preview();
	void _confirm_adjust();
	void _cancel_adjust();

	void _update_status(const Vector2 &p_pos, bool p_have_pos);
	void _update_theme_icons();
	void _on_visibility_changed();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	TextureStudioWindow();
};
