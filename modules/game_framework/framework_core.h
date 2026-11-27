/**************************************************************************/
/*  framework_core.h                                                      */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent helpers for the game framework: save-file container framing, slot-name
// sanitising, console command tokenising and attribute (stat) math. No engine headers on purpose
// so everything here is unit-testable with a plain compiler (see tests_standalone/).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace FrameworkCore {

// ---------------------------------------------------------------------------------------------
// Slot names
// ---------------------------------------------------------------------------------------------

// Keeps [A-Za-z0-9_-], maps space and '.' to '_', drops everything else (path separators, non-ASCII,
// control characters). Result is at most 64 bytes. An empty result means "invalid slot name".
inline std::string sanitize_slot_name(const std::string &p_name) {
	std::string out;
	for (size_t i = 0; i < p_name.size() && out.size() < 64; i++) {
		const char c = p_name[i];
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') {
			out.push_back(c);
		} else if (c == ' ' || c == '.') {
			out.push_back('_');
		}
	}
	return out;
}

// ---------------------------------------------------------------------------------------------
// Save container:  "VXSV" | u32 version | u32 meta_len | u32 payload_len | u32 checksum | meta | payload
// All integers little-endian. The checksum is FNV-1a over meta followed by payload.
// ---------------------------------------------------------------------------------------------

static const uint32_t CONTAINER_VERSION = 1;
static const size_t CONTAINER_HEADER_SIZE = 20;

enum ContainerResult {
	CONTAINER_OK,
	CONTAINER_TOO_SHORT,
	CONTAINER_BAD_MAGIC,
	CONTAINER_BAD_VERSION,
	CONTAINER_BAD_LENGTH,
	CONTAINER_BAD_CHECKSUM,
};

inline uint32_t fnv1a32(const uint8_t *p_data, size_t p_len, uint32_t p_seed = 2166136261u) {
	uint32_t h = p_seed;
	for (size_t i = 0; i < p_len; i++) {
		h ^= p_data[i];
		h *= 16777619u;
	}
	return h;
}

inline void put_u32(std::vector<uint8_t> &r_out, uint32_t p_v) {
	for (int i = 0; i < 4; i++) {
		r_out.push_back((uint8_t)((p_v >> (8 * i)) & 0xff));
	}
}

inline uint32_t get_u32(const uint8_t *p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline std::vector<uint8_t> encode_container(const uint8_t *p_meta, size_t p_meta_len, const uint8_t *p_payload, size_t p_payload_len) {
	std::vector<uint8_t> out;
	out.reserve(CONTAINER_HEADER_SIZE + p_meta_len + p_payload_len);
	out.push_back('V');
	out.push_back('X');
	out.push_back('S');
	out.push_back('V');
	put_u32(out, CONTAINER_VERSION);
	put_u32(out, (uint32_t)p_meta_len);
	put_u32(out, (uint32_t)p_payload_len);
	uint32_t sum = fnv1a32(p_meta, p_meta_len);
	sum = fnv1a32(p_payload, p_payload_len, sum);
	put_u32(out, sum);
	out.insert(out.end(), p_meta, p_meta + p_meta_len);
	out.insert(out.end(), p_payload, p_payload + p_payload_len);
	return out;
}

struct Container {
	uint32_t version = 0;
	size_t meta_offset = 0;
	size_t meta_len = 0;
	size_t payload_offset = 0;
	size_t payload_len = 0;
};

inline ContainerResult decode_container(const uint8_t *p_data, size_t p_size, Container &r_out) {
	if (p_size < CONTAINER_HEADER_SIZE) {
		return CONTAINER_TOO_SHORT;
	}
	if (memcmp(p_data, "VXSV", 4) != 0) {
		return CONTAINER_BAD_MAGIC;
	}
	const uint32_t version = get_u32(p_data + 4);
	if (version == 0 || version > CONTAINER_VERSION) {
		return CONTAINER_BAD_VERSION;
	}
	const uint64_t meta_len = get_u32(p_data + 8);
	const uint64_t payload_len = get_u32(p_data + 12);
	if ((uint64_t)CONTAINER_HEADER_SIZE + meta_len + payload_len != (uint64_t)p_size) {
		return CONTAINER_BAD_LENGTH;
	}
	const uint8_t *meta = p_data + CONTAINER_HEADER_SIZE;
	const uint8_t *payload = meta + meta_len;
	uint32_t sum = fnv1a32(meta, (size_t)meta_len);
	sum = fnv1a32(payload, (size_t)payload_len, sum);
	if (sum != get_u32(p_data + 16)) {
		return CONTAINER_BAD_CHECKSUM;
	}
	r_out.version = version;
	r_out.meta_offset = CONTAINER_HEADER_SIZE;
	r_out.meta_len = (size_t)meta_len;
	r_out.payload_offset = CONTAINER_HEADER_SIZE + (size_t)meta_len;
	r_out.payload_len = (size_t)payload_len;
	return CONTAINER_OK;
}

// Only the meta section, for slot listings that should not decode the whole save.
inline const char *container_error_text(ContainerResult p_r) {
	switch (p_r) {
		case CONTAINER_OK:
			return "ok";
		case CONTAINER_TOO_SHORT:
			return "file too short";
		case CONTAINER_BAD_MAGIC:
			return "not a VOXEL ENGINE save file";
		case CONTAINER_BAD_VERSION:
			return "unsupported save version";
		case CONTAINER_BAD_LENGTH:
			return "save file is truncated or has trailing data";
		case CONTAINER_BAD_CHECKSUM:
			return "save file is corrupt (checksum mismatch)";
	}
	return "unknown error";
}

// ---------------------------------------------------------------------------------------------
// Console tokenising: whitespace separated, '...' and "..." group words, backslash escapes the next
// character. Returns false for an unterminated quote or dangling backslash.
// ---------------------------------------------------------------------------------------------

inline bool tokenize_command(const std::string &p_line, std::vector<std::string> &r_tokens) {
	r_tokens.clear();
	std::string cur;
	bool in_token = false;
	char quote = 0;
	for (size_t i = 0; i < p_line.size(); i++) {
		const char c = p_line[i];
		if (c == '\\') {
			if (i + 1 >= p_line.size()) {
				return false;
			}
			cur.push_back(p_line[++i]);
			in_token = true;
		} else if (quote) {
			if (c == quote) {
				quote = 0;
			} else {
				cur.push_back(c);
			}
		} else if (c == '"' || c == '\'') {
			quote = c;
			in_token = true;
		} else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
			if (in_token) {
				r_tokens.push_back(cur);
				cur.clear();
				in_token = false;
			}
		} else {
			cur.push_back(c);
			in_token = true;
		}
	}
	if (quote) {
		return false;
	}
	if (in_token) {
		r_tokens.push_back(cur);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// Attribute math. value = (base + sum(ADD)) * (1 + sum(PERCENT_ADD)) * product(MULTIPLY);
// if any OVERRIDE modifier exists the most recently added one wins over everything else.
// ---------------------------------------------------------------------------------------------

enum ModifierType {
	MOD_ADD,
	MOD_PERCENT_ADD,
	MOD_MULTIPLY,
	MOD_OVERRIDE,
};

struct Modifier {
	int type = MOD_ADD;
	double value = 0.0;
};

inline double compute_attribute(double p_base, const std::vector<Modifier> &p_mods) {
	double add = 0.0, pct = 0.0, mul = 1.0;
	bool has_override = false;
	double override_value = 0.0;
	for (size_t i = 0; i < p_mods.size(); i++) {
		const Modifier &m = p_mods[i];
		switch (m.type) {
			case MOD_ADD:
				add += m.value;
				break;
			case MOD_PERCENT_ADD:
				pct += m.value;
				break;
			case MOD_MULTIPLY:
				mul *= m.value;
				break;
			case MOD_OVERRIDE:
				has_override = true;
				override_value = m.value;
				break;
		}
	}
	if (has_override) {
		return override_value;
	}
	return (p_base + add) * (1.0 + pct) * mul;
}

// ---------------------------------------------------------------------------------------------
// Time-scale effects: constant p_scale until the last p_fade seconds, then eases back to 1.0.
// ---------------------------------------------------------------------------------------------

inline double effect_scale(double p_scale, double p_remaining, double p_fade) {
	if (p_fade <= 0.0 || p_remaining >= p_fade) {
		return p_scale;
	}
	const double t = 1.0 - (p_remaining < 0.0 ? 0.0 : p_remaining) / p_fade;
	return p_scale + (1.0 - p_scale) * t;
}

} // namespace FrameworkCore
