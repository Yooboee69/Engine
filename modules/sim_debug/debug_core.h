/**************************************************************************/
/*  debug_core.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Pure, engine-free helpers for the sim_debug module. Everything here is
// plain C++17 so it can be unit-tested with a normal compiler.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vxdbg {

// ---------------------------------------------------------------------------
// Fixed capacity ring buffer. Index 0 is the oldest element.
// ---------------------------------------------------------------------------
template <class T>
class Ring {
	std::vector<T> buf;
	size_t head = 0; // Next write slot.
	size_t count = 0;

public:
	explicit Ring(size_t p_capacity = 1) { buf.resize(std::max<size_t>(1, p_capacity)); }

	size_t capacity() const { return buf.size(); }
	size_t size() const { return count; }
	bool empty() const { return count == 0; }

	void clear() {
		head = 0;
		count = 0;
	}

	void push(const T &p_value) {
		buf[head] = p_value;
		head = (head + 1) % buf.size();
		if (count < buf.size()) {
			count++;
		}
	}

	// Index 0 = oldest, size() - 1 = newest. Caller must ensure p_index < size().
	const T &at(size_t p_index) const { return buf[(head + buf.size() - count + p_index) % buf.size()]; }
	T &at(size_t p_index) { return buf[(head + buf.size() - count + p_index) % buf.size()]; }

	// Changes capacity, keeping the newest elements.
	void set_capacity(size_t p_capacity) {
		p_capacity = std::max<size_t>(1, p_capacity);
		if (p_capacity == buf.size()) {
			return;
		}
		size_t keep = std::min(count, p_capacity);
		std::vector<T> next(p_capacity);
		for (size_t i = 0; i < keep; i++) {
			next[i] = at(count - keep + i);
		}
		buf.swap(next);
		count = keep;
		head = keep % buf.size();
	}

	// Drops every element newer than p_index (p_index itself is kept).
	void truncate_after(size_t p_index) {
		if (count == 0 || p_index + 1 >= count) {
			return;
		}
		size_t drop = count - (p_index + 1);
		head = (head + buf.size() - drop) % buf.size();
		count -= drop;
	}
};

// ---------------------------------------------------------------------------
// Frame time statistics over a sliding window.
// ---------------------------------------------------------------------------
class FrameStats {
	Ring<double> times;
	uint64_t total_frames = 0;
	double spike_multiplier = 2.5;
	double spike_min_seconds = 0.02;
	size_t warmup = 30;

	std::vector<double> sorted_copy() const {
		std::vector<double> v;
		v.reserve(times.size());
		for (size_t i = 0; i < times.size(); i++) {
			v.push_back(times.at(i));
		}
		std::sort(v.begin(), v.end());
		return v;
	}

public:
	explicit FrameStats(size_t p_window = 300) :
			times(p_window) {}

	void set_window(size_t p_window) { times.set_capacity(p_window); }
	size_t window() const { return times.capacity(); }
	size_t size() const { return times.size(); }
	uint64_t total() const { return total_frames; }
	void clear() {
		times.clear();
		total_frames = 0;
	}

	void set_spike_rule(double p_multiplier, double p_min_seconds) {
		spike_multiplier = std::max(1.0, p_multiplier);
		spike_min_seconds = std::max(0.0, p_min_seconds);
	}

	// Adds one frame time in seconds. Returns true if that frame was a spike:
	// slower than `multiplier` x the window median AND slower than the absolute
	// minimum. Invalid samples (negative, NaN, inf) are ignored.
	bool push(double p_seconds) {
		if (!std::isfinite(p_seconds) || p_seconds < 0.0) {
			return false;
		}
		bool spike = false;
		if (times.size() >= warmup) {
			double median = percentile(50.0);
			spike = p_seconds > median * spike_multiplier && p_seconds > spike_min_seconds;
		}
		times.push(p_seconds);
		total_frames++;
		return spike;
	}

	double last() const { return times.empty() ? 0.0 : times.at(times.size() - 1); }

	double average() const {
		if (times.empty()) {
			return 0.0;
		}
		double sum = 0.0;
		for (size_t i = 0; i < times.size(); i++) {
			sum += times.at(i);
		}
		return sum / double(times.size());
	}

	double min() const {
		if (times.empty()) {
			return 0.0;
		}
		double m = times.at(0);
		for (size_t i = 1; i < times.size(); i++) {
			m = std::min(m, times.at(i));
		}
		return m;
	}

	double max() const {
		if (times.empty()) {
			return 0.0;
		}
		double m = times.at(0);
		for (size_t i = 1; i < times.size(); i++) {
			m = std::max(m, times.at(i));
		}
		return m;
	}

	// Nearest-rank percentile, p in [0, 100]. p = 0 returns the minimum.
	double percentile(double p_percent) const {
		if (times.empty()) {
			return 0.0;
		}
		std::vector<double> v = sorted_copy();
		double p = std::min(100.0, std::max(0.0, p_percent));
		size_t rank = size_t(std::ceil(p / 100.0 * double(v.size())));
		rank = std::min(std::max<size_t>(1, rank), v.size());
		return v[rank - 1];
	}

	// Standard deviation of frame time in seconds (jitter).
	double jitter() const {
		if (times.size() < 2) {
			return 0.0;
		}
		double mean = average();
		double acc = 0.0;
		for (size_t i = 0; i < times.size(); i++) {
			double d = times.at(i) - mean;
			acc += d * d;
		}
		return std::sqrt(acc / double(times.size()));
	}

	double fps_average() const {
		double avg = average();
		return avg > 0.0 ? 1.0 / avg : 0.0;
	}

	// "1% low" FPS: the frame rate of the 99th percentile frame time.
	double fps_1percent_low() const {
		double p = percentile(99.0);
		return p > 0.0 ? 1.0 / p : 0.0;
	}

	size_t count_slower_than(double p_seconds) const {
		size_t n = 0;
		for (size_t i = 0; i < times.size(); i++) {
			if (times.at(i) > p_seconds) {
				n++;
			}
		}
		return n;
	}

	// Oldest-to-newest copy of the window.
	void copy_chronological(std::vector<double> &r_out) const {
		r_out.clear();
		r_out.reserve(times.size());
		for (size_t i = 0; i < times.size(); i++) {
			r_out.push_back(times.at(i));
		}
	}
};

// Smallest "round" frame-time ceiling (milliseconds) that fits the value, so a
// graph axis does not jump around every frame.
inline double graph_ceiling_ms(double p_max_ms) {
	static const double ladder[] = { 8.34, 16.67, 33.34, 50.0, 100.0, 200.0, 500.0, 1000.0 };
	if (!std::isfinite(p_max_ms) || p_max_ms <= 0.0) {
		return ladder[0];
	}
	for (double v : ladder) {
		if (p_max_ms <= v) {
			return v;
		}
	}
	return std::ceil(p_max_ms / 1000.0) * 1000.0;
}

// Reduces a series to at most p_buckets points keeping the MAX of each bucket,
// so single-frame spikes stay visible when the graph is narrower than the data.
inline void downsample_max(const std::vector<double> &p_in, size_t p_buckets, std::vector<double> &r_out) {
	r_out.clear();
	if (p_buckets == 0 || p_in.empty()) {
		return;
	}
	if (p_in.size() <= p_buckets) {
		r_out = p_in;
		return;
	}
	r_out.reserve(p_buckets);
	for (size_t b = 0; b < p_buckets; b++) {
		size_t from = b * p_in.size() / p_buckets;
		size_t to = (b + 1) * p_in.size() / p_buckets;
		if (to <= from) {
			to = from + 1;
		}
		double m = p_in[from];
		for (size_t i = from + 1; i < to && i < p_in.size(); i++) {
			m = std::max(m, p_in[i]);
		}
		r_out.push_back(m);
	}
}

// ---------------------------------------------------------------------------
// Fixed timestep clock with pause, time scale and frame stepping.
// Uses integer nanoseconds so it never drifts.
// ---------------------------------------------------------------------------
class FixedStepClock {
	int64_t step_ns = 16666667;
	int64_t accum_ns = 0;
	int max_substeps = 8;
	double scale = 1.0;
	bool paused = false;
	int pending_steps = 0;
	uint64_t ticks = 0;
	int64_t dropped_ns = 0;

public:
	void set_step_seconds(double p_seconds) {
		if (!std::isfinite(p_seconds)) {
			return;
		}
		step_ns = std::max<int64_t>(100000, int64_t(std::llround(p_seconds * 1e9)));
	}
	double step_seconds() const { return double(step_ns) * 1e-9; }

	void set_max_substeps(int p_max) { max_substeps = std::max(1, p_max); }
	int get_max_substeps() const { return max_substeps; }

	void set_time_scale(double p_scale) {
		if (!std::isfinite(p_scale)) {
			return;
		}
		scale = std::min(100.0, std::max(0.0, p_scale));
	}
	double get_time_scale() const { return scale; }

	void set_paused(bool p_paused) {
		paused = p_paused;
		if (!paused) {
			pending_steps = 0;
		}
	}
	bool is_paused() const { return paused; }

	// Only has an effect while paused: the next advance() returns these steps.
	void request_step(int p_count) {
		if (paused) {
			pending_steps = std::min(10000, pending_steps + std::max(0, p_count));
		}
	}

	// Returns how many fixed steps to simulate for this real-time delta.
	int advance(double p_real_seconds) {
		if (paused) {
			int n = pending_steps;
			pending_steps = 0;
			ticks += uint64_t(n);
			return n;
		}
		if (!std::isfinite(p_real_seconds) || p_real_seconds <= 0.0) {
			return 0;
		}
		double scaled = std::min(p_real_seconds * scale, 1000.0);
		accum_ns += int64_t(std::llround(scaled * 1e9));
		int n = 0;
		while (accum_ns >= step_ns && n < max_substeps) {
			accum_ns -= step_ns;
			n++;
		}
		if (accum_ns >= step_ns) {
			// Too far behind: drop the backlog instead of spiralling.
			int64_t rest = accum_ns % step_ns;
			dropped_ns += accum_ns - rest;
			accum_ns = rest;
		}
		ticks += uint64_t(n);
		return n;
	}

	uint64_t tick_count() const { return ticks; }
	double simulated_seconds() const { return double(ticks) * double(step_ns) * 1e-9; }
	double dropped_seconds() const { return double(dropped_ns) * 1e-9; }
	// Fraction of the next step already accumulated, for render interpolation.
	double alpha() const { return double(accum_ns) / double(step_ns); }

	void reset() {
		accum_ns = 0;
		pending_steps = 0;
		ticks = 0;
		dropped_ns = 0;
	}
};

// ---------------------------------------------------------------------------
// Input replay log with a checksummed binary container.
// Layout (little endian):
//   "VXRP" | u16 version | u16 hz | u64 seed | u32 count |
//   count x { u32 tick | u32 len | len bytes } | u32 fnv1a(all previous bytes)
// ---------------------------------------------------------------------------
struct ReplayEntry {
	uint32_t tick = 0;
	std::vector<uint8_t> data;
};

class ReplayLog {
public:
	enum class Status {
		OK,
		TOO_SHORT,
		BAD_MAGIC,
		BAD_VERSION,
		BAD_CHECKSUM,
		CORRUPT,
	};

	static constexpr uint16_t VERSION = 1;
	static constexpr size_t MAX_ENTRY_BYTES = 65536;
	static constexpr size_t MAX_ENTRIES = 16u * 1024u * 1024u;

	uint64_t seed = 0;
	uint16_t physics_hz = 60;
	std::vector<ReplayEntry> entries;

private:
	size_t cursor = 0;

	static void put_u16(std::vector<uint8_t> &o, uint16_t v) {
		o.push_back(uint8_t(v & 0xFF));
		o.push_back(uint8_t(v >> 8));
	}
	static void put_u32(std::vector<uint8_t> &o, uint32_t v) {
		for (int i = 0; i < 4; i++) {
			o.push_back(uint8_t((v >> (8 * i)) & 0xFF));
		}
	}
	static void put_u64(std::vector<uint8_t> &o, uint64_t v) {
		for (int i = 0; i < 8; i++) {
			o.push_back(uint8_t((v >> (8 * i)) & 0xFF));
		}
	}
	static uint16_t get_u16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
	static uint32_t get_u32(const uint8_t *p) {
		return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
	}
	static uint64_t get_u64(const uint8_t *p) { return uint64_t(get_u32(p)) | (uint64_t(get_u32(p + 4)) << 32); }

public:
	static uint32_t fnv1a(const uint8_t *p_data, size_t p_len) {
		uint32_t h = 2166136261u;
		for (size_t i = 0; i < p_len; i++) {
			h ^= p_data[i];
			h *= 16777619u;
		}
		return h;
	}

	void clear() {
		entries.clear();
		cursor = 0;
	}

	uint32_t last_tick() const { return entries.empty() ? 0 : entries.back().tick; }

	// Ticks must be non-decreasing. Returns false (and stores nothing) otherwise.
	bool append(uint32_t p_tick, const uint8_t *p_data, size_t p_len) {
		if (p_len > MAX_ENTRY_BYTES || entries.size() >= MAX_ENTRIES) {
			return false;
		}
		if (!entries.empty() && p_tick < entries.back().tick) {
			return false;
		}
		ReplayEntry e;
		e.tick = p_tick;
		if (p_len > 0) {
			e.data.assign(p_data, p_data + p_len);
		}
		entries.push_back(std::move(e));
		return true;
	}

	// Playback ------------------------------------------------------------
	void rewind() { cursor = 0; }
	size_t position() const { return cursor; }
	bool finished() const { return cursor >= entries.size(); }

	// Moves the cursor past every entry whose tick <= p_tick and returns the
	// indices of those entries in order.
	void collect_due(uint32_t p_tick, std::vector<size_t> &r_indices) {
		r_indices.clear();
		while (cursor < entries.size() && entries[cursor].tick <= p_tick) {
			r_indices.push_back(cursor);
			cursor++;
		}
	}

	std::vector<uint8_t> serialize() const {
		std::vector<uint8_t> o;
		o.push_back('V');
		o.push_back('X');
		o.push_back('R');
		o.push_back('P');
		put_u16(o, VERSION);
		put_u16(o, physics_hz);
		put_u64(o, seed);
		put_u32(o, uint32_t(entries.size()));
		for (const ReplayEntry &e : entries) {
			put_u32(o, e.tick);
			put_u32(o, uint32_t(e.data.size()));
			o.insert(o.end(), e.data.begin(), e.data.end());
		}
		put_u32(o, fnv1a(o.data(), o.size()));
		return o;
	}

	static Status parse(const uint8_t *p_data, size_t p_len, ReplayLog &r_out) {
		r_out.clear();
		const size_t header = 20;
		if (p_data == nullptr || p_len < header + 4) {
			return Status::TOO_SHORT;
		}
		if (std::memcmp(p_data, "VXRP", 4) != 0) {
			return Status::BAD_MAGIC;
		}
		if (get_u16(p_data + 4) != VERSION) {
			return Status::BAD_VERSION;
		}
		if (get_u32(p_data + p_len - 4) != fnv1a(p_data, p_len - 4)) {
			return Status::BAD_CHECKSUM;
		}
		ReplayLog log;
		log.physics_hz = get_u16(p_data + 6);
		log.seed = get_u64(p_data + 8);
		uint32_t count = get_u32(p_data + 16);
		size_t pos = header;
		size_t end = p_len - 4;
		if (count > MAX_ENTRIES || size_t(count) > (end - pos) / 8) {
			return Status::CORRUPT;
		}
		log.entries.reserve(count);
		uint32_t prev_tick = 0;
		for (uint32_t i = 0; i < count; i++) {
			if (end - pos < 8) {
				return Status::CORRUPT;
			}
			uint32_t tick = get_u32(p_data + pos);
			uint32_t len = get_u32(p_data + pos + 4);
			pos += 8;
			if (len > MAX_ENTRY_BYTES || len > end - pos || tick < prev_tick) {
				return Status::CORRUPT;
			}
			log.append(tick, p_data + pos, len);
			pos += len;
			prev_tick = tick;
		}
		if (pos != end) {
			return Status::CORRUPT;
		}
		r_out = std::move(log);
		return Status::OK;
	}
};

// ---------------------------------------------------------------------------
// Time-travel scrubbing index math.
// ---------------------------------------------------------------------------

// p_current < 0 means "live" (treated as the newest snapshot). Returns the new
// index clamped to [0, p_count - 1], or -1 if there are no snapshots.
inline int scrub_step(int p_current, int p_delta, size_t p_count) {
	if (p_count == 0) {
		return -1;
	}
	long long last = (long long)p_count - 1;
	long long base = p_current < 0 ? last : p_current;
	long long next = base + (long long)p_delta;
	if (next < 0) {
		next = 0;
	}
	if (next > last) {
		next = last;
	}
	return int(next);
}

} // namespace vxdbg
