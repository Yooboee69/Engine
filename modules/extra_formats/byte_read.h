/**************************************************************************/
/*  byte_read.h                                                           */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Byte-order independent readers for binary file data (they never cast a pointer to a wider type,
// so they are safe on unaligned data and on any host endianness).

#include <cstdint>
#include <cstring>

namespace ExtraFormats {

inline uint16_t read_u16(const uint8_t *p_data, bool p_little) {
	return p_little ? (uint16_t)(p_data[0] | (p_data[1] << 8)) : (uint16_t)((p_data[0] << 8) | p_data[1]);
}

inline uint32_t read_u32(const uint8_t *p_data, bool p_little) {
	if (p_little) {
		return (uint32_t)p_data[0] | ((uint32_t)p_data[1] << 8) | ((uint32_t)p_data[2] << 16) | ((uint32_t)p_data[3] << 24);
	}
	return (uint32_t)p_data[3] | ((uint32_t)p_data[2] << 8) | ((uint32_t)p_data[1] << 16) | ((uint32_t)p_data[0] << 24);
}

inline uint64_t read_u64(const uint8_t *p_data, bool p_little) {
	const uint64_t a = read_u32(p_data, p_little);
	const uint64_t b = read_u32(p_data + 4, p_little);
	return p_little ? (a | (b << 32)) : ((a << 32) | b);
}

inline float read_f32(const uint8_t *p_data, bool p_little) {
	const uint32_t bits = read_u32(p_data, p_little);
	float f;
	std::memcpy(&f, &bits, 4);
	return f;
}

inline double read_f64(const uint8_t *p_data, bool p_little) {
	const uint64_t bits = read_u64(p_data, p_little);
	double d;
	std::memcpy(&d, &bits, 8);
	return d;
}

} // namespace ExtraFormats
