/**************************************************************************/
/*  mesh_painter.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "paint_core.h"

#include "core/io/image.h"
#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/mesh.h"

#include <vector>

class MeshPainter : public RefCounted {
	GDCLASS(MeshPainter, RefCounted);

	PaintCore::Canvas canvas;
	std::vector<float> positions, uvs;
	std::vector<uint32_t> indices;
	Ref<ImageTexture> texture;
	bool auto_update = true;
	bool texture_dirty = false;

	std::vector<std::vector<uint8_t>> undo_stack;
	std::vector<std::vector<uint8_t>> redo_stack;
	bool stroke_active = false;
	bool has_last = false;
	float last_x = 0.0f, last_y = 0.0f;

	PaintCore::Brush _make_brush(const Color &p_color, float p_radius, float p_hardness, float p_opacity, bool p_erase) const;
	void _paint_pixel(float p_px, float p_py, const PaintCore::Brush &p_brush);
	void _push_undo();

protected:
	static void _bind_methods();

public:
	Error setup(const Ref<Mesh> &p_mesh, const Vector2i &p_texture_size = Vector2i(1024, 1024), const Color &p_base_color = Color(1, 1, 1, 1));

	void begin_stroke();
	void end_stroke();
	bool paint_ray(const Vector3 &p_origin, const Vector3 &p_direction, const Color &p_color, float p_radius = 12.0f, float p_hardness = 0.5f, float p_opacity = 1.0f, bool p_erase = false);
	void paint_uv(const Vector2 &p_uv, const Color &p_color, float p_radius = 12.0f, float p_hardness = 0.5f, float p_opacity = 1.0f, bool p_erase = false);
	Dictionary pick(const Vector3 &p_origin, const Vector3 &p_direction) const;

	void fill(const Color &p_color);
	void dilate(int p_passes = 2);
	bool undo();
	bool redo();

	Ref<Image> get_image() const;
	Ref<ImageTexture> get_texture();
	void update_texture();
	Error load_image(const Ref<Image> &p_image);
	Error save_png(const String &p_path) const;

	void set_auto_update(bool p_enabled) { auto_update = p_enabled; }
	bool is_auto_update() const { return auto_update; }
	Vector2i get_texture_size() const { return Vector2i(canvas.width, canvas.height); }
	bool is_ready() const { return !indices.empty() && canvas.width > 0; }
};
