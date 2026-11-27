/**************************************************************************/
/*  test_debug_core.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone tests for debug_core.h.
// Build: g++ -std=c++17 -fsanitize=address,undefined -I.. test_debug_core.cpp -o test_debug_core

#include "../debug_core.h"

#include <cstdio>
#include <cstdlib>

using namespace vxdbg;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                         \
	do {                                                                    \
		checks++;                                                           \
		if (!(cond)) {                                                      \
			failures++;                                                     \
			std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
		}                                                                   \
	} while (0)

#define NEAR(a, b, eps) CHECK(std::fabs((a) - (b)) <= (eps))

static void test_ring() {
	Ring<int> r(4);
	CHECK(r.empty() && r.capacity() == 4);
	for (int i = 1; i <= 3; i++) {
		r.push(i);
	}
	CHECK(r.size() == 3 && r.at(0) == 1 && r.at(2) == 3);
	for (int i = 4; i <= 6; i++) {
		r.push(i);
	}
	// Capacity 4 holds 3,4,5,6 now.
	CHECK(r.size() == 4 && r.at(0) == 3 && r.at(3) == 6);

	r.set_capacity(2); // keeps newest two
	CHECK(r.size() == 2 && r.at(0) == 5 && r.at(1) == 6);
	r.push(7);
	CHECK(r.at(0) == 6 && r.at(1) == 7);
	r.set_capacity(5);
	CHECK(r.size() == 2 && r.at(0) == 6 && r.at(1) == 7);
	r.push(8);
	r.push(9);
	CHECK(r.size() == 4 && r.at(0) == 6 && r.at(3) == 9);

	r.truncate_after(1); // keep 6,7
	CHECK(r.size() == 2 && r.at(1) == 7);
	r.push(100);
	CHECK(r.size() == 3 && r.at(2) == 100);
	r.truncate_after(99); // no-op
	CHECK(r.size() == 3);
	r.clear();
	CHECK(r.empty());
	r.truncate_after(0); // no-op on empty
	CHECK(r.empty());

	// Wrap-around truncate.
	Ring<int> w(3);
	for (int i = 0; i < 7; i++) {
		w.push(i); // ends holding 4,5,6 with head wrapped
	}
	w.truncate_after(0);
	CHECK(w.size() == 1 && w.at(0) == 4);
	w.push(42);
	CHECK(w.size() == 2 && w.at(1) == 42);

	Ring<int> z(0); // capacity clamps to 1
	CHECK(z.capacity() == 1);
	z.push(1);
	z.push(2);
	CHECK(z.size() == 1 && z.at(0) == 2);
}

static void test_frame_stats() {
	FrameStats s(100);
	CHECK(s.average() == 0.0 && s.min() == 0.0 && s.max() == 0.0 && s.fps_average() == 0.0);
	CHECK(s.percentile(99) == 0.0);

	for (int i = 1; i <= 100; i++) {
		s.push(i * 0.001); // 1ms..100ms
	}
	CHECK(s.size() == 100 && s.total() == 100);
	NEAR(s.min(), 0.001, 1e-12);
	NEAR(s.max(), 0.100, 1e-12);
	NEAR(s.average(), 0.0505, 1e-12);
	NEAR(s.percentile(50), 0.050, 1e-12); // nearest rank: ceil(0.5*100)=50th
	NEAR(s.percentile(99), 0.099, 1e-12);
	NEAR(s.percentile(100), 0.100, 1e-12);
	NEAR(s.percentile(0), 0.001, 1e-12);
	NEAR(s.percentile(-5), 0.001, 1e-12); // clamped
	NEAR(s.percentile(500), 0.100, 1e-12);
	NEAR(s.fps_1percent_low(), 1.0 / 0.099, 1e-9);
	CHECK(s.count_slower_than(0.0905) == 10);
	// stddev of uniform 1..100 ms = sqrt((100^2-1)/12) ms
	NEAR(s.jitter(), std::sqrt((100.0 * 100.0 - 1.0) / 12.0) * 0.001, 1e-9);

	// Window slides: pushing 100 more evicts the first set.
	for (int i = 0; i < 100; i++) {
		s.push(0.016);
	}
	CHECK(s.size() == 100 && s.total() == 200);
	NEAR(s.average(), 0.016, 1e-12);
	NEAR(s.jitter(), 0.0, 1e-12);
	NEAR(s.fps_average(), 62.5, 1e-9);

	// Nearest-rank with a non-integral rank: 7 samples, p50 -> ceil(3.5) = 4th.
	FrameStats odd(10);
	for (double v : { 0.007, 0.001, 0.005, 0.003, 0.002, 0.006, 0.004 }) {
		odd.push(v);
	}
	NEAR(odd.percentile(50), 0.004, 1e-12);
	NEAR(odd.percentile(99), 0.007, 1e-12);
	NEAR(odd.percentile(15), 0.002, 1e-12); // ceil(1.05) = 2nd

	// Invalid samples are ignored.
	size_t before = s.total();
	CHECK(!s.push(-1.0));
	CHECK(!s.push(std::nan("")));
	CHECK(!s.push(INFINITY));
	CHECK(s.total() == before);

	std::vector<double> chrono;
	s.copy_chronological(chrono);
	CHECK(chrono.size() == 100);

	s.set_window(10);
	CHECK(s.size() == 10 && s.window() == 10);
	s.clear();
	CHECK(s.size() == 0 && s.total() == 0);
}

static void test_spikes() {
	FrameStats s(120);
	// No spike verdict before warm-up.
	for (int i = 0; i < 29; i++) {
		CHECK(!s.push(0.016));
	}
	CHECK(!s.push(0.5)); // 30th sample: window was only 29 strong when evaluated
	for (int i = 0; i < 60; i++) {
		s.push(0.016);
	}
	CHECK(s.push(0.060)); // 3.75x the median and above 20ms
	CHECK(!s.push(0.030)); // 1.9x median: not a spike
	CHECK(!s.push(0.016));

	// The absolute floor stops fast games flagging tiny hiccups.
	FrameStats fast(120);
	for (int i = 0; i < 60; i++) {
		fast.push(0.002);
	}
	CHECK(!fast.push(0.010)); // 5x median but only 10ms
	fast.set_spike_rule(2.0, 0.005);
	CHECK(fast.push(0.010));
	fast.set_spike_rule(0.1, -1.0); // multiplier clamps to 1
	CHECK(!fast.push(0.001));
}

static void test_graph_helpers() {
	NEAR(graph_ceiling_ms(0.0), 8.34, 1e-9);
	NEAR(graph_ceiling_ms(-3.0), 8.34, 1e-9);
	NEAR(graph_ceiling_ms(std::nan("")), 8.34, 1e-9);
	NEAR(graph_ceiling_ms(8.34), 8.34, 1e-9);
	NEAR(graph_ceiling_ms(8.35), 16.67, 1e-9);
	NEAR(graph_ceiling_ms(16.0), 16.67, 1e-9);
	NEAR(graph_ceiling_ms(34.0), 50.0, 1e-9);
	NEAR(graph_ceiling_ms(999.0), 1000.0, 1e-9);
	NEAR(graph_ceiling_ms(1001.0), 2000.0, 1e-9);
	NEAR(graph_ceiling_ms(5500.0), 6000.0, 1e-9);

	std::vector<double> in, out;
	for (int i = 0; i < 10; i++) {
		in.push_back(i);
	}
	downsample_max(in, 20, out);
	CHECK(out == in);
	downsample_max(in, 5, out);
	CHECK(out.size() == 5 && out[0] == 1 && out[1] == 3 && out[4] == 9);
	downsample_max(in, 0, out);
	CHECK(out.empty());
	downsample_max({}, 5, out);
	CHECK(out.empty());

	// A lone spike survives heavy downsampling.
	std::vector<double> big(1000, 1.0);
	big[517] = 99.0;
	downsample_max(big, 7, out);
	CHECK(out.size() == 7);
	double mx = 0;
	for (double v : out) {
		mx = std::max(mx, v);
	}
	CHECK(mx == 99.0);

	// Non-divisible sizes still cover every sample exactly once.
	std::vector<double> odd;
	for (int i = 0; i < 13; i++) {
		odd.push_back(i);
	}
	downsample_max(odd, 4, out);
	CHECK(out.size() == 4 && out[3] == 12);
}

static void test_clock() {
	FixedStepClock c;
	c.set_step_seconds(0.1);
	NEAR(c.step_seconds(), 0.1, 1e-9);

	CHECK(c.advance(0.05) == 0);
	NEAR(c.alpha(), 0.5, 1e-9);
	CHECK(c.advance(0.05) == 1); // exactly 0.1 total, integer ns => no drift
	NEAR(c.alpha(), 0.0, 1e-9);
	CHECK(c.advance(0.25) == 2);
	NEAR(c.alpha(), 0.5, 1e-9);
	CHECK(c.tick_count() == 3);
	NEAR(c.simulated_seconds(), 0.3, 1e-9);

	// 1000 tiny frames add up with zero drift.
	FixedStepClock d;
	d.set_step_seconds(1.0 / 60.0);
	int total = 0;
	for (int i = 0; i < 6000; i++) {
		total += d.advance(1.0 / 600.0);
	}
	CHECK(total == 600 || total == 599); // 10s of real time at 60 Hz, +-1 for the final rounding
	CHECK(d.dropped_seconds() == 0.0);

	// Time scale.
	FixedStepClock s;
	s.set_step_seconds(0.1);
	s.set_time_scale(2.0);
	CHECK(s.advance(0.1) == 2);
	s.set_time_scale(0.5);
	CHECK(s.advance(0.1) == 0);
	CHECK(s.advance(0.1) == 1);
	s.set_time_scale(0.0);
	CHECK(s.advance(10.0) == 0);
	s.set_time_scale(1000.0); // clamps to 100
	NEAR(s.get_time_scale(), 100.0, 1e-12);
	s.set_time_scale(std::nan(""));
	NEAR(s.get_time_scale(), 100.0, 1e-12);
	s.set_time_scale(-4.0);
	NEAR(s.get_time_scale(), 0.0, 1e-12);

	// Spiral of death protection.
	FixedStepClock b;
	b.set_step_seconds(0.1);
	b.set_max_substeps(3);
	CHECK(b.advance(1.0) == 3);
	NEAR(b.dropped_seconds(), 0.7, 1e-9);
	NEAR(b.alpha(), 0.0, 1e-9);
	CHECK(b.advance(0.0) == 0);
	CHECK(b.advance(-1.0) == 0);
	CHECK(b.advance(std::nan("")) == 0);
	b.set_max_substeps(0);
	CHECK(b.get_max_substeps() == 1);

	// Pause and frame stepping.
	FixedStepClock p;
	p.set_step_seconds(0.1);
	p.request_step(5); // ignored when not paused
	p.set_paused(true);
	CHECK(p.advance(5.0) == 0);
	CHECK(p.tick_count() == 0);
	p.request_step(2);
	p.request_step(1);
	CHECK(p.advance(0.0) == 3);
	CHECK(p.advance(0.0) == 0);
	CHECK(p.tick_count() == 3);
	p.request_step(4);
	p.set_paused(false); // unpausing discards unused step requests
	CHECK(p.advance(0.0) == 0);
	p.set_paused(true);
	p.request_step(1000000);
	CHECK(p.advance(0.0) == 10000);

	p.reset();
	CHECK(p.tick_count() == 0);

	FixedStepClock t;
	t.set_step_seconds(0.0); // clamps to 0.1 ms
	NEAR(t.step_seconds(), 0.0001, 1e-12);
	t.set_step_seconds(std::nan("")); // ignored
	NEAR(t.step_seconds(), 0.0001, 1e-12);
}

static std::vector<uint8_t> bytes(std::initializer_list<int> v) {
	std::vector<uint8_t> o;
	for (int x : v) {
		o.push_back(uint8_t(x));
	}
	return o;
}

static void test_replay_roundtrip() {
	ReplayLog log;
	log.seed = 0x1122334455667788ull;
	log.physics_hz = 120;
	std::vector<uint8_t> a = bytes({ 1, 2, 3 });
	std::vector<uint8_t> b = bytes({});
	std::vector<uint8_t> c = bytes({ 9, 8, 7, 6, 5 });
	CHECK(log.append(0, a.data(), a.size()));
	CHECK(log.append(5, nullptr, 0));
	CHECK(log.append(5, c.data(), c.size())); // same tick is fine
	CHECK(!log.append(4, a.data(), a.size())); // going backwards is not
	CHECK(log.entries.size() == 3 && log.last_tick() == 5);
	std::vector<uint8_t> huge(ReplayLog::MAX_ENTRY_BYTES + 1, 0);
	CHECK(!log.append(10, huge.data(), huge.size()));

	std::vector<uint8_t> blob = log.serialize();
	CHECK(blob.size() == 20 + (8 + 3) + (8 + 0) + (8 + 5) + 4);
	CHECK(blob[0] == 'V' && blob[1] == 'X' && blob[2] == 'R' && blob[3] == 'P');

	ReplayLog back;
	CHECK(ReplayLog::parse(blob.data(), blob.size(), back) == ReplayLog::Status::OK);
	CHECK(back.seed == log.seed && back.physics_hz == 120);
	CHECK(back.entries.size() == 3);
	CHECK(back.entries[0].tick == 0 && back.entries[0].data == a);
	CHECK(back.entries[1].tick == 5 && back.entries[1].data.empty());
	CHECK(back.entries[2].tick == 5 && back.entries[2].data == c);

	// Empty log round-trips too.
	ReplayLog empty;
	std::vector<uint8_t> eb = empty.serialize();
	ReplayLog eback;
	CHECK(ReplayLog::parse(eb.data(), eb.size(), eback) == ReplayLog::Status::OK);
	CHECK(eback.entries.empty());
}

static void test_replay_playback() {
	ReplayLog log;
	uint8_t x = 0;
	log.append(2, &x, 1);
	log.append(2, &x, 1);
	log.append(5, &x, 1);
	log.append(9, &x, 1);
	std::vector<size_t> due;
	log.collect_due(1, due);
	CHECK(due.empty() && !log.finished());
	log.collect_due(2, due);
	CHECK(due.size() == 2 && due[0] == 0 && due[1] == 1);
	log.collect_due(2, due);
	CHECK(due.empty());
	log.collect_due(100, due); // catches up on everything late
	CHECK(due.size() == 2 && due[0] == 2 && due[1] == 3 && log.finished());
	log.rewind();
	CHECK(log.position() == 0 && !log.finished());
	log.collect_due(5, due);
	CHECK(due.size() == 3);
}

static void test_replay_rejects_bad_data() {
	ReplayLog log;
	std::vector<uint8_t> p = bytes({ 4, 5, 6 });
	log.append(1, p.data(), p.size());
	log.append(7, p.data(), p.size());
	std::vector<uint8_t> good = log.serialize();
	ReplayLog out;

	CHECK(ReplayLog::parse(nullptr, 0, out) == ReplayLog::Status::TOO_SHORT);
	CHECK(ReplayLog::parse(good.data(), 10, out) == ReplayLog::Status::TOO_SHORT);

	std::vector<uint8_t> bad_magic = good;
	bad_magic[0] = 'Z';
	CHECK(ReplayLog::parse(bad_magic.data(), bad_magic.size(), out) == ReplayLog::Status::BAD_MAGIC);

	std::vector<uint8_t> bad_ver = good;
	bad_ver[4] = 99;
	CHECK(ReplayLog::parse(bad_ver.data(), bad_ver.size(), out) == ReplayLog::Status::BAD_VERSION);

	// Any flipped payload bit is caught by the checksum.
	for (size_t i = 6; i < good.size(); i++) {
		std::vector<uint8_t> t = good;
		t[i] ^= 0x01;
		CHECK(ReplayLog::parse(t.data(), t.size(), out) != ReplayLog::Status::OK);
	}

	// Truncation at every length fails cleanly.
	for (size_t n = 0; n < good.size(); n++) {
		CHECK(ReplayLog::parse(good.data(), n, out) != ReplayLog::Status::OK);
	}

	// A hostile file with a valid checksum but nonsense structure.
	auto reseal = [](std::vector<uint8_t> v) {
		uint32_t h = ReplayLog::fnv1a(v.data(), v.size() - 4);
		for (int i = 0; i < 4; i++) {
			v[v.size() - 4 + i] = uint8_t((h >> (8 * i)) & 0xFF);
		}
		return v;
	};
	std::vector<uint8_t> huge_count = good;
	huge_count[16] = 0xFF;
	huge_count[17] = 0xFF;
	huge_count[18] = 0xFF;
	huge_count[19] = 0x7F;
	huge_count = reseal(huge_count);
	CHECK(ReplayLog::parse(huge_count.data(), huge_count.size(), out) == ReplayLog::Status::CORRUPT);

	std::vector<uint8_t> big_len = good; // first entry length field at offset 24
	big_len[24] = 0xFF;
	big_len[25] = 0xFF;
	big_len[26] = 0xFF;
	big_len[27] = 0xFF;
	big_len = reseal(big_len);
	CHECK(ReplayLog::parse(big_len.data(), big_len.size(), out) == ReplayLog::Status::CORRUPT);

	std::vector<uint8_t> order = good; // second entry tick (offset 20+8+3+0) set below the first
	order[31] = 0;
	order[32] = 0;
	order[33] = 0;
	order[34] = 0;
	order = reseal(order);
	CHECK(ReplayLog::parse(order.data(), order.size(), out) == ReplayLog::Status::CORRUPT);

	std::vector<uint8_t> trailing = good; // extra byte before the checksum
	trailing.insert(trailing.end() - 4, 0xAB);
	trailing = reseal(trailing);
	CHECK(ReplayLog::parse(trailing.data(), trailing.size(), out) == ReplayLog::Status::CORRUPT);

	// A failed parse leaves the output empty, not half-filled.
	CHECK(out.entries.empty());
}

static void test_replay_fuzz() {
	ReplayLog log;
	log.seed = 7;
	std::srand(12345);
	for (int i = 0; i < 40; i++) {
		std::vector<uint8_t> d(size_t(std::rand() % 30));
		for (uint8_t &b : d) {
			b = uint8_t(std::rand());
		}
		log.append(uint32_t(i * 3), d.data(), d.size());
	}
	std::vector<uint8_t> good = log.serialize();
	int accepted = 0;
	for (int iter = 0; iter < 20000; iter++) {
		std::vector<uint8_t> t = good;
		int flips = 1 + std::rand() % 4;
		for (int f = 0; f < flips; f++) {
			t[size_t(std::rand()) % t.size()] = uint8_t(std::rand());
		}
		// Re-seal half of the time so the structural checks are exercised.
		if (iter & 1) {
			uint32_t h = ReplayLog::fnv1a(t.data(), t.size() - 4);
			for (int i = 0; i < 4; i++) {
				t[t.size() - 4 + i] = uint8_t((h >> (8 * i)) & 0xFF);
			}
		}
		ReplayLog out;
		if (ReplayLog::parse(t.data(), t.size(), out) == ReplayLog::Status::OK) {
			accepted++;
			// Anything accepted must be internally consistent.
			uint32_t prev = 0;
			for (const ReplayEntry &e : out.entries) {
				CHECK(e.tick >= prev);
				prev = e.tick;
			}
		}
	}
	// Re-sealed mutations that only touch entry data bytes remain valid logs.
	CHECK(accepted > 0);
}

static void test_scrub() {
	CHECK(scrub_step(-1, -1, 0) == -1);
	CHECK(scrub_step(3, 5, 0) == -1);
	CHECK(scrub_step(-1, -1, 10) == 8); // live = 9, back one
	CHECK(scrub_step(-1, 0, 10) == 9);
	CHECK(scrub_step(-1, 5, 10) == 9);
	CHECK(scrub_step(8, -100, 10) == 0);
	CHECK(scrub_step(0, -1, 10) == 0);
	CHECK(scrub_step(4, 3, 10) == 7);
	CHECK(scrub_step(4, 3, 5) == 4);
	CHECK(scrub_step(7, 0, 3) == 2); // stale index after truncation is clamped
	CHECK(scrub_step(0, 2147483647, 10) == 9);
	CHECK(scrub_step(5, -2147483647 - 1, 10) == 0);
}

int main() {
	test_ring();
	test_frame_stats();
	test_spikes();
	test_graph_helpers();
	test_clock();
	test_replay_roundtrip();
	test_replay_playback();
	test_replay_rejects_bad_data();
	test_replay_fuzz();
	test_scrub();
	std::printf("%d checks, %d failures\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
