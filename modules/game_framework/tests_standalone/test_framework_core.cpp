/**************************************************************************/
/*  test_framework_core.cpp                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "../framework_core.h"

#include <cassert>
#include <cmath>
#include <cstdio>

using namespace FrameworkCore;

static bool near(double a, double b) {
	return std::fabs(a - b) < 1e-9;
}

int main() {
	// Slot names.
	assert(sanitize_slot_name("slot 1") == "slot_1");
	assert(sanitize_slot_name("../../etc/passwd") == "____etcpasswd");
	assert(sanitize_slot_name("a/b\\c:d") == "abcd");
	assert(sanitize_slot_name("///").empty());
	assert(sanitize_slot_name(std::string(200, 'x')).size() == 64);
	assert(sanitize_slot_name("sa\xc3\xa9ve") == "save");

	// Container round trip.
	const uint8_t meta[] = { 1, 2, 3 };
	const uint8_t payload[] = { 9, 8, 7, 6, 5 };
	std::vector<uint8_t> blob = encode_container(meta, 3, payload, 5);
	assert(blob.size() == CONTAINER_HEADER_SIZE + 8);
	Container c;
	assert(decode_container(blob.data(), blob.size(), c) == CONTAINER_OK);
	assert(c.meta_len == 3 && c.payload_len == 5);
	assert(memcmp(blob.data() + c.meta_offset, meta, 3) == 0);
	assert(memcmp(blob.data() + c.payload_offset, payload, 5) == 0);

	// Empty sections are valid.
	std::vector<uint8_t> empty = encode_container(nullptr, 0, nullptr, 0);
	assert(decode_container(empty.data(), empty.size(), c) == CONTAINER_OK);
	assert(c.meta_len == 0 && c.payload_len == 0);

	// Corruption detection: every single-byte flip must be rejected.
	for (size_t i = 0; i < blob.size(); i++) {
		std::vector<uint8_t> bad = blob;
		bad[i] ^= 0x40;
		assert(decode_container(bad.data(), bad.size(), c) != CONTAINER_OK);
	}
	// Truncation and trailing garbage.
	assert(decode_container(blob.data(), 10, c) == CONTAINER_TOO_SHORT);
	assert(decode_container(blob.data(), blob.size() - 1, c) == CONTAINER_BAD_LENGTH);
	std::vector<uint8_t> trailing = blob;
	trailing.push_back(0);
	assert(decode_container(trailing.data(), trailing.size(), c) == CONTAINER_BAD_LENGTH);
	// Wrong magic / future version.
	std::vector<uint8_t> magic = blob;
	magic[0] = 'X';
	assert(decode_container(magic.data(), magic.size(), c) == CONTAINER_BAD_MAGIC);
	std::vector<uint8_t> future = blob;
	future[4] = 2;
	assert(decode_container(future.data(), future.size(), c) == CONTAINER_BAD_VERSION);
	// Huge declared lengths must not overflow.
	std::vector<uint8_t> huge = blob;
	huge[8] = huge[9] = huge[10] = huge[11] = 0xff;
	huge[12] = huge[13] = huge[14] = huge[15] = 0xff;
	assert(decode_container(huge.data(), huge.size(), c) == CONTAINER_BAD_LENGTH);

	// Tokenizer.
	std::vector<std::string> t;
	assert(tokenize_command("  spawn   zombie 10  ", t) && t.size() == 3 && t[0] == "spawn" && t[2] == "10");
	assert(tokenize_command("say \"hello world\" 'a b'", t) && t.size() == 3 && t[1] == "hello world" && t[2] == "a b");
	assert(tokenize_command("echo \"\"", t) && t.size() == 2 && t[1].empty());
	assert(tokenize_command("echo a\\ b", t) && t.size() == 2 && t[1] == "a b");
	assert(tokenize_command("echo \"it's\"", t) && t[1] == "it's");
	assert(tokenize_command("", t) && t.empty());
	assert(!tokenize_command("echo \"open", t));
	assert(!tokenize_command("echo trailing\\", t));

	// Attribute math.
	std::vector<Modifier> m;
	assert(near(compute_attribute(100, m), 100));
	m.push_back({ MOD_ADD, 20 });
	m.push_back({ MOD_PERCENT_ADD, 0.5 });
	m.push_back({ MOD_PERCENT_ADD, 0.5 });
	m.push_back({ MOD_MULTIPLY, 0.5 });
	assert(near(compute_attribute(100, m), (100 + 20) * 2.0 * 0.5));
	m.push_back({ MOD_OVERRIDE, 7 });
	m.push_back({ MOD_OVERRIDE, 3 });
	assert(near(compute_attribute(100, m), 3));

	// Time-scale effect easing.
	assert(near(effect_scale(0.2, 1.0, 0.0), 0.2));
	assert(near(effect_scale(0.2, 5.0, 0.5), 0.2));
	assert(near(effect_scale(0.2, 0.5, 0.5), 0.2));
	assert(near(effect_scale(0.2, 0.25, 0.5), 0.6));
	assert(near(effect_scale(0.2, 0.0, 0.5), 1.0));
	assert(near(effect_scale(0.2, -1.0, 0.5), 1.0));

	// FNV-1a known vector: "a" -> 0xe40c292c.
	assert(fnv1a32((const uint8_t *)"a", 1) == 0xe40c292cu);

	printf("all framework_core tests passed\n");
	return 0;
}
