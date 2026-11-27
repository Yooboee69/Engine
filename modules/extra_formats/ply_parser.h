/**************************************************************************/
/*  ply_parser.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// PLY reader (ASCII, binary little endian, binary big endian). Engine-free; tested on its own.
//
// Read: vertex x/y/z, optional nx/ny/nz, optional red/green/blue/alpha (also r/g/b/a), and the
// "face" element's vertex_indices / vertex_index list. Polygons with more than three corners are
// split as a fan from the first corner (right for convex polygons only). Other elements ("edge",
// "tristrips", custom ones) are skipped, and so are texture coordinates, which have no use without a
// texture. A file without faces (a point cloud) is refused.
// The result is indexed, in the file's counter-clockwise winding.

#include "byte_read.h"
#include "mesh_data.h"
#include "text_scan.h"

#include <vector>

namespace ExtraFormats {

struct PlyLimits {
	uint64_t max_vertices = 20000000;
	uint64_t max_faces = 40000000;
	uint64_t max_polygon_corners = 1024;
};

struct PlyResult {
	bool ok = false;
	std::string error;
	std::string format; // "ascii", "binary_little_endian" or "binary_big_endian"
	MeshData mesh;
};

namespace PlyDetail {

enum class Type {
	INT8,
	UINT8,
	INT16,
	UINT16,
	INT32,
	UINT32,
	FLOAT32,
	FLOAT64,
	NONE,
};

inline int type_size(Type t) {
	switch (t) {
		case Type::INT8:
		case Type::UINT8:
			return 1;
		case Type::INT16:
		case Type::UINT16:
			return 2;
		case Type::INT32:
		case Type::UINT32:
		case Type::FLOAT32:
			return 4;
		case Type::FLOAT64:
			return 8;
		case Type::NONE:
			break;
	}
	return 0;
}

inline Type type_from_name(const std::string &p_name) {
	if (p_name == "char" || p_name == "int8") {
		return Type::INT8;
	}
	if (p_name == "uchar" || p_name == "uint8") {
		return Type::UINT8;
	}
	if (p_name == "short" || p_name == "int16") {
		return Type::INT16;
	}
	if (p_name == "ushort" || p_name == "uint16") {
		return Type::UINT16;
	}
	if (p_name == "int" || p_name == "int32") {
		return Type::INT32;
	}
	if (p_name == "uint" || p_name == "uint32") {
		return Type::UINT32;
	}
	if (p_name == "float" || p_name == "float32") {
		return Type::FLOAT32;
	}
	if (p_name == "double" || p_name == "float64") {
		return Type::FLOAT64;
	}
	return Type::NONE;
}

struct Property {
	std::string name;
	Type type = Type::NONE;
	bool is_list = false;
	Type count_type = Type::NONE;
};

struct Element {
	std::string name;
	uint64_t count = 0;
	std::vector<Property> props;
};

// Where the bytes of a value come from: a binary cursor or an ASCII tokenizer.
struct Source {
	bool ascii = true;
	bool little = true;
	const uint8_t *data = nullptr;
	size_t size = 0;
	size_t pos = 0; // binary cursor
	TextReader *text = nullptr;

	bool read(Type p_type, double &r_value) {
		if (ascii) {
			return text->next_double(r_value);
		}
		const size_t n = (size_t)type_size(p_type);
		if (size - pos < n) {
			return false;
		}
		const uint8_t *p = data + pos;
		pos += n;
		switch (p_type) {
			case Type::INT8:
				r_value = (double)(int8_t)p[0];
				break;
			case Type::UINT8:
				r_value = (double)p[0];
				break;
			case Type::INT16:
				r_value = (double)(int16_t)read_u16(p, little);
				break;
			case Type::UINT16:
				r_value = (double)read_u16(p, little);
				break;
			case Type::INT32:
				r_value = (double)(int32_t)read_u32(p, little);
				break;
			case Type::UINT32:
				r_value = (double)read_u32(p, little);
				break;
			case Type::FLOAT32:
				r_value = (double)read_f32(p, little);
				break;
			case Type::FLOAT64:
				r_value = read_f64(p, little);
				break;
			case Type::NONE:
				return false;
		}
		return true;
	}
};

inline double color_divisor(Type t) {
	switch (t) {
		case Type::UINT8:
		case Type::INT8:
			return 255.0;
		case Type::UINT16:
		case Type::INT16:
			return 65535.0;
		default:
			return 1.0; // float colors are already 0..1
	}
}

inline int find_prop(const Element &p_el, const char *p_a, const char *p_b = nullptr) {
	for (size_t i = 0; i < p_el.props.size(); i++) {
		if (!p_el.props[i].is_list && (p_el.props[i].name == p_a || (p_b && p_el.props[i].name == p_b))) {
			return (int)i;
		}
	}
	return -1;
}

// Splits the header into lines without touching the data after "end_header". Returns the offset of
// the first data byte, or 0 if there is no complete header.
inline size_t split_header(const uint8_t *p_data, size_t p_size, std::vector<std::string> &r_lines) {
	size_t pos = 0;
	while (pos < p_size) {
		size_t nl = pos;
		while (nl < p_size && p_data[nl] != '\n') {
			nl++;
		}
		if (nl >= p_size) {
			return 0;
		}
		size_t line_end = nl;
		if (line_end > pos && p_data[line_end - 1] == '\r') {
			line_end--;
		}
		std::string line((const char *)p_data + pos, line_end - pos);
		pos = nl + 1;
		r_lines.push_back(line);
		if (line == "end_header") {
			return pos;
		}
		if (r_lines.size() > 100000) {
			return 0;
		}
	}
	return 0;
}

inline std::vector<std::string> words_of(const std::string &p_line) {
	std::vector<std::string> out;
	TextReader rd(p_line.data(), p_line.data() + p_line.size());
	std::string w;
	while (rd.token_string(w)) {
		out.push_back(w);
	}
	return out;
}

} // namespace PlyDetail

inline PlyResult parse_ply(const uint8_t *p_data, size_t p_size, const PlyLimits &p_limits = PlyLimits()) {
	using namespace PlyDetail;
	PlyResult res;
	if (p_data == nullptr || p_size < 4 || std::memcmp(p_data, "ply", 3) != 0 || (p_data[3] != '\n' && p_data[3] != '\r')) {
		res.error = "This is not a PLY file (it does not start with \"ply\").";
		return res;
	}
	std::vector<std::string> lines;
	const size_t data_start = split_header(p_data, p_size, lines);
	if (data_start == 0) {
		res.error = "The PLY header is incomplete (no \"end_header\" line).";
		return res;
	}

	std::vector<Element> elements;
	bool have_format = false;
	for (size_t li = 1; li < lines.size(); li++) {
		const std::vector<std::string> w = words_of(lines[li]);
		if (w.empty() || w[0] == "comment" || w[0] == "obj_info" || w[0] == "end_header") {
			continue;
		}
		if (w[0] == "format") {
			if (w.size() < 2 || (w[1] != "ascii" && w[1] != "binary_little_endian" && w[1] != "binary_big_endian")) {
				res.error = "The PLY format line is not understood.";
				return res;
			}
			res.format = w[1];
			have_format = true;
		} else if (w[0] == "element") {
			int64_t n = 0;
			if (w.size() != 3 || !parse_int64(w[2].data(), w[2].data() + w[2].size(), n) || n < 0) {
				res.error = "An element line in the PLY header is malformed.";
				return res;
			}
			Element el;
			el.name = w[1];
			el.count = (uint64_t)n;
			elements.push_back(el);
		} else if (w[0] == "property") {
			if (elements.empty()) {
				res.error = "A property appears before any element in the PLY header.";
				return res;
			}
			Property pr;
			if (w.size() == 5 && w[1] == "list") {
				pr.is_list = true;
				pr.count_type = type_from_name(w[2]);
				pr.type = type_from_name(w[3]);
				pr.name = w[4];
				if (pr.count_type == Type::NONE || pr.type == Type::NONE || pr.count_type == Type::FLOAT32 || pr.count_type == Type::FLOAT64) {
					res.error = "A list property has an unsupported type.";
					return res;
				}
			} else if (w.size() == 3) {
				pr.type = type_from_name(w[1]);
				pr.name = w[2];
				if (pr.type == Type::NONE) {
					res.error = "Property \"" + w[2] + "\" has an unsupported type \"" + w[1] + "\".";
					return res;
				}
			} else {
				res.error = "A property line in the PLY header is malformed.";
				return res;
			}
			elements.back().props.push_back(pr);
		} else {
			res.error = "The PLY header has an unknown line starting with \"" + w[0] + "\".";
			return res;
		}
	}
	if (!have_format) {
		res.error = "The PLY header has no format line.";
		return res;
	}

	const Element *vertex_el = nullptr, *face_el = nullptr;
	for (const Element &el : elements) {
		if (el.name == "vertex" && !vertex_el) {
			vertex_el = &el;
		} else if (el.name == "face" && !face_el) {
			face_el = &el;
		}
	}
	if (!vertex_el) {
		res.error = "The PLY file has no \"vertex\" element.";
		return res;
	}
	if (!face_el || face_el->count == 0) {
		res.error = "The PLY file has no faces (it looks like a point cloud); only meshes can be imported.";
		return res;
	}
	if (vertex_el->count > p_limits.max_vertices) {
		res.error = "The PLY file has more vertices than the limit of " + std::to_string(p_limits.max_vertices) + ".";
		return res;
	}
	if (face_el->count > p_limits.max_faces) {
		res.error = "The PLY file has more faces than the limit of " + std::to_string(p_limits.max_faces) + ".";
		return res;
	}
	const int ix = find_prop(*vertex_el, "x"), iy = find_prop(*vertex_el, "y"), iz = find_prop(*vertex_el, "z");
	if (ix < 0 || iy < 0 || iz < 0) {
		res.error = "The vertex element has no x, y, z properties.";
		return res;
	}
	const int inx = find_prop(*vertex_el, "nx"), iny = find_prop(*vertex_el, "ny"), inz = find_prop(*vertex_el, "nz");
	const bool has_normals = inx >= 0 && iny >= 0 && inz >= 0;
	const int ir = find_prop(*vertex_el, "red", "r"), ig = find_prop(*vertex_el, "green", "g"), ib = find_prop(*vertex_el, "blue", "b");
	const int ia = find_prop(*vertex_el, "alpha", "a");
	const bool has_colors = ir >= 0 && ig >= 0 && ib >= 0;
	int face_list = -1;
	for (size_t i = 0; i < face_el->props.size(); i++) {
		const Property &pr = face_el->props[i];
		if (pr.is_list && (pr.name == "vertex_indices" || pr.name == "vertex_index")) {
			face_list = (int)i;
			break;
		}
	}
	if (face_list < 0) {
		res.error = "The face element has no vertex_indices list.";
		return res;
	}

	const bool ascii = res.format == "ascii";
	TextReader text((const char *)p_data + data_start, (const char *)p_data + p_size);
	Source src;
	src.ascii = ascii;
	src.little = res.format != "binary_big_endian";
	src.data = p_data;
	src.size = p_size;
	src.pos = data_start;
	src.text = &text;

	MeshData &mesh = res.mesh;
	const size_t vcount = (size_t)vertex_el->count;
	mesh.positions.assign(vcount * 3, 0.0f);
	if (has_normals) {
		mesh.normals.assign(vcount * 3, 0.0f);
	}
	if (has_colors) {
		mesh.colors.assign(vcount * 4, 1.0f);
	}
	size_t skipped_faces = 0, polygons = 0;

	for (const Element &el : elements) {
		const bool is_vertex = &el == vertex_el;
		const bool is_face = &el == face_el;
		if (el.props.empty()) {
			continue;
		}
		// A record needs at least one byte (ASCII: one character, binary: its fixed size), which
		// rejects absurd counts before anything is allocated or looped over.
		uint64_t min_record = 0;
		for (const Property &pr : el.props) {
			min_record += ascii ? 2 : (uint64_t)type_size(pr.is_list ? pr.count_type : pr.type);
		}
		const uint64_t room = ascii ? (uint64_t)text.remaining() : (uint64_t)(p_size - src.pos);
		if (min_record > 0 && el.count > room / min_record) {
			res.error = "The file is too short for the \"" + el.name + "\" element it announces.";
			return res;
		}
		std::vector<double> values(el.props.size());
		for (uint64_t rec = 0; rec < el.count; rec++) {
			for (size_t pi = 0; pi < el.props.size(); pi++) {
				const Property &pr = el.props[pi];
				if (!pr.is_list) {
					if (!src.read(pr.type, values[pi])) {
						res.error = "The data of the \"" + el.name + "\" element ends early or is not a number.";
						return res;
					}
					continue;
				}
				double cnt = 0;
				if (!src.read(pr.count_type, cnt) || cnt < 0 || cnt != std::floor(cnt) || cnt > 1e9) {
					res.error = "A list in the \"" + el.name + "\" element has an invalid length.";
					return res;
				}
				const uint64_t n = (uint64_t)cnt;
				if (!(is_face && (int)pi == face_list)) {
					for (uint64_t k = 0; k < n; k++) {
						double skip;
						if (!src.read(pr.type, skip)) {
							res.error = "The data of the \"" + el.name + "\" element ends early or is not a number.";
							return res;
						}
					}
					continue;
				}
				if (n > p_limits.max_polygon_corners) {
					res.error = "A face has " + std::to_string(n) + " corners, more than the limit of " + std::to_string(p_limits.max_polygon_corners) + ".";
					return res;
				}
				std::vector<uint32_t> corner(n);
				for (uint64_t k = 0; k < n; k++) {
					double v;
					if (!src.read(pr.type, v)) {
						res.error = "The data of the \"face\" element ends early or is not a number.";
						return res;
					}
					if (v < 0 || v != std::floor(v) || v >= (double)vertex_el->count) {
						res.error = "A face refers to vertex " + std::to_string((long long)v) + ", which does not exist.";
						return res;
					}
					corner[k] = (uint32_t)v;
				}
				if (n < 3) {
					skipped_faces++;
				} else {
					if (n > 3) {
						polygons++;
					}
					for (uint64_t k = 1; k + 1 < n; k++) {
						mesh.indices.push_back(corner[0]);
						mesh.indices.push_back(corner[k]);
						mesh.indices.push_back(corner[k + 1]);
					}
				}
			}
			if (is_vertex) {
				const size_t v = (size_t)rec;
				mesh.positions[v * 3] = (float)values[ix];
				mesh.positions[v * 3 + 1] = (float)values[iy];
				mesh.positions[v * 3 + 2] = (float)values[iz];
				if (has_normals) {
					mesh.normals[v * 3] = (float)values[inx];
					mesh.normals[v * 3 + 1] = (float)values[iny];
					mesh.normals[v * 3 + 2] = (float)values[inz];
				}
				if (has_colors) {
					mesh.colors[v * 4] = (float)(values[ir] / color_divisor(vertex_el->props[ir].type));
					mesh.colors[v * 4 + 1] = (float)(values[ig] / color_divisor(vertex_el->props[ig].type));
					mesh.colors[v * 4 + 2] = (float)(values[ib] / color_divisor(vertex_el->props[ib].type));
					if (ia >= 0) {
						mesh.colors[v * 4 + 3] = (float)(values[ia] / color_divisor(vertex_el->props[ia].type));
					}
				}
			}
		}
	}
	if (skipped_faces) {
		mesh.warnings.push_back(std::to_string(skipped_faces) + " face(s) with fewer than three corners were skipped.");
	}
	if (polygons) {
		mesh.warnings.push_back(std::to_string(polygons) + " polygon(s) with more than three corners were split into triangles from their first corner; concave polygons may look wrong.");
	}
	if (mesh.indices.empty()) {
		res.error = "The PLY file has no usable faces.";
		return res;
	}
	std::string verr;
	if (!validate_mesh(mesh, verr)) {
		res.error = verr;
		return res;
	}
	res.ok = true;
	return res;
}

} // namespace ExtraFormats
