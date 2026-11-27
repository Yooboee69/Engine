/**************************************************************************/
/*  texture_canvas.h                                                      */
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

#include "core/io/image.h"
#include "scene/gui/control.h"
#include "scene/resources/image_texture.h"

// The picture area of the Texture Studio: draws the composited document on a checkerboard with zoom,
// pan, a pixel grid, symmetry guides, a tiling preview and a brush cursor. It is a view: it never edits
// the document. Mouse input is reported in image coordinates through signals; the owner paints.
class TextureCanvas : public Control {
	GDCLASS(TextureCanvas, Control);

	TextureCore::Document *doc = nullptr;
	Vector<uint8_t> buffer; // composite, RGBA8, width * height * 4
	Ref<Image> image;
	Ref<ImageTexture> texture;
	bool texture_dirty = true;
	int buffer_w = 0;
	int buffer_h = 0;

	float zoom = 8.0f;
	Point2 offset; // control position of the image's top-left corner
	bool view_initialised = false;
	bool show_grid = true;
	bool tiling = false;
	TextureCore::Symmetry symmetry = TextureCore::SYM_NONE;
	int radial_count = 4;

	bool cursor_visible = false;
	Point2 cursor_pos; // image coordinates
	int cursor_size = 8; // brush diameter in image pixels
	bool cursor_pixel = false; // square pixel-art brush instead of a round one

	int active_button = 0; // mouse button that started a stroke, 0 = none
	bool panning = false;
	int pan_button = 0;
	bool space_held = false;
	Point2 pan_from;
	Point2 pan_start_offset;
	Point2 last_image_pos;

	void _sync_texture();
	void _draw_checkerboard(const Rect2 &p_visible, const Rect2 &p_image_rect);
	void _draw_grid(const Rect2 &p_visible, const Rect2 &p_image_rect);
	void _draw_symmetry_guides(const Rect2 &p_image_rect);
	void _draw_cursor();
	void _clamp_view();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static constexpr float MIN_ZOOM = 0.25f;
	static constexpr float MAX_ZOOM = 128.0f;

	virtual void gui_input(const Ref<InputEvent> &p_event) override;

	void set_document(TextureCore::Document *p_doc);
	// Recomposites p_region (image pixels) and schedules a redraw.
	void refresh(const TextureCore::Rect &p_region);
	// Recomposites everything (after a size change, undo of a structure edit, a new document...).
	void refresh_all();

	void fit_view();
	void set_zoom(float p_zoom, const Point2 &p_anchor);
	void set_zoom_centered(float p_zoom);
	float get_zoom() const { return zoom; }
	Point2 screen_to_image(const Point2 &p_pos) const { return (p_pos - offset) / zoom; }

	void set_show_grid(bool p_on);
	void set_tiling_preview(bool p_on);
	void set_symmetry_guides(TextureCore::Symmetry p_symmetry, int p_radial_count);
	void set_cursor_brush(int p_diameter_pixels, bool p_pixel_art);

	// A copy of the composite as an Image (RGBA8), for saving and for use as a texture.
	Ref<Image> get_composite_image() const;
};
