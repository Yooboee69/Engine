/**************************************************************************/
/*  test_timeline_core.cpp                                                */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "../timeline_core.h"

#include <cassert>
#include <cstdio>

using namespace TimelineCore;

static bool near(double a, double b) {
	return std::fabs(a - b) < 1e-9;
}

static bool no_overlaps(const std::vector<Clip> &v) {
	for (size_t i = 0; i < v.size(); i++) {
		for (size_t j = i + 1; j < v.size(); j++) {
			if (v[i].track == v[j].track && v[i].start < v[j].end() - 1e-9 && v[j].start < v[i].end() - 1e-9) {
				return false;
			}
		}
	}
	return true;
}

int main() {
	std::vector<Clip> v = { { 0, 0.0, 2.0 }, { 0, 3.0, 2.0 }, { 1, 1.0, 1.0 } };
	assert(near(total_duration(v), 5.0));
	assert(total_duration({}) == 0.0);

	// Snapping.
	std::vector<double> pts = snap_points(v, 0, { 2.5 });
	assert(snap_time(2.9, pts, 0.2) == 3.0 && snap_time(2.6, pts, 0.2) == 2.5 && near(snap_time(2.75, pts, 0.1), 2.75));

	// Free-slot search.
	assert(near(find_free_start(v, -1, 0, 5.0, 1.0), 5.0)); // already free
	assert(near(find_free_start(v, -1, 0, 2.0, 1.0), 2.0)); // exactly fits in the gap [2,3]
	assert(near(find_free_start(v, -1, 0, 2.4, 1.0), 2.0)); // gap fits; nearest legal start is 2.0
	assert(near(find_free_start(v, -1, 0, 2.4, 1.5), 5.0)); // too big for the gap -> after last clip
	assert(near(find_free_start(v, -1, 0, -4.0, 0.5), 2.0)); // clamped to 0, occupied -> nearest free slot
	assert(near(find_free_start(v, 1, 0, 3.0, 2.0), 3.0)); // ignoring itself

	// Move: onto another track, with snapping, never overlapping.
	std::vector<Clip> m = v;
	move_clip(m, 2, 1.95, 0, snap_points(m, 2, {}), 0.1); // wants to land at 1.95 on track 0 (overlaps clip 0)
	assert(m[2].track == 0 && no_overlaps(m));
	m = v;
	const double s = move_clip(m, 2, 2.05, 1, snap_points(m, 2, {}), 0.1);
	assert(near(s, 2.0) && m[2].track == 1); // start snapped to the end of clip 0
	m = v;
	move_clip(m, 2, 3.95, 1, snap_points(m, 2, {}), 0.1);
	assert(near(m[2].end(), 5.0)); // END snapped to the end of clip 1
	m = v;
	move_clip(m, 0, -3.0, 0, {}, 0.0);
	assert(near(m[0].start, 0.0)); // never before zero

	// Trim start: limited by the neighbor and by the minimum duration.
	std::vector<Clip> t = v;
	double moved = trim_start(t, 1, 2.5, {}, 0.0);
	assert(near(moved, -0.5) && near(t[1].start, 2.5)); // pulled earlier is allowed down to the neighbor's end
	assert(near(t[1].end(), 5.0));
	t = v;
	trim_start(t, 1, 0.0, {}, 0.0);
	assert(near(t[1].start, 2.0) && near(t[1].end(), 5.0)); // stops at clip 0's end
	t = v;
	moved = trim_start(t, 1, 10.0, {}, 0.0);
	assert(near(t[1].duration, MIN_DURATION) && near(t[1].end(), 5.0) && moved > 1.9);

	// Trim end.
	t = v;
	trim_end(t, 0, 10.0, {}, 0.0);
	assert(near(t[0].end(), 3.0)); // blocked by the next clip
	trim_end(t, 0, -1.0, {}, 0.0);
	assert(near(t[0].duration, MIN_DURATION));
	t = v;
	trim_end(t, 1, 5.28, snap_points(t, 1, { 5.3 }), 0.05);
	assert(near(t[1].end(), 5.3)); // snapped to the extra point (playhead)

	// Split.
	t = v;
	assert(split_clip(t, 0, 0.01) == -1 && split_clip(t, 0, 1.999) == -1 && split_clip(t, 0, 2.0) == -1);
	const int n = split_clip(t, 0, 0.5);
	assert(n == 3 && near(t[0].duration, 0.5) && near(t[3].start, 0.5) && near(t[3].end(), 2.0) && t[3].track == 0);
	assert(near(total_duration(t), 5.0) && no_overlaps(t)); // total length unchanged

	// Duplicate.
	t = v;
	const int d1 = duplicate_clip(t, 0);
	assert(no_overlaps(t));
	assert(near(t[d1].duration, 2.0) && t[d1].track == 0 && t[d1].start >= 5.0 - 1e-9); // gap [2,3] is too small, goes to the end
	t = { { 0, 0.0, 1.0 } };
	assert(near(t[duplicate_clip(t, 0)].start, 1.0)); // directly after

	// Ripple delete closes the gap on the same track only.
	t = { { 0, 0.0, 2.0 }, { 0, 2.0, 1.0 }, { 0, 5.0, 1.0 }, { 1, 3.0, 1.0 } };
	ripple_delete(t, 1);
	assert(t.size() == 3 && near(t[1].start, 4.0) && near(t[2].start, 3.0) && near(t[0].start, 0.0)); // clip 2 moved 5 -> 4, other track untouched
	ripple_delete(t, 0);
	assert(near(t[0].start, 2.0) && near(t[1].start, 3.0)); // (clip that was at 4.0 moves by 2)

	// Randomized stress: operations never produce overlaps or negative/zero durations.
	unsigned seed = 12345;
	auto rnd = [&]() {
		seed = seed * 1664525u + 1013904223u;
		return (seed >> 8) / 16777216.0;
	};
	std::vector<Clip> r;
	for (int i = 0; i < 6; i++) {
		Clip c;
		c.track = i % 3;
		c.duration = 0.3 + rnd() * 2.0;
		c.start = find_free_start(r, -1, c.track, rnd() * 10, c.duration);
		r.push_back(c);
	}
	for (int step = 0; step < 4000; step++) {
		const int idx = (int)(rnd() * r.size());
		switch ((int)(rnd() * 5)) {
			case 0:
				move_clip(r, idx, rnd() * 15 - 1, (int)(rnd() * 3), snap_points(r, idx, { rnd() * 10 }), rnd() * 0.3);
				break;
			case 1:
				trim_start(r, idx, rnd() * 15, snap_points(r, idx, {}), rnd() * 0.3);
				break;
			case 2:
				trim_end(r, idx, rnd() * 15, snap_points(r, idx, {}), rnd() * 0.3);
				break;
			case 3:
				if (r.size() < 40) {
					split_clip(r, idx, r[idx].start + rnd() * r[idx].duration);
				}
				break;
			case 4:
				if (r.size() < 40) {
					duplicate_clip(r, idx);
				} else {
					ripple_delete(r, idx);
				}
				break;
		}
		assert(no_overlaps(r));
		for (const Clip &c : r) {
			assert(c.start >= -1e-9 && c.duration >= MIN_DURATION - 1e-9);
		}
	}
	printf("all timeline_core tests passed\n");
	return 0;
}
