/**************************************************************************/
/*  vox_parser.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// MagicaVoxel .vox reader. Engine-free; tested on its own with synthetic files.
//
// Layout read (from the public format description, version 150 and later):
//   "VOX " <int32 version>, then a "MAIN" chunk whose children are
//   SIZE (3 x int32) + XYZI (int32 count, then x,y,z,colorIndex bytes) per model,
//   RGBA (256 x R,G,B,A; entry i is the color of voxel index i+1),
//   and the scene graph nTRN (transform), nGRP (group), nSHP (shape).
// Everything else (materials, layers, camera, notes, ...) is skipped.
//
// NOT verified against files written by MagicaVoxel itself (none were available when this was
// written): the files in the tests are built by a separate writer that follows the same
// description. The rotation byte and the "model is centred on its transform" rule in particular are
// the reader's interpretation of that description.

#include "byte_read.h"
#include "text_scan.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ExtraFormats {

struct VoxVoxel {
	uint8_t x = 0, y = 0, z = 0, i = 0;
};

struct VoxModel {
	int32_t sx = 0, sy = 0, sz = 0;
	std::vector<VoxVoxel> voxels;
};

struct VoxNode {
	enum Kind {
		TRANSFORM,
		GROUP,
		SHAPE,
	};
	Kind kind = TRANSFORM;
	int32_t child = -1; // TRANSFORM
	std::vector<int32_t> children; // GROUP
	std::vector<int32_t> models; // SHAPE
	int32_t translation[3] = { 0, 0, 0 };
	uint8_t rotation = 4; // identity
	bool hidden = false;
};

struct VoxFile {
	int32_t version = 0;
	std::vector<VoxModel> models;
	uint32_t palette[256]; // 0xAABBGGRR as stored (R in the low byte), indexed by voxel color index
	bool has_palette = false;
	std::map<int32_t, VoxNode> nodes;
	std::vector<std::string> warnings;

	VoxFile() {
		for (int i = 0; i < 256; i++) {
			// No palette in the file: a gray ramp, so shapes stay readable.
			const uint32_t g = (uint32_t)i;
			palette[i] = 0xFF000000u | (g << 16) | (g << 8) | g;
		}
	}
};

struct VoxLimits {
	uint32_t max_models = 20000;
	uint32_t max_nodes = 200000;
	int32_t max_model_dim = 4096;
};

struct VoxResult {
	bool ok = false;
	std::string error;
	VoxFile file;
};

namespace VoxDetail {

struct Cursor {
	const uint8_t *d;
	size_t size;
	size_t pos = 0;

	Cursor(const uint8_t *p_data, size_t p_size) :
			d(p_data), size(p_size) {}

	size_t left() const { return size - pos; }

	bool i32(int32_t &r) {
		if (left() < 4) {
			return false;
		}
		r = (int32_t)read_u32(d + pos, true);
		pos += 4;
		return true;
	}

	bool str(std::string &r) {
		int32_t n;
		if (!i32(n) || n < 0 || (size_t)n > left()) {
			return false;
		}
		r.assign((const char *)d + pos, (size_t)n);
		pos += (size_t)n;
		return true;
	}

	bool dict(std::map<std::string, std::string> &r) {
		int32_t n;
		if (!i32(n) || n < 0 || (size_t)n > left() / 8) {
			return false;
		}
		for (int32_t k = 0; k < n; k++) {
			std::string key, val;
			if (!str(key) || !str(val)) {
				return false;
			}
			r[key] = val;
		}
		return true;
	}
};

inline bool parse_three_ints(const std::string &p_text, int32_t r_out[3]) {
	TextReader rd(p_text.data(), p_text.data() + p_text.size());
	for (int k = 0; k < 3; k++) {
		int64_t v;
		if (!rd.next_int64(v) || v < -(1 << 24) || v > (1 << 24)) {
			return false;
		}
		r_out[k] = (int32_t)v;
	}
	return rd.at_end();
}

} // namespace VoxDetail

// Row-major 3x3 integer matrix from the rotation byte: bits 0-1 and 2-3 hold the column of the
// non-zero entry in the first and second row (the third row gets the remaining column); bits 4, 5, 6
// are the signs (set = -1) of the three rows. Returns false for combinations that are not a
// rotation / reflection of the axes.
inline bool decode_vox_rotation(uint8_t p_byte, int32_t r_matrix[3][3]) {
	const int i0 = p_byte & 3, i1 = (p_byte >> 2) & 3;
	if (i0 > 2 || i1 > 2 || i0 == i1 || (p_byte & 0x80)) {
		return false;
	}
	const int i2 = 3 - i0 - i1;
	for (int r = 0; r < 3; r++) {
		for (int c = 0; c < 3; c++) {
			r_matrix[r][c] = 0;
		}
	}
	r_matrix[0][i0] = (p_byte & 16) ? -1 : 1;
	r_matrix[1][i1] = (p_byte & 32) ? -1 : 1;
	r_matrix[2][i2] = (p_byte & 64) ? -1 : 1;
	return true;
}

inline VoxResult parse_vox(const uint8_t *p_data, size_t p_size, const VoxLimits &p_limits = VoxLimits()) {
	using namespace VoxDetail;
	VoxResult res;
	VoxFile &f = res.file;
	if (p_data == nullptr || p_size < 8 || std::memcmp(p_data, "VOX ", 4) != 0) {
		res.error = "This is not a MagicaVoxel file (it does not start with \"VOX \").";
		return res;
	}
	f.version = (int32_t)read_u32(p_data + 4, true);
	if (f.version < 150) {
		f.warnings.push_back("This is an old MagicaVoxel file (version " + std::to_string(f.version) + "); it is read as version 150.");
	}
	if (p_size < 20 || std::memcmp(p_data + 8, "MAIN", 4) != 0) {
		res.error = "The MAIN chunk is missing.";
		return res;
	}
	const int32_t main_content = (int32_t)read_u32(p_data + 12, true);
	int32_t main_children = (int32_t)read_u32(p_data + 16, true);
	if (main_content < 0 || main_children < 0 || (size_t)main_content > p_size - 20) {
		res.error = "The MAIN chunk header is invalid.";
		return res;
	}
	size_t pos = 20 + (size_t)main_content;
	size_t limit = p_size;
	if ((size_t)main_children <= p_size - pos && main_children > 0) {
		limit = pos + (size_t)main_children;
	} else if (main_children != 0) {
		f.warnings.push_back("The file is cut short; what could be read is used.");
	}

	bool have_size = false;
	int32_t pend[3] = { 0, 0, 0 };
	size_t dropped_voxels = 0;
	while (limit - pos >= 12) {
		const char *id = (const char *)p_data + pos;
		const int32_t n = (int32_t)read_u32(p_data + pos + 4, true);
		const int32_t m = (int32_t)read_u32(p_data + pos + 8, true);
		pos += 12;
		if (n < 0 || m < 0 || (size_t)n > limit - pos) {
			f.warnings.push_back("A chunk is cut short or damaged; reading stopped there.");
			break;
		}
		const uint8_t *body = p_data + pos;
		const size_t body_size = (size_t)n;
		const std::string tag(id, 4);
		if (tag == "SIZE") {
			if (body_size < 12) {
				res.error = "A SIZE chunk is too small.";
				return res;
			}
			for (int k = 0; k < 3; k++) {
				pend[k] = (int32_t)read_u32(body + k * 4, true);
				if (pend[k] <= 0 || pend[k] > p_limits.max_model_dim) {
					res.error = "A model has an invalid size.";
					return res;
				}
			}
			have_size = true;
		} else if (tag == "XYZI") {
			if (!have_size) {
				res.error = "An XYZI chunk comes before any SIZE chunk.";
				return res;
			}
			if (body_size < 4) {
				res.error = "An XYZI chunk is too small.";
				return res;
			}
			const int32_t count = (int32_t)read_u32(body, true);
			if (count < 0 || (size_t)count > (body_size - 4) / 4) {
				res.error = "An XYZI chunk announces more voxels than it holds.";
				return res;
			}
			if (f.models.size() >= p_limits.max_models) {
				res.error = "The file has more models than the limit of " + std::to_string(p_limits.max_models) + ".";
				return res;
			}
			VoxModel model;
			model.sx = pend[0];
			model.sy = pend[1];
			model.sz = pend[2];
			model.voxels.reserve((size_t)count);
			for (int32_t k = 0; k < count; k++) {
				const uint8_t *q = body + 4 + (size_t)k * 4;
				if (q[0] >= model.sx || q[1] >= model.sy || q[2] >= model.sz || q[3] == 0) {
					dropped_voxels++;
					continue;
				}
				VoxVoxel v;
				v.x = q[0];
				v.y = q[1];
				v.z = q[2];
				v.i = q[3];
				model.voxels.push_back(v);
			}
			f.models.push_back(std::move(model));
			have_size = false;
		} else if (tag == "RGBA") {
			if (body_size < 1024) {
				res.error = "An RGBA chunk is too small.";
				return res;
			}
			for (int k = 0; k < 256; k++) {
				const uint8_t *q = body + k * 4;
				// File entry k belongs to voxel index k + 1; entry 255 wraps to index 0 (unused).
				f.palette[(k + 1) & 255] = ((uint32_t)q[3] << 24) | ((uint32_t)q[2] << 16) | ((uint32_t)q[1] << 8) | (uint32_t)q[0];
			}
			f.has_palette = true;
		} else if (tag == "nTRN" || tag == "nGRP" || tag == "nSHP") {
			if (f.nodes.size() >= p_limits.max_nodes) {
				res.error = "The scene has more nodes than the limit of " + std::to_string(p_limits.max_nodes) + ".";
				return res;
			}
			Cursor c(body, body_size);
			int32_t id_val = 0;
			std::map<std::string, std::string> attrs;
			if (!c.i32(id_val) || !c.dict(attrs)) {
				f.warnings.push_back("A scene node (" + tag + ") is damaged and was skipped.");
			} else {
				VoxNode node;
				bool good = true;
				if (tag == "nTRN") {
					node.kind = VoxNode::TRANSFORM;
					int32_t reserved = 0, layer = 0, frames = 0;
					good = c.i32(node.child) && c.i32(reserved) && c.i32(layer) && c.i32(frames) && frames >= 1;
					if (good) {
						std::map<std::string, std::string> frame;
						good = c.dict(frame);
						if (good) {
							auto t = frame.find("_t");
							if (t != frame.end() && !parse_three_ints(t->second, node.translation)) {
								good = false;
							}
							auto r = frame.find("_r");
							if (good && r != frame.end()) {
								int64_t rv;
								if (!parse_int64(r->second.data(), r->second.data() + r->second.size(), rv) || rv < 0 || rv > 255) {
									good = false;
								} else {
									node.rotation = (uint8_t)rv;
								}
							}
						}
					}
				} else if (tag == "nGRP") {
					node.kind = VoxNode::GROUP;
					int32_t cnt = 0;
					good = c.i32(cnt) && cnt >= 0 && (size_t)cnt <= c.left() / 4;
					for (int32_t k = 0; good && k < cnt; k++) {
						int32_t ch;
						good = c.i32(ch);
						node.children.push_back(ch);
					}
				} else {
					node.kind = VoxNode::SHAPE;
					int32_t cnt = 0;
					good = c.i32(cnt) && cnt >= 0 && (size_t)cnt <= c.left() / 8;
					for (int32_t k = 0; good && k < cnt; k++) {
						int32_t model_id;
						std::map<std::string, std::string> model_attrs;
						good = c.i32(model_id) && c.dict(model_attrs);
						node.models.push_back(model_id);
					}
				}
				auto h = attrs.find("_hidden");
				node.hidden = h != attrs.end() && h->second == "1";
				if (!good) {
					f.warnings.push_back("A scene node (" + tag + ") is damaged and was skipped.");
				} else if (f.nodes.count(id_val)) {
					f.warnings.push_back("Two scene nodes have the id " + std::to_string(id_val) + "; the first one is used.");
				} else {
					f.nodes[id_val] = node;
				}
			}
		}
		pos += body_size;
		if ((size_t)m > limit - pos) {
			break;
		}
		pos += (size_t)m; // children of this chunk are not used
	}
	if (dropped_voxels) {
		f.warnings.push_back(std::to_string(dropped_voxels) + " voxel(s) outside their model or without a color were ignored.");
	}
	if (f.models.empty()) {
		res.error = "The file contains no voxel models.";
		return res;
	}
	res.ok = true;
	return res;
}

} // namespace ExtraFormats
