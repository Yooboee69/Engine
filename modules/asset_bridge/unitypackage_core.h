/**************************************************************************/
/*  unitypackage_core.h                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Reads a .unitypackage: a gzip-compressed tar archive in which every asset is a folder named by
// its GUID holding "asset" (the file), "asset.meta" (its .meta text), "pathname" (where it lives in
// the Unity project) and sometimes "preview.png".
//
// Safety: the archive is untrusted input. Every size is checked against the real buffer, entry
// count / total size / single file size are limited, tar header checksums are verified, and a
// pathname is accepted only as a relative path without ".." (see sanitize_relative_path).
// Gzip decompression is pluggable (the engine passes zlib through its Compression class) so that
// this header needs no library.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace AssetBridge {

struct PackageLimits {
	uint64_t max_total_bytes = 2ULL * 1024 * 1024 * 1024; // decompressed size of the whole archive
	uint64_t max_file_bytes = 1024ULL * 1024 * 1024; // one entry
	size_t max_entries = 200000;
};

struct PackageAsset {
	std::string guid; // 32 hex digits, lower case
	std::string path; // sanitised relative path with '/' separators ("Assets/Models/tree.fbx"); empty if unusable
	bool has_data = false;
	size_t data_offset = 0; // into PackageContents::tar
	size_t data_size = 0;
	std::string meta; // text of "asset.meta"; empty if missing
	bool is_folder = false; // pathname + meta but no data: a folder in the Unity project
};

struct PackageContents {
	std::vector<uint8_t> tar;
	std::vector<PackageAsset> assets; // sorted by path, then guid
	std::vector<std::string> warnings;
	std::string error; // non-empty: nothing in `assets` can be trusted (it is empty)

	const uint8_t *data_of(const PackageAsset &p_asset) const { return p_asset.has_data ? tar.data() + p_asset.data_offset : nullptr; }
};

// Gunzip callback: decompress p_in into r_out, never producing more than p_max_out bytes. Return
// false (and set r_error) on any failure, including exceeding p_max_out.
using GunzipFn = std::function<bool(const uint8_t *p_in, size_t p_size, uint64_t p_max_out, std::vector<uint8_t> &r_out, std::string &r_error)>;

inline bool looks_like_gzip(const uint8_t *p_data, size_t p_size) {
	return p_size >= 3 && p_data[0] == 0x1F && p_data[1] == 0x8B && p_data[2] == 0x08;
}

// Turns an in-archive path into a safe relative project path. Returns false if it must be refused
// (absolute, drive letter, "..", control characters, empty, too long). Characters that are invalid
// in file names on common systems are replaced by '_' and p_changed is set.
inline bool sanitize_relative_path(const std::string &p_in, std::string &r_out, bool &r_changed) {
	r_out.clear();
	r_changed = false;
	if (p_in.empty() || p_in.size() > 1024) {
		return false;
	}
	std::string s = p_in;
	for (char &c : s) {
		if (c == '\\') {
			c = '/';
		}
		if ((unsigned char)c < 0x20 || c == 0x7F) {
			return false;
		}
	}
	if (s[0] == '/') {
		return false;
	}
	if (s.size() >= 2 && s[1] == ':') {
		return false; // "C:..."
	}
	std::vector<std::string> parts;
	size_t start = 0;
	while (start <= s.size()) {
		size_t end = s.find('/', start);
		if (end == std::string::npos) {
			end = s.size();
		}
		std::string part = s.substr(start, end - start);
		start = end + 1;
		if (part.empty() || part == ".") {
			continue;
		}
		if (part == "..") {
			return false;
		}
		for (char &c : part) {
			if (c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
				c = '_';
				r_changed = true;
			}
		}
		// Names that are only dots/spaces at the end are troublesome on Windows.
		while (!part.empty() && (part.back() == ' ' || part.back() == '.')) {
			part.pop_back();
			r_changed = true;
		}
		if (part.empty()) {
			return false;
		}
		parts.push_back(part);
	}
	if (parts.empty()) {
		return false;
	}
	for (size_t i = 0; i < parts.size(); i++) {
		if (i) {
			r_out += '/';
		}
		r_out += parts[i];
	}
	return true;
}

namespace PackageDetail {

inline bool all_zero(const uint8_t *p_block) {
	for (int i = 0; i < 512; i++) {
		if (p_block[i]) {
			return false;
		}
	}
	return true;
}

// Octal (or GNU base-256) number from a tar header field. Returns false if malformed.
inline bool parse_number(const uint8_t *p_field, size_t p_len, uint64_t &r_value) {
	r_value = 0;
	if (p_len == 0) {
		return false;
	}
	if (p_field[0] & 0x80) { // base-256, big endian, first byte's top bit set
		if (p_field[0] & 0x40) {
			return false; // negative
		}
		uint64_t v = p_field[0] & 0x3F;
		for (size_t i = 1; i < p_len; i++) {
			if (v > (UINT64_MAX >> 8)) {
				return false;
			}
			v = (v << 8) | p_field[i];
		}
		r_value = v;
		return true;
	}
	size_t i = 0;
	while (i < p_len && p_field[i] == ' ') {
		i++;
	}
	bool any = false;
	for (; i < p_len; i++) {
		const uint8_t c = p_field[i];
		if (c == 0 || c == ' ') {
			break;
		}
		if (c < '0' || c > '7') {
			return false;
		}
		if (r_value > (UINT64_MAX >> 3)) {
			return false;
		}
		r_value = (r_value << 3) | (uint64_t)(c - '0');
		any = true;
	}
	return any;
}

inline std::string field_string(const uint8_t *p_field, size_t p_len) {
	size_t n = 0;
	while (n < p_len && p_field[n]) {
		n++;
	}
	return std::string((const char *)p_field, n);
}

inline bool is_hex_guid(const std::string &p_text) {
	if (p_text.size() != 32) {
		return false;
	}
	for (char c : p_text) {
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	return true;
}

inline std::string lower_ascii(std::string s) {
	for (char &c : s) {
		if (c >= 'A' && c <= 'Z') {
			c = (char)(c - 'A' + 'a');
		}
	}
	return s;
}

} // namespace PackageDetail

// Parses an already-decompressed tar. p_tar is moved into the result.
inline PackageContents read_unitypackage_tar(std::vector<uint8_t> p_tar, const PackageLimits &p_limits = PackageLimits()) {
	using namespace PackageDetail;
	PackageContents out;
	out.tar = std::move(p_tar);
	const std::vector<uint8_t> &tar = out.tar;

	struct Pending {
		std::string guid;
		bool has_data = false;
		size_t data_offset = 0;
		size_t data_size = 0;
		bool has_pathname = false;
		std::string pathname;
		bool has_meta = false;
		std::string meta;
	};
	std::map<std::string, Pending> by_guid;
	std::vector<std::string> guid_order;

	size_t pos = 0;
	size_t entries = 0;
	uint64_t total = 0;
	int skipped_types = 0, ignored_names = 0;

	auto fail = [&](const std::string &p_message) {
		out.error = p_message;
		out.assets.clear();
	};

	while (true) {
		if (pos + 512 > tar.size()) {
			if (pos != tar.size()) {
				fail("The archive is truncated (partial header at byte " + std::to_string(pos) + ").");
			}
			break; // missing terminator blocks are tolerated
		}
		const uint8_t *h = tar.data() + pos;
		if (all_zero(h)) {
			break;
		}
		// Checksum: sum of all bytes with the checksum field counted as spaces.
		uint64_t stored = 0;
		if (!parse_number(h + 148, 8, stored)) {
			fail("Bad tar header (unreadable checksum) at byte " + std::to_string(pos) + ".");
			break;
		}
		uint64_t sum = 0;
		for (int i = 0; i < 512; i++) {
			sum += (i >= 148 && i < 156) ? (uint64_t)' ' : (uint64_t)h[i];
		}
		if (sum != stored) {
			fail("Bad tar header checksum at byte " + std::to_string(pos) + "; this is not a valid .unitypackage.");
			break;
		}
		uint64_t size = 0;
		if (!parse_number(h + 124, 12, size)) {
			fail("Bad tar header (size) at byte " + std::to_string(pos) + ".");
			break;
		}
		const char type = (char)h[156];
		const bool special = type == 'L' || type == 'K' || type == 'x' || type == 'g';
		if (size > p_limits.max_file_bytes) {
			fail("An entry is larger than the allowed " + std::to_string(p_limits.max_file_bytes) + " bytes.");
			break;
		}
		if (++entries > p_limits.max_entries) {
			fail("The archive has more than " + std::to_string(p_limits.max_entries) + " entries.");
			break;
		}
		const size_t data_pos = pos + 512;
		if (size > tar.size() || data_pos > tar.size() || (uint64_t)(tar.size() - data_pos) < size) {
			fail("The archive is truncated (entry data runs past the end).");
			break;
		}
		if (!special) {
			total += size;
			if (total > p_limits.max_total_bytes) {
				fail("The archive holds more than the allowed " + std::to_string(p_limits.max_total_bytes) + " bytes.");
				break;
			}
		}
		const size_t padded = (size_t)((size + 511) / 512 * 512);
		size_t next = data_pos + padded;
		if (next < data_pos) {
			fail("Bad tar entry size.");
			break;
		}
		if (next > tar.size()) {
			next = tar.size(); // the last entry may lack padding
		}

		// GNU long name / link ('L', 'K') and pax extended headers ('x', 'g') only describe the
		// next entry. A package entry is always named "<guid>/<file>" (short), and its long Unity
		// path is stored as the content of "pathname", so these records are skipped unread.
		if (special) {
			pos = next;
			continue;
		}

		std::string name = field_string(h, 100);
		if (h[257] == 'u' && h[258] == 's' && h[259] == 't' && h[260] == 'a' && h[261] == 'r') {
			const std::string prefix = field_string(h + 345, 155);
			if (!prefix.empty()) {
				name = prefix + "/" + name;
			}
		}
		pos = next;

		if (type != '0' && type != '\0') {
			if (type != '5') {
				skipped_types++; // links, devices, fifos
			}
			continue;
		}

		// Expected shape: "<guid>/<file>" (optionally with a leading "./").
		while (name.size() >= 2 && name[0] == '.' && name[1] == '/') {
			name = name.substr(2);
		}
		const size_t slash = name.find('/');
		if (slash == std::string::npos) {
			ignored_names++;
			continue;
		}
		const std::string guid_part = name.substr(0, slash);
		const std::string file_part = name.substr(slash + 1);
		if (!is_hex_guid(guid_part)) {
			ignored_names++;
			continue;
		}
		if (file_part.find('/') != std::string::npos || file_part.find("..") != std::string::npos) {
			out.warnings.push_back("Entry with an unsafe name was skipped.");
			continue;
		}
		const std::string guid = lower_ascii(guid_part);
		auto it = by_guid.find(guid);
		if (it == by_guid.end()) {
			it = by_guid.emplace(guid, Pending()).first;
			it->second.guid = guid;
			guid_order.push_back(guid);
		}
		Pending &p = it->second;
		if (file_part == "asset") {
			p.has_data = true;
			p.data_offset = data_pos;
			p.data_size = (size_t)size;
		} else if (file_part == "asset.meta") {
			p.has_meta = true;
			p.meta = std::string((const char *)tar.data() + data_pos, (size_t)size);
		} else if (file_part == "pathname") {
			p.has_pathname = true;
			std::string t((const char *)tar.data() + data_pos, (size_t)size);
			const size_t nl = t.find_first_of("\r\n");
			if (nl != std::string::npos) {
				t = t.substr(0, nl);
			}
			while (!t.empty() && (t.back() == ' ' || t.back() == '\0' || t.back() == '\t')) {
				t.pop_back();
			}
			p.pathname = t;
		} // "preview.png" and anything else are ignored
	}

	if (!out.error.empty()) {
		return out;
	}

	for (const std::string &guid : guid_order) {
		const Pending &p = by_guid[guid];
		PackageAsset a;
		a.guid = p.guid;
		a.has_data = p.has_data;
		a.data_offset = p.data_offset;
		a.data_size = p.data_size;
		a.meta = p.meta;
		if (!p.has_pathname) {
			out.warnings.push_back("Asset " + p.guid + " has no pathname and was skipped.");
			continue;
		}
		bool changed = false;
		if (!sanitize_relative_path(p.pathname, a.path, changed)) {
			out.warnings.push_back("Asset " + p.guid + " has an unsafe or empty pathname and was skipped.");
			continue;
		}
		if (changed) {
			out.warnings.push_back("The path of asset " + p.guid + " contained characters that are not allowed in file names; they were replaced by '_' (" + a.path + ").");
		}
		a.is_folder = !p.has_data;
		out.assets.push_back(a);
	}
	std::sort(out.assets.begin(), out.assets.end(), [](const PackageAsset &a, const PackageAsset &b) {
		return a.path != b.path ? a.path < b.path : a.guid < b.guid;
	});
	for (size_t i = 1; i < out.assets.size(); i++) {
		if (lower_ascii(out.assets[i].path) == lower_ascii(out.assets[i - 1].path)) {
			out.warnings.push_back("Two assets map to the same path (ignoring case): " + out.assets[i].path + ". The second one would overwrite the first.");
		}
	}
	if (skipped_types) {
		out.warnings.push_back(std::to_string(skipped_types) + " archive entr" + (skipped_types == 1 ? "y" : "ies") + " of an unsupported kind (links, devices) were skipped.");
	}
	if (ignored_names) {
		out.warnings.push_back(std::to_string(ignored_names) + " archive entr" + (ignored_names == 1 ? "y" : "ies") + " did not look like Unity package content and were ignored.");
	}
	return out;
}

// Full .unitypackage: gunzip (if gzip) then parse the tar.
inline PackageContents read_unitypackage(const std::vector<uint8_t> &p_file, const GunzipFn &p_gunzip, const PackageLimits &p_limits = PackageLimits()) {
	if (looks_like_gzip(p_file.data(), p_file.size())) {
		if (!p_gunzip) {
			PackageContents c;
			c.error = "No decompressor is available.";
			return c;
		}
		std::vector<uint8_t> tar;
		std::string err;
		if (!p_gunzip(p_file.data(), p_file.size(), p_limits.max_total_bytes + (uint64_t)p_file.size(), tar, err)) {
			PackageContents c;
			c.error = "Could not decompress the package: " + (err.empty() ? std::string("unknown error") : err);
			return c;
		}
		return read_unitypackage_tar(std::move(tar), p_limits);
	}
	return read_unitypackage_tar(p_file, p_limits);
}

} // namespace AssetBridge
