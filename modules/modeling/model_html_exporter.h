/**************************************************************************/
/*  model_html_exporter.h                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "core/io/image.h"
#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "scene/resources/mesh.h"

class ModelHtmlExporter : public RefCounted {
	GDCLASS(ModelHtmlExporter, RefCounted);

	String title = "VOXEL ENGINE model";
	Color base_color = Color(0.82f, 0.84f, 0.88f);
	bool auto_rotate = true;
	bool show_credit = true;

protected:
	static void _bind_methods();

public:
	void set_title(const String &p_title) { title = p_title; }
	String get_title() const { return title; }
	void set_base_color(const Color &p_color) { base_color = p_color; }
	Color get_base_color() const { return base_color; }
	void set_auto_rotate(bool p_enabled) { auto_rotate = p_enabled; }
	bool is_auto_rotate() const { return auto_rotate; }
	void set_show_credit(bool p_enabled) { show_credit = p_enabled; }
	bool is_show_credit() const { return show_credit; }

	String build_html(const Ref<Mesh> &p_mesh, const Ref<Image> &p_texture = Ref<Image>()) const;
	Error export_to_file(const Ref<Mesh> &p_mesh, const String &p_path, const Ref<Image> &p_texture = Ref<Image>()) const;
};
