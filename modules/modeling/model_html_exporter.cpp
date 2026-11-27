/**************************************************************************/
/*  model_html_exporter.cpp                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "model_html_exporter.h"

#include "html_export.h"
#include "mesh_arrays.h"

#include "core/io/file_access.h"

String ModelHtmlExporter::build_html(const Ref<Mesh> &p_mesh, const Ref<Image> &p_texture) const {
	FlatMesh flat;
	ERR_FAIL_COND_V_MSG(!flatten_mesh(p_mesh, flat, false), String(), "ModelHtmlExporter: the mesh has no triangle surfaces.");
	Vector<uint8_t> png;
	if (p_texture.is_valid() && !p_texture->is_empty()) {
		Ref<Image> img = p_texture->duplicate();
		if (img->is_compressed()) {
			ERR_FAIL_COND_V(img->decompress() != OK, String());
		}
		png = img->save_png_to_buffer();
	}
	HtmlExport::Options opt;
	opt.title = title.utf8().get_data();
	opt.base_color[0] = base_color.r;
	opt.base_color[1] = base_color.g;
	opt.base_color[2] = base_color.b;
	opt.auto_rotate = auto_rotate;
	opt.show_credit = show_credit;
	const std::string html = HtmlExport::build_html(flat.positions, flat.normals, flat.uvs, flat.indices, png.ptr(), (size_t)png.size(), opt);
	return String::utf8(html.c_str(), (int)html.size());
}

Error ModelHtmlExporter::export_to_file(const Ref<Mesh> &p_mesh, const String &p_path, const Ref<Image> &p_texture) const {
	const String html = build_html(p_mesh, p_texture);
	ERR_FAIL_COND_V_MSG(html.is_empty(), ERR_INVALID_DATA, "ModelHtmlExporter: nothing to export.");
	Error err = OK;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE, &err);
	ERR_FAIL_COND_V_MSG(f.is_null(), err, vformat("ModelHtmlExporter: cannot write '%s'.", p_path));
	f->store_string(html);
	return f->get_error();
}

void ModelHtmlExporter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_title", "title"), &ModelHtmlExporter::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &ModelHtmlExporter::get_title);
	ClassDB::bind_method(D_METHOD("set_base_color", "color"), &ModelHtmlExporter::set_base_color);
	ClassDB::bind_method(D_METHOD("get_base_color"), &ModelHtmlExporter::get_base_color);
	ClassDB::bind_method(D_METHOD("set_auto_rotate", "enabled"), &ModelHtmlExporter::set_auto_rotate);
	ClassDB::bind_method(D_METHOD("is_auto_rotate"), &ModelHtmlExporter::is_auto_rotate);
	ClassDB::bind_method(D_METHOD("set_show_credit", "enabled"), &ModelHtmlExporter::set_show_credit);
	ClassDB::bind_method(D_METHOD("is_show_credit"), &ModelHtmlExporter::is_show_credit);
	ClassDB::bind_method(D_METHOD("build_html", "mesh", "texture"), &ModelHtmlExporter::build_html, DEFVAL(Ref<Image>()));
	ClassDB::bind_method(D_METHOD("export_to_file", "mesh", "path", "texture"), &ModelHtmlExporter::export_to_file, DEFVAL(Ref<Image>()));

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "base_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_base_color", "get_base_color");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_rotate"), "set_auto_rotate", "is_auto_rotate");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_credit"), "set_show_credit", "is_show_credit");
}
