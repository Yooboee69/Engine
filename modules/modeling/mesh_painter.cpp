/**************************************************************************/
/*  mesh_painter.cpp                                                      */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "mesh_painter.h"

#include "mesh_arrays.h"

static const size_t MAX_UNDO = 20;

static uint8_t _to_byte(float p_v) {
	return (uint8_t)CLAMP((int)Math::round(p_v * 255.0f), 0, 255);
}

Error MeshPainter::setup(const Ref<Mesh> &p_mesh, const Vector2i &p_texture_size, const Color &p_base_color) {
	ERR_FAIL_COND_V_MSG(p_texture_size.x < 8 || p_texture_size.y < 8 || p_texture_size.x > 8192 || p_texture_size.y > 8192, ERR_INVALID_PARAMETER, "MeshPainter: texture size must be between 8 and 8192 pixels.");
	FlatMesh flat;
	ERR_FAIL_COND_V_MSG(!flatten_mesh(p_mesh, flat, true), ERR_UNAVAILABLE, "MeshPainter: the mesh needs at least one triangle surface with UV coordinates (use EditableMesh.to_array_mesh(), which generates them).");
	positions = flat.positions;
	uvs = flat.uvs;
	indices = flat.indices;
	canvas.resize(p_texture_size.x, p_texture_size.y);
	PaintCore::fill(canvas, _to_byte(p_base_color.r), _to_byte(p_base_color.g), _to_byte(p_base_color.b), _to_byte(p_base_color.a));
	undo_stack.clear();
	redo_stack.clear();
	texture.unref();
	texture_dirty = true;
	stroke_active = has_last = false;
	return OK;
}

PaintCore::Brush MeshPainter::_make_brush(const Color &p_color, float p_radius, float p_hardness, float p_opacity, bool p_erase) const {
	PaintCore::Brush b;
	b.radius = MAX(p_radius, 0.0f);
	b.hardness = CLAMP(p_hardness, 0.0f, 1.0f);
	b.opacity = CLAMP(p_opacity, 0.0f, 1.0f);
	b.r = _to_byte(p_color.r);
	b.g = _to_byte(p_color.g);
	b.b = _to_byte(p_color.b);
	b.erase = p_erase;
	return b;
}

void MeshPainter::_push_undo() {
	undo_stack.push_back(canvas.rgba);
	if (undo_stack.size() > MAX_UNDO) {
		undo_stack.erase(undo_stack.begin());
	}
	redo_stack.clear();
}

void MeshPainter::begin_stroke() {
	ERR_FAIL_COND_MSG(!is_ready(), "MeshPainter: call setup() first.");
	_push_undo();
	stroke_active = true;
	has_last = false;
}

void MeshPainter::end_stroke() {
	stroke_active = false;
	has_last = false;
	update_texture();
}

void MeshPainter::_paint_pixel(float p_px, float p_py, const PaintCore::Brush &p_brush) {
	if (!stroke_active) {
		_push_undo(); // A single click outside begin/end is its own undo step.
	}
	// Connect to the previous dab only when it is close; a big jump means the brush crossed to
	// another UV island and a line between the two would smear across unrelated parts.
	const float max_link = 0.15f * (float)MAX(canvas.width, canvas.height);
	if (stroke_active && has_last && Math::sqrt((p_px - last_x) * (p_px - last_x) + (p_py - last_y) * (p_py - last_y)) < max_link) {
		PaintCore::stroke(canvas, last_x, last_y, p_px, p_py, p_brush);
	} else {
		PaintCore::stamp(canvas, p_px, p_py, p_brush);
	}
	last_x = p_px;
	last_y = p_py;
	has_last = stroke_active;
	texture_dirty = true;
	if (auto_update && !stroke_active) {
		update_texture();
	}
}

bool MeshPainter::paint_ray(const Vector3 &p_origin, const Vector3 &p_direction, const Color &p_color, float p_radius, float p_hardness, float p_opacity, bool p_erase) {
	ERR_FAIL_COND_V_MSG(!is_ready(), false, "MeshPainter: call setup() first.");
	const float o[3] = { (float)p_origin.x, (float)p_origin.y, (float)p_origin.z };
	const float d[3] = { (float)p_direction.x, (float)p_direction.y, (float)p_direction.z };
	const PaintCore::Hit hit = PaintCore::raycast_uv(positions, uvs, indices, o, d);
	if (!hit.hit) {
		has_last = false;
		return false;
	}
	_paint_pixel(hit.u * canvas.width, hit.v * canvas.height, _make_brush(p_color, p_radius, p_hardness, p_opacity, p_erase));
	emit_signal(SNAME("painted"), Vector2(hit.u, hit.v));
	return true;
}

void MeshPainter::paint_uv(const Vector2 &p_uv, const Color &p_color, float p_radius, float p_hardness, float p_opacity, bool p_erase) {
	ERR_FAIL_COND_MSG(!is_ready(), "MeshPainter: call setup() first.");
	_paint_pixel(p_uv.x * canvas.width, p_uv.y * canvas.height, _make_brush(p_color, p_radius, p_hardness, p_opacity, p_erase));
	emit_signal(SNAME("painted"), p_uv);
}

Dictionary MeshPainter::pick(const Vector3 &p_origin, const Vector3 &p_direction) const {
	Dictionary out;
	out["hit"] = false;
	ERR_FAIL_COND_V_MSG(!is_ready(), out, "MeshPainter: call setup() first.");
	const float o[3] = { (float)p_origin.x, (float)p_origin.y, (float)p_origin.z };
	const float d[3] = { (float)p_direction.x, (float)p_direction.y, (float)p_direction.z };
	const PaintCore::Hit hit = PaintCore::raycast_uv(positions, uvs, indices, o, d);
	if (hit.hit) {
		out["hit"] = true;
		out["uv"] = Vector2(hit.u, hit.v);
		out["position"] = Vector3(hit.px, hit.py, hit.pz);
		out["distance"] = hit.t;
		out["triangle"] = hit.triangle;
	}
	return out;
}

void MeshPainter::fill(const Color &p_color) {
	ERR_FAIL_COND_MSG(!is_ready(), "MeshPainter: call setup() first.");
	_push_undo();
	PaintCore::fill(canvas, _to_byte(p_color.r), _to_byte(p_color.g), _to_byte(p_color.b), _to_byte(p_color.a));
	texture_dirty = true;
	if (auto_update) {
		update_texture();
	}
}

void MeshPainter::dilate(int p_passes) {
	ERR_FAIL_COND_MSG(!is_ready(), "MeshPainter: call setup() first.");
	_push_undo();
	PaintCore::dilate(canvas, CLAMP(p_passes, 0, 64));
	texture_dirty = true;
	if (auto_update) {
		update_texture();
	}
}

bool MeshPainter::undo() {
	if (undo_stack.empty()) {
		return false;
	}
	redo_stack.push_back(canvas.rgba);
	canvas.rgba = undo_stack.back();
	undo_stack.pop_back();
	texture_dirty = true;
	update_texture();
	return true;
}

bool MeshPainter::redo() {
	if (redo_stack.empty()) {
		return false;
	}
	undo_stack.push_back(canvas.rgba);
	canvas.rgba = redo_stack.back();
	redo_stack.pop_back();
	texture_dirty = true;
	update_texture();
	return true;
}

Ref<Image> MeshPainter::get_image() const {
	ERR_FAIL_COND_V_MSG(canvas.width == 0, Ref<Image>(), "MeshPainter: call setup() first.");
	Vector<uint8_t> data;
	data.resize((int)canvas.rgba.size());
	memcpy(data.ptrw(), canvas.rgba.data(), canvas.rgba.size());
	return Image::create_from_data(canvas.width, canvas.height, false, Image::FORMAT_RGBA8, data);
}

void MeshPainter::update_texture() {
	if (canvas.width == 0) {
		return;
	}
	if (texture.is_null()) {
		texture = ImageTexture::create_from_image(get_image());
	} else if (texture_dirty) {
		texture->update(get_image());
	}
	texture_dirty = false;
}

Ref<ImageTexture> MeshPainter::get_texture() {
	if (texture.is_null()) {
		update_texture();
	}
	return texture;
}

Error MeshPainter::load_image(const Ref<Image> &p_image) {
	ERR_FAIL_COND_V_MSG(!is_ready(), ERR_UNCONFIGURED, "MeshPainter: call setup() first.");
	ERR_FAIL_COND_V(p_image.is_null() || p_image->is_empty(), ERR_INVALID_PARAMETER);
	Ref<Image> img = p_image->duplicate();
	if (img->is_compressed()) {
		const Error err = img->decompress();
		ERR_FAIL_COND_V(err != OK, err);
	}
	img->convert(Image::FORMAT_RGBA8);
	if (img->get_width() != canvas.width || img->get_height() != canvas.height) {
		img->resize(canvas.width, canvas.height, Image::INTERPOLATE_BILINEAR);
	}
	_push_undo();
	const Vector<uint8_t> data = img->get_data();
	ERR_FAIL_COND_V((size_t)data.size() != canvas.rgba.size(), ERR_INVALID_DATA);
	memcpy(canvas.rgba.data(), data.ptr(), canvas.rgba.size());
	texture_dirty = true;
	update_texture();
	return OK;
}

Error MeshPainter::save_png(const String &p_path) const {
	Ref<Image> img = get_image();
	ERR_FAIL_COND_V(img.is_null(), ERR_UNCONFIGURED);
	return img->save_png(p_path);
}

void MeshPainter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "mesh", "texture_size", "base_color"), &MeshPainter::setup, DEFVAL(Vector2i(1024, 1024)), DEFVAL(Color(1, 1, 1, 1)));
	ClassDB::bind_method(D_METHOD("begin_stroke"), &MeshPainter::begin_stroke);
	ClassDB::bind_method(D_METHOD("end_stroke"), &MeshPainter::end_stroke);
	ClassDB::bind_method(D_METHOD("paint_ray", "origin", "direction", "color", "radius", "hardness", "opacity", "erase"), &MeshPainter::paint_ray, DEFVAL(12.0f), DEFVAL(0.5f), DEFVAL(1.0f), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("paint_uv", "uv", "color", "radius", "hardness", "opacity", "erase"), &MeshPainter::paint_uv, DEFVAL(12.0f), DEFVAL(0.5f), DEFVAL(1.0f), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("pick", "origin", "direction"), &MeshPainter::pick);
	ClassDB::bind_method(D_METHOD("fill", "color"), &MeshPainter::fill);
	ClassDB::bind_method(D_METHOD("dilate", "passes"), &MeshPainter::dilate, DEFVAL(2));
	ClassDB::bind_method(D_METHOD("undo"), &MeshPainter::undo);
	ClassDB::bind_method(D_METHOD("redo"), &MeshPainter::redo);
	ClassDB::bind_method(D_METHOD("get_image"), &MeshPainter::get_image);
	ClassDB::bind_method(D_METHOD("get_texture"), &MeshPainter::get_texture);
	ClassDB::bind_method(D_METHOD("update_texture"), &MeshPainter::update_texture);
	ClassDB::bind_method(D_METHOD("load_image", "image"), &MeshPainter::load_image);
	ClassDB::bind_method(D_METHOD("save_png", "path"), &MeshPainter::save_png);
	ClassDB::bind_method(D_METHOD("set_auto_update", "enabled"), &MeshPainter::set_auto_update);
	ClassDB::bind_method(D_METHOD("is_auto_update"), &MeshPainter::is_auto_update);
	ClassDB::bind_method(D_METHOD("get_texture_size"), &MeshPainter::get_texture_size);
	ClassDB::bind_method(D_METHOD("is_ready"), &MeshPainter::is_ready);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_update"), "set_auto_update", "is_auto_update");
	ADD_SIGNAL(MethodInfo("painted", PropertyInfo(Variant::VECTOR2, "uv")));
}
