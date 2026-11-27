/**************************************************************************/
/*  stl_parser.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// STL reader (ASCII and binary). Engine-free; tested on its own.
//
// What is read: the triangles. What is not: per-facet normals (STL files often carry zero or wrong
// ones, so they are recomputed from the vertices), colors stored in the binary attribute bytes, and
// solid names. Several "solid" blocks in one ASCII file are merged into one mesh.
// The result is un-indexed (three vertices per triangle) in the file's counter-clockwise winding.

#include "byte_read.h"
#include "mesh_data.h"
#include "text_scan.h"

namespace ExtraFormats {

struct StlLimits {
	uint64_t max_triangles = 20000000;
};

struct StlResult {
	bool ok = false;
	std::string error;
	bool binary = false;
	MeshData mesh;
};

namespace StlDetail {

inline bool begins_with_solid(const uint8_t *p_data, size_t p_size) {
	size_t i = 0;
	// UTF-8 byte order mark, then white space, then "solid" (any case).
	if (p_size >= 3 && p_data[0] == 0xEF && p_data[1] == 0xBB && p_data[2] == 0xBF) {
		i = 3;
	}
	while (i < p_size && is_space_char((char)p_data[i])) {
		i++;
	}
	static const char word[] = "solid";
	if (p_size - i < 5) {
		return false;
	}
	for (int k = 0; k < 5; k++) {
		char c = (char)p_data[i + k];
		if (c >= 'A' && c <= 'Z') {
			c = (char)(c - 'A' + 'a');
		}
		if (c != word[k]) {
			return false;
		}
	}
	return true;
}

inline void finish_unindexed(StlResult &r_result) {
	const size_t vc = r_result.mesh.vertex_count();
	r_result.mesh.indices.resize(vc);
	for (size_t i = 0; i < vc; i++) {
		r_result.mesh.indices[i] = (uint32_t)i;
	}
}

inline StlResult parse_binary(const uint8_t *p_data, size_t p_size, const StlLimits &p_limits) {
	StlResult res;
	res.binary = true;
	const uint64_t declared = read_u32(p_data + 80, true);
	const uint64_t available = (p_size - 84) / 50;
	uint64_t count = declared;
	if (declared > available) {
		count = available;
		res.mesh.warnings.push_back("The file is cut short: it announces " + std::to_string(declared) + " triangles but holds " + std::to_string(available) + ". Only those were read.");
	} else if (84 + declared * 50 < p_size) {
		res.mesh.warnings.push_back("There are " + std::to_string(p_size - 84 - declared * 50) + " unused bytes after the last triangle.");
	}
	if (count == 0) {
		res.error = "The STL file contains no triangles.";
		return res;
	}
	if (count > p_limits.max_triangles) {
		res.error = "The STL file has " + std::to_string(count) + " triangles, more than the limit of " + std::to_string(p_limits.max_triangles) + ".";
		return res;
	}
	res.mesh.positions.resize((size_t)count * 9);
	const uint8_t *p = p_data + 84;
	for (uint64_t t = 0; t < count; t++, p += 50) {
		for (int k = 0; k < 9; k++) {
			const float f = read_f32(p + 12 + k * 4, true);
			if (!std::isfinite(f)) {
				res.error = "Triangle " + std::to_string(t) + " has a coordinate that is not a finite number.";
				return res;
			}
			res.mesh.positions[(size_t)t * 9 + k] = f;
		}
	}
	finish_unindexed(res);
	res.ok = true;
	return res;
}

inline StlResult parse_ascii(const uint8_t *p_data, size_t p_size, const StlLimits &p_limits) {
	StlResult res;
	TextReader rd((const char *)p_data, (const char *)p_data + p_size);
	size_t solids = 0, bad_facets = 0;
	size_t facet_start = 0;
	bool in_facet = false;
	uint64_t triangles = 0;
	const char *b, *e;
	while (rd.token(b, e)) {
		const std::string w(b, (size_t)(e - b));
		std::string lw = w;
		for (char &c : lw) {
			if (c >= 'A' && c <= 'Z') {
				c = (char)(c - 'A' + 'a');
			}
		}
		if (lw == "solid" || lw == "endsolid") {
			if (lw == "solid") {
				solids++;
			}
			rd.skip_line(); // the rest of the line is the solid's name
		} else if (lw == "facet") {
			if (in_facet) {
				bad_facets++;
				res.mesh.positions.resize(facet_start);
			}
			in_facet = true;
			facet_start = res.mesh.positions.size();
		} else if (lw == "vertex") {
			if (!in_facet) {
				res.error = "A vertex was found outside of a facet.";
				return res;
			}
			double v[3];
			for (int k = 0; k < 3; k++) {
				if (!rd.next_double(v[k])) {
					res.error = "A vertex line has a missing or unreadable number.";
					return res;
				}
			}
			if (res.mesh.positions.size() - facet_start >= 9) {
				res.error = "A facet has more than three vertices.";
				return res;
			}
			for (int k = 0; k < 3; k++) {
				const float f = (float)v[k];
				if (!std::isfinite(f)) {
					res.error = "A vertex coordinate is too large for a 32-bit float.";
					return res;
				}
				res.mesh.positions.push_back(f);
			}
		} else if (lw == "endfacet") {
			if (!in_facet || res.mesh.positions.size() - facet_start != 9) {
				bad_facets++;
				res.mesh.positions.resize(facet_start);
			} else {
				triangles++;
				if (triangles > p_limits.max_triangles) {
					res.error = "The STL file has more triangles than the limit of " + std::to_string(p_limits.max_triangles) + ".";
					return res;
				}
			}
			in_facet = false;
		}
		// "normal", "outer", "loop", "endloop" and the numbers after "normal" are ignored.
	}
	if (in_facet) {
		bad_facets++;
		res.mesh.positions.resize(facet_start);
	}
	if (bad_facets) {
		res.mesh.warnings.push_back(std::to_string(bad_facets) + " incomplete facet(s) were skipped.");
	}
	if (solids > 1) {
		res.mesh.warnings.push_back("The file holds " + std::to_string(solids) + " solids; they were merged into one mesh.");
	}
	if (triangles == 0) {
		res.error = "The STL file contains no triangles.";
		return res;
	}
	finish_unindexed(res);
	res.ok = true;
	return res;
}

} // namespace StlDetail

inline StlResult parse_stl(const uint8_t *p_data, size_t p_size, const StlLimits &p_limits = StlLimits()) {
	StlResult res;
	if (p_data == nullptr || p_size < 5) {
		res.error = "The file is too small to be an STL file.";
		return res;
	}
	// A binary file may start with the word "solid" in its 80-byte header, so the size decides first.
	if (p_size >= 84) {
		const uint64_t declared = read_u32(p_data + 80, true);
		if (84 + declared * 50 == p_size) {
			return StlDetail::parse_binary(p_data, p_size, p_limits);
		}
	}
	if (StlDetail::begins_with_solid(p_data, p_size)) {
		return StlDetail::parse_ascii(p_data, p_size, p_limits);
	}
	if (p_size >= 84) {
		return StlDetail::parse_binary(p_data, p_size, p_limits);
	}
	res.error = "This is not an STL file (no \"solid\" keyword and too small for the binary layout).";
	return res;
}

} // namespace ExtraFormats
