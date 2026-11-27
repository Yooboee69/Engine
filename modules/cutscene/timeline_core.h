/**************************************************************************/
/*  timeline_core.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent timeline editing rules (the CapCut-style part): moving, trimming, splitting,
// duplicating and ripple-deleting clips on tracks, with snapping and no overlaps within a track.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace TimelineCore {

static const double MIN_DURATION = 0.05;

struct Clip {
	int track = 0;
	double start = 0.0;
	double duration = 1.0;
	double end() const { return start + duration; }
};

inline double total_duration(const std::vector<Clip> &p_clips) {
	double d = 0.0;
	for (const Clip &c : p_clips) {
		d = std::max(d, c.end());
	}
	return d;
}

// Times other edits can snap to: 0, every clip edge except those of p_exclude, plus p_extra.
inline std::vector<double> snap_points(const std::vector<Clip> &p_clips, int p_exclude, const std::vector<double> &p_extra) {
	std::vector<double> pts = { 0.0 };
	for (size_t i = 0; i < p_clips.size(); i++) {
		if ((int)i == p_exclude) {
			continue;
		}
		pts.push_back(p_clips[i].start);
		pts.push_back(p_clips[i].end());
	}
	pts.insert(pts.end(), p_extra.begin(), p_extra.end());
	return pts;
}

// Returns the closest point within p_threshold of p_time, or p_time itself.
inline double snap_time(double p_time, const std::vector<double> &p_points, double p_threshold) {
	double best = p_time, best_d = p_threshold;
	for (double p : p_points) {
		const double d = std::fabs(p - p_time);
		if (d <= best_d) {
			best_d = d;
			best = p;
		}
	}
	return best;
}

// Closest start time to p_desired where a clip of p_duration fits on p_track without overlapping
// any other clip (p_ignore is skipped). Always succeeds: worst case it goes after the last clip.
inline double find_free_start(const std::vector<Clip> &p_clips, int p_ignore, int p_track, double p_desired, double p_duration) {
	std::vector<Clip> on_track;
	for (size_t i = 0; i < p_clips.size(); i++) {
		if ((int)i != p_ignore && p_clips[i].track == p_track) {
			on_track.push_back(p_clips[i]);
		}
	}
	p_desired = std::max(0.0, p_desired);
	std::vector<double> candidates = { p_desired };
	for (const Clip &c : on_track) {
		candidates.push_back(c.end());
		candidates.push_back(c.start - p_duration);
	}
	double best = 0.0, best_d = 1e300;
	bool found = false;
	for (double cand : candidates) {
		if (cand < 0.0) {
			continue;
		}
		bool free = true;
		for (const Clip &c : on_track) {
			if (cand < c.end() - 1e-9 && cand + p_duration > c.start + 1e-9) {
				free = false;
				break;
			}
		}
		const double d = std::fabs(cand - p_desired);
		if (free && d < best_d) {
			best = cand;
			best_d = d;
			found = true;
		}
	}
	if (!found) {
		double last = 0.0;
		for (const Clip &c : on_track) {
			last = std::max(last, c.end());
		}
		best = last;
	}
	return best;
}

// Moves clip p_index to p_new_start on p_new_track. Snaps whichever edge (start or end) is closer to
// a snap point, then resolves overlaps. Returns the final start.
inline double move_clip(std::vector<Clip> &p_clips, int p_index, double p_new_start, int p_new_track, const std::vector<double> &p_points, double p_snap_threshold) {
	Clip &c = p_clips[p_index];
	double s = std::max(0.0, p_new_start);
	if (p_snap_threshold > 0.0) {
		const double s_start = snap_time(s, p_points, p_snap_threshold);
		const double s_end = snap_time(s + c.duration, p_points, p_snap_threshold) - c.duration;
		const bool start_hit = std::fabs(s_start - s) < 1e-12 ? false : true;
		const bool end_hit = std::fabs(s_end - s) < 1e-12 ? false : true;
		if (start_hit && (!end_hit || std::fabs(s_start - s) <= std::fabs(s_end - s))) {
			s = s_start;
		} else if (end_hit) {
			s = std::max(0.0, s_end);
		}
	}
	s = find_free_start(p_clips, p_index, std::max(0, p_new_track), s, c.duration);
	c.track = std::max(0, p_new_track);
	c.start = s;
	return s;
}

// Moves the start edge (the end stays). Limited by the previous clip on the track and the minimum
// duration. Returns how far the start moved (positive = trimmed from the front).
inline double trim_start(std::vector<Clip> &p_clips, int p_index, double p_new_start, const std::vector<double> &p_points, double p_snap_threshold) {
	Clip &c = p_clips[p_index];
	double lower = 0.0;
	for (size_t i = 0; i < p_clips.size(); i++) {
		if ((int)i != p_index && p_clips[i].track == c.track && p_clips[i].end() <= c.start + 1e-9) {
			lower = std::max(lower, p_clips[i].end());
		}
	}
	double s = p_snap_threshold > 0.0 ? snap_time(p_new_start, p_points, p_snap_threshold) : p_new_start;
	s = std::min(std::max(s, lower), c.end() - MIN_DURATION);
	const double moved = s - c.start;
	c.duration = c.end() - s;
	c.start = s;
	return moved;
}

// Moves the end edge (the start stays). Limited by the next clip on the track.
inline void trim_end(std::vector<Clip> &p_clips, int p_index, double p_new_end, const std::vector<double> &p_points, double p_snap_threshold) {
	Clip &c = p_clips[p_index];
	double upper = 1e300;
	for (size_t i = 0; i < p_clips.size(); i++) {
		if ((int)i != p_index && p_clips[i].track == c.track && p_clips[i].start >= c.end() - 1e-9) {
			upper = std::min(upper, p_clips[i].start);
		}
	}
	double e = p_snap_threshold > 0.0 ? snap_time(p_new_end, p_points, p_snap_threshold) : p_new_end;
	e = std::max(std::min(e, upper), c.start + MIN_DURATION);
	c.duration = e - c.start;
}

// Cuts clip p_index at p_time. On success the original keeps the first part and a new clip with the
// second part is appended; returns its index, or -1 if p_time is too close to an edge.
inline int split_clip(std::vector<Clip> &p_clips, int p_index, double p_time) {
	Clip c = p_clips[p_index];
	if (p_time < c.start + MIN_DURATION || p_time > c.end() - MIN_DURATION) {
		return -1;
	}
	p_clips[p_index].duration = p_time - c.start;
	Clip second = c;
	second.start = p_time;
	second.duration = c.end() - p_time;
	p_clips.push_back(second);
	return (int)p_clips.size() - 1;
}

// Appends a copy placed directly after the original (or the nearest free slot). Returns its index.
inline int duplicate_clip(std::vector<Clip> &p_clips, int p_index) {
	Clip copy = p_clips[p_index];
	copy.start = find_free_start(p_clips, -1, copy.track, copy.end(), copy.duration);
	p_clips.push_back(copy);
	return (int)p_clips.size() - 1;
}

// Removes the clip and pulls later clips on the same track back by its duration (closing the gap).
// Indices of the other clips shift down by one after p_index.
inline void ripple_delete(std::vector<Clip> &p_clips, int p_index) {
	const Clip gone = p_clips[p_index];
	p_clips.erase(p_clips.begin() + p_index);
	for (Clip &c : p_clips) {
		if (c.track == gone.track && c.start >= gone.end() - 1e-9) {
			c.start -= gone.duration;
		}
	}
}

} // namespace TimelineCore
