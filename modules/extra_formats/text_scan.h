/**************************************************************************/
/*  text_scan.h                                                           */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Locale-independent number parsing and a whitespace tokenizer for the text formats (ASCII STL,
// ASCII PLY, PLY headers). strtod is avoided on purpose: it depends on the C locale, where a
// comma decimal separator would silently break every coordinate.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

namespace ExtraFormats {

inline bool is_space_char(char c) {
	return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

// Decimal number: [+-] digits [. digits] [e|E [+-] digits], or [+-] . digits. The whole range must be
// consumed. "nan", "inf", hex and empty ranges are rejected, and so is a result that is not finite.
inline bool parse_double(const char *p_begin, const char *p_end, double &r_out) {
	const char *p = p_begin;
	if (p >= p_end) {
		return false;
	}
	bool negative = false;
	if (*p == '+' || *p == '-') {
		negative = *p == '-';
		p++;
	}
	uint64_t mantissa = 0;
	int digits_used = 0; // significant digits stored in mantissa (max 19)
	int exp10 = 0;
	int total_digits = 0;
	while (p < p_end && *p >= '0' && *p <= '9') {
		total_digits++;
		if (digits_used < 19) {
			mantissa = mantissa * 10 + (uint64_t)(*p - '0');
			if (mantissa != 0) {
				digits_used++;
			}
		} else {
			exp10++; // digit dropped: it still counts for magnitude
		}
		p++;
	}
	if (p < p_end && *p == '.') {
		p++;
		while (p < p_end && *p >= '0' && *p <= '9') {
			total_digits++;
			if (digits_used < 19) {
				mantissa = mantissa * 10 + (uint64_t)(*p - '0');
				if (mantissa != 0) {
					digits_used++;
				}
				exp10--;
			}
			p++;
		}
	}
	if (total_digits == 0) {
		return false;
	}
	if (p < p_end && (*p == 'e' || *p == 'E')) {
		p++;
		bool exp_negative = false;
		if (p < p_end && (*p == '+' || *p == '-')) {
			exp_negative = *p == '-';
			p++;
		}
		if (p >= p_end || *p < '0' || *p > '9') {
			return false;
		}
		int e = 0;
		while (p < p_end && *p >= '0' && *p <= '9') {
			if (e < 100000) {
				e = e * 10 + (*p - '0');
			}
			p++;
		}
		exp10 += exp_negative ? -e : e;
	}
	if (p != p_end) {
		return false;
	}
	double v = (double)mantissa;
	if (mantissa != 0) {
		if (exp10 > 400) {
			return false;
		}
		if (exp10 < -400) {
			v = 0.0;
		} else if (exp10 != 0) {
			v = exp10 > 0 ? v * std::pow(10.0, exp10) : v / std::pow(10.0, -exp10);
		}
	}
	if (!std::isfinite(v)) {
		return false;
	}
	r_out = negative ? -v : v;
	return true;
}

// Plain decimal integer with an optional sign, no overflow past int64.
inline bool parse_int64(const char *p_begin, const char *p_end, int64_t &r_out) {
	const char *p = p_begin;
	if (p >= p_end) {
		return false;
	}
	bool negative = false;
	if (*p == '+' || *p == '-') {
		negative = *p == '-';
		p++;
	}
	if (p >= p_end) {
		return false;
	}
	uint64_t v = 0;
	for (; p < p_end; p++) {
		if (*p < '0' || *p > '9') {
			return false;
		}
		const uint64_t d = (uint64_t)(*p - '0');
		if (v > (UINT64_MAX - d) / 10) {
			return false;
		}
		v = v * 10 + d;
	}
	if (negative) {
		if (v > (uint64_t)INT64_MAX + 1) {
			return false;
		}
		r_out = v == (uint64_t)INT64_MAX + 1 ? INT64_MIN : -(int64_t)v;
	} else {
		if (v > (uint64_t)INT64_MAX) {
			return false;
		}
		r_out = (int64_t)v;
	}
	return true;
}

class TextReader {
	const char *p;
	const char *end;

public:
	TextReader(const char *p_begin, const char *p_end) :
			p(p_begin), end(p_end) {}

	size_t remaining() const { return (size_t)(end - p); }

	void skip_space() {
		while (p < end && is_space_char(*p)) {
			p++;
		}
	}

	bool at_end() {
		skip_space();
		return p >= end;
	}

	// Next whitespace-delimited token. False at the end of the data.
	bool token(const char *&r_begin, const char *&r_end) {
		skip_space();
		if (p >= end) {
			return false;
		}
		r_begin = p;
		while (p < end && !is_space_char(*p)) {
			p++;
		}
		r_end = p;
		return true;
	}

	bool token_string(std::string &r_out) {
		const char *b, *e;
		if (!token(b, e)) {
			return false;
		}
		r_out.assign(b, (size_t)(e - b));
		return true;
	}

	bool next_double(double &r_out) {
		const char *b, *e;
		return token(b, e) && parse_double(b, e, r_out);
	}

	bool next_int64(int64_t &r_out) {
		const char *b, *e;
		return token(b, e) && parse_int64(b, e, r_out);
	}

	// Skips the rest of the current line (up to and including the newline).
	void skip_line() {
		while (p < end && *p != '\n') {
			p++;
		}
		if (p < end) {
			p++;
		}
	}
};

} // namespace ExtraFormats
