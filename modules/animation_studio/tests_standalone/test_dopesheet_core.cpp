/**************************************************************************/
/*  test_dopesheet_core.cpp                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone test (no engine needed):
//   g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I.. test_dopesheet_core.cpp -o t && ./t

#include "dopesheet_core.h"

#include <cstdio>
#include <cstdlib>

using namespace DopesheetCore;

static int checks = 0, failures = 0;

#define CHECK(cond)                                                                    \
	do {                                                                               \
		checks++;                                                                      \
		if (!(cond)) {                                                                 \
			failures++;                                                                \
			std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
		}                                                                              \
	} while (0)

#define NEAR(a, b) CHECK(std::fabs((a) - (b)) < 1e-9)

static KeyRef K(int t, double time) {
	KeyRef k;
	k.track = t;
	k.time = time;
	return k;
}

static void test_frames() {
	NEAR(snap_to_frame(0.52, 30), 16.0 / 30.0);
	NEAR(snap_to_frame(0.01, 30), 0.0);
	NEAR(snap_to_frame(0.017, 30), 1.0 / 30.0);
	NEAR(snap_to_frame(0.123, 0), 0.123); // fps 0 = no snapping
	NEAR(snap_to_frame(-0.02, 30), -1.0 / 30.0);
	CHECK(time_to_frame(1.0, 24) == 24);
	CHECK(time_to_frame(0.5, 0) == 0);
	NEAR(frame_to_time(12, 24), 0.5);
	for (int f = 0; f < 200; f++) {
		CHECK(time_to_frame(frame_to_time(f, 30), 30) == f);
	}
	CHECK(format_timecode(0, 30) == "0:00:00");
	CHECK(format_timecode(65.5, 30) == "1:05:15");
	CHECK(format_timecode(59.99, 30) == "1:00:00");
	CHECK(format_timecode(-3, 30) == "0:00:00");
	CHECK(format_timecode(1.0, 0) == "0:01:00"); // fps 0 falls back to 30
	CHECK(format_timecode(2.5, 24) == "0:02:12");
}

static void test_view() {
	ViewMap v;
	v.scroll = 2.0;
	v.pps = 50.0;
	v.origin_x = 100.0;
	NEAR(v.time_to_x(2.0), 100.0);
	NEAR(v.time_to_x(4.0), 200.0);
	NEAR(v.x_to_time(200.0), 4.0);
	for (double t = -1.0; t < 10.0; t += 0.37) {
		NEAR(v.x_to_time(v.time_to_x(t)), t);
	}
	NEAR(choose_tick_step(1000), 0.1);
	NEAR(choose_tick_step(10), 10.0);
	NEAR(choose_tick_step(100), 1.0);
	NEAR(choose_tick_step(0.001), 600.0);
	NEAR(choose_tick_step(70), 1.0); // exactly the minimum spacing is allowed
	NEAR(choose_tick_step(69.9), 2.0); // just under it is not
	NEAR(fit_zoom(10, 1032, 16), 100.0);
	NEAR(fit_zoom(0, 1000), 100.0);
	NEAR(fit_zoom(0.0001, 1000), 4000.0); // clamped
	NEAR(fit_zoom(1e9, 1000), 4.0); // clamped
	NEAR(fit_zoom(5, 20, 16), 100.0); // no usable width
}

static void test_ease() {
	for (double x = 0.0; x <= 1.0; x += 0.05) {
		NEAR(ease_value(x, 1.0), x);
	}
	NEAR(ease_value(0.5, 2.0), 0.25);
	NEAR(ease_value(0.5, 0.5), 0.75);
	NEAR(ease_value(0.25, -2.0), 0.125);
	NEAR(ease_value(0.75, -2.0), 0.875);
	NEAR(ease_value(0.4, 0.0), 0.0);
	NEAR(ease_value(-3.0, 2.0), 0.0); // clamps the input
	NEAR(ease_value(7.0, 2.0), 1.0);
	const EasePreset all[] = { EASE_LINEAR, EASE_IN, EASE_OUT, EASE_IN_OUT, EASE_OUT_IN };
	for (EasePreset p : all) {
		const double c = preset_transition(p);
		CHECK(preset_from_transition(c) == p);
		NEAR(ease_value(0.0, c), 0.0);
		NEAR(ease_value(1.0, c), 1.0);
		double prev = -1.0;
		for (int i = 0; i <= 100; i++) {
			const double y = ease_value(i / 100.0, c);
			CHECK(y >= prev - 1e-12); // monotonic
			prev = y;
		}
	}
	// In-out presets are point-symmetric around (0.5, 0.5).
	for (double x = 0.0; x <= 1.0; x += 0.1) {
		NEAR(ease_value(x, -2.0) + ease_value(1.0 - x, -2.0), 1.0);
	}
	CHECK(preset_from_transition(1.3) == EASE_CUSTOM);
	CHECK(ease_value(0.3, 2.0) < 0.3); // ease in starts slow
	CHECK(ease_value(0.3, 0.5) > 0.3); // ease out starts fast
}

static void test_box_select() {
	std::vector<KeyRef> keys = { K(0, 0.0), K(0, 1.0), K(1, 1.0), K(2, 2.0), K(3, 5.0) };
	std::vector<size_t> r = box_select(keys, 0.5, 2.0, 0, 1);
	CHECK(r.size() == 2 && r[0] == 1 && r[1] == 2);
	r = box_select(keys, 2.0, 0.5, 1, 0); // corners swapped
	CHECK(r.size() == 2);
	r = box_select(keys, 0.0, 10.0, 0, 3);
	CHECK(r.size() == 5);
	r = box_select(keys, 1.0, 1.0, 0, 0); // a zero-size box still catches an exact hit
	CHECK(r.size() == 1 && r[0] == 1);
	r = box_select(keys, 3.0, 4.0, 0, 3);
	CHECK(r.empty());
	CHECK(box_select(std::vector<KeyRef>(), 0, 1, 0, 1).empty());
}

static void test_move() {
	std::vector<KeyRef> all = { K(0, 1.0), K(0, 2.0), K(1, 1.0), K(0, 3.0) };
	std::vector<KeyRef> sel = { K(0, 1.0), K(1, 1.0) };

	EditPlan p = plan_move(all, sel, 0.5, 30, true);
	CHECK(p.moves.size() == 2);
	NEAR(p.applied_delta, 0.5);
	NEAR(p.moves[0].to.time, 1.5);
	CHECK(p.moves[0].to.track == 0 && p.moves[1].to.track == 1); // tracks never change
	CHECK(p.overwritten.empty());

	// Snapping moves the earliest key onto a frame: 1.0 + 0.04 = 1.04 -> frame 31 = 1.0333.
	p = plan_move(all, sel, 0.04, 30, true);
	NEAR(p.moves[0].to.time, 31.0 / 30.0);
	NEAR(p.moves[1].to.time, 31.0 / 30.0);
	p = plan_move(all, sel, 0.04, 30, false);
	NEAR(p.moves[0].to.time, 1.04);

	// Landing on an unselected key overwrites it.
	p = plan_move(all, sel, 1.0, 30, true);
	CHECK(p.overwritten.size() == 1);
	CHECK(p.overwritten[0].track == 0 && std::fabs(p.overwritten[0].time - 2.0) < 1e-9);

	// A selected neighbour is not "overwritten" when the group moves together.
	std::vector<KeyRef> sel2 = { K(0, 1.0), K(0, 2.0) };
	p = plan_move(all, sel2, 1.0, 30, true);
	CHECK(p.overwritten.size() == 1); // only the key at 3.0
	CHECK(std::fabs(p.overwritten[0].time - 3.0) < 1e-9);

	// Clamp at the start: the whole group stops so the earliest key reaches 0.
	p = plan_move(all, sel, -5.0, 30, true);
	NEAR(p.applied_delta, -1.0);
	NEAR(p.moves[0].to.time, 0.0);

	// Clamp at the end.
	p = plan_move(all, sel2, 50.0, 30, true, 0.0, 10.0);
	NEAR(p.moves[1].to.time, 10.0);
	NEAR(p.moves[0].to.time, 9.0);

	// Group wider than the allowed range: never goes below the minimum.
	p = plan_move(all, sel2, 50.0, 30, true, 0.0, 1.5);
	CHECK(p.moves.empty() || p.moves[0].to.time >= 0.0);

	// A key already past the end stays put when pushed further out, but can come back in.
	std::vector<KeyRef> far = { K(0, 3.0) };
	p = plan_move(far, far, 1.0, 30, true, 0.0, 2.0);
	CHECK(p.moves.empty());
	p = plan_move(far, far, -1.0, 30, true, 0.0, 2.0);
	CHECK(p.moves.size() == 1);
	NEAR(p.moves[0].to.time, 2.0);

	// Nothing to do.
	CHECK(plan_move(all, sel, 0.0, 30, true).moves.empty());
	CHECK(plan_move(all, sel, 1e-9, 0, false).moves.empty());
	CHECK(plan_move(all, std::vector<KeyRef>(), 1.0, 30, true).moves.empty());
}

static void test_scale() {
	std::vector<KeyRef> all = { K(0, 1.0), K(0, 2.0), K(0, 4.0), K(1, 2.0) };
	std::vector<KeyRef> sel = { K(0, 1.0), K(0, 2.0) };

	EditPlan p = plan_scale(all, sel, 0.0, 2.0, 30, true);
	CHECK(p.moves.size() == 2);
	NEAR(p.moves[0].to.time, 2.0);
	NEAR(p.moves[1].to.time, 4.0);
	CHECK(p.overwritten.size() == 1 && std::fabs(p.overwritten[0].time - 4.0) < 1e-9); // key at 4.0 is replaced
	CHECK(p.dropped.empty());

	// Pivot at the first key keeps it still.
	p = plan_scale(all, sel, 1.0, 3.0, 30, false);
	NEAR(p.moves[0].to.time, 1.0);
	NEAR(p.moves[1].to.time, 4.0);

	// Squashing so hard that two keys land on one frame drops the later one.
	std::vector<KeyRef> close = { K(0, 1.0), K(0, 1.05) };
	p = plan_scale(close, close, 1.0, 0.1, 30, true);
	CHECK(p.moves.size() == 1);
	CHECK(p.dropped.size() == 1 && std::fabs(p.dropped[0].time - 1.05) < 1e-9);

	// Different tracks at the same time do not collide.
	std::vector<KeyRef> two = { K(0, 1.0), K(1, 1.0) };
	p = plan_scale(two, two, 0.0, 0.5, 30, true);
	CHECK(p.moves.size() == 2 && p.dropped.empty());

	// Never scales below the minimum time: both keys clamp to 0 on one track, so the first keeps the
	// slot and the later one is dropped (clamping happens before the collision check).
	p = plan_scale(all, sel, 10.0, 5.0, 30, false);
	CHECK(p.moves.size() == 1);
	CHECK(p.dropped.size() == 1);
	NEAR(p.moves[0].to.time, 0.0);
	NEAR(p.dropped[0].time, 2.0);

	CHECK(plan_scale(all, sel, 0.0, 1.0, 30, true).moves.empty()); // factor 1 = no-op
	CHECK(plan_scale(all, sel, 0.0, -2.0, 30, true).moves.empty()); // invalid factor
	CHECK(plan_scale(all, std::vector<KeyRef>(), 0.0, 2.0, 30, true).moves.empty());
}

static void test_clipboard_paste() {
	std::vector<KeyRef> sel = { K(2, 1.0), K(3, 1.5), K(2, 2.0) };
	std::vector<ClipItem> clip = make_clipboard(sel);
	CHECK(clip.size() == 3);
	CHECK(clip[0].track_offset == 0 && clip[1].track_offset == 1 && clip[2].track_offset == 0);
	NEAR(clip[0].time_offset, 0.0);
	NEAR(clip[1].time_offset, 0.5);
	NEAR(clip[2].time_offset, 1.0);
	CHECK(make_clipboard(std::vector<KeyRef>()).empty());

	std::vector<KeyRef> all = { K(0, 5.0), K(1, 5.5), K(1, 9.0) };
	PastePlan pp = plan_paste(all, clip, 0, 5.0, 4, 30, true);
	CHECK(pp.destinations.size() == 3);
	CHECK(pp.destinations[0].track == 0 && std::fabs(pp.destinations[0].time - 5.0) < 1e-9);
	CHECK(pp.destinations[1].track == 1 && std::fabs(pp.destinations[1].time - 5.5) < 1e-9);
	CHECK(pp.destinations[2].track == 0 && std::fabs(pp.destinations[2].time - 6.0) < 1e-9);
	CHECK(pp.overwritten.size() == 2); // 5.0 on track 0 and 5.5 on track 1

	// Items whose track does not exist are skipped, others still paste.
	pp = plan_paste(all, clip, 3, 1.0, 4, 30, true);
	CHECK(pp.destinations[0].track == 3);
	CHECK(pp.destinations[1].track == -1);
	CHECK(pp.destinations[2].track == 3);

	// Snap affects only the base time.
	pp = plan_paste(all, clip, 0, 5.01, 4, 30, true);
	NEAR(pp.destinations[0].time, 5.0); // 5.01 s is nearest to frame 150
	NEAR(pp.destinations[2].time, 6.0); // offsets are added to the snapped base
	pp = plan_paste(all, clip, 0, 5.02, 4, 30, true);
	NEAR(pp.destinations[0].time, 151.0 / 30.0); // 5.02 s is nearest to frame 151
	pp = plan_paste(all, clip, 0, 5.02, 4, 30, false);
	NEAR(pp.destinations[0].time, 5.02);

	// Invalid target track.
	pp = plan_paste(all, clip, -1, 1.0, 4, 30, true);
	CHECK(pp.destinations[0].track == -1 && pp.destinations[1].track == -1);
	// Round trip: copy a selection, paste it where it was, every key lands exactly on itself.
	pp = plan_paste(sel, clip, 2, 1.0, 5, 0, false);
	for (size_t i = 0; i < sel.size(); i++) {
		CHECK(same_key(pp.destinations[i], sel[i]));
	}
}

int main() {
	test_frames();
	test_view();
	test_ease();
	test_box_select();
	test_move();
	test_scale();
	test_clipboard_paste();
	std::printf("test_dopesheet_core: %d checks, %d failures\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
