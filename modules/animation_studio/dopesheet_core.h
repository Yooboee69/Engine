/**************************************************************************/
/*  dopesheet_core.h                                                      */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent rules of the Animation Studio dope sheet: frame snapping, time <-> pixel
// mapping, ruler tick choice, box selection, and the *plans* for moving, scaling and pasting keys.
// A plan says which keys go where and which other keys get overwritten; the editor then applies it
// to the real Animation as one undoable action. Keys are identified by (track, time) because key
// indices shift whenever a key is inserted or removed.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace DopesheetCore {

static const double TIME_EPS = 1e-6;

struct KeyRef {
	int track = 0;
	double time = 0.0;
};

inline bool same_key(const KeyRef &p_a, const KeyRef &p_b) {
	return p_a.track == p_b.track && std::fabs(p_a.time - p_b.time) <= TIME_EPS;
}

// ---------------------------------------------------------------------------------------------
// Frames and timecode
// ---------------------------------------------------------------------------------------------

// Snaps to the nearest frame. fps <= 0 means "no snapping".
inline double snap_to_frame(double p_time, double p_fps) {
	if (p_fps <= 0.0) {
		return p_time;
	}
	return std::floor(p_time * p_fps + 0.5) / p_fps;
}

inline int time_to_frame(double p_time, double p_fps) {
	return p_fps > 0.0 ? (int)std::floor(p_time * p_fps + 0.5) : 0;
}

inline double frame_to_time(int p_frame, double p_fps) {
	return p_fps > 0.0 ? p_frame / p_fps : 0.0;
}

// "M:SS:FF" (minutes : seconds : frame). Negative times clamp to 0.
inline std::string format_timecode(double p_time, double p_fps) {
	if (p_time < 0.0) {
		p_time = 0.0;
	}
	const double fps = p_fps > 0.0 ? p_fps : 30.0;
	const long total_frames = (long)std::floor(p_time * fps + 0.5);
	const long ifps = std::max(1L, (long)std::floor(fps + 0.5));
	const long frames = total_frames % ifps;
	const long total_seconds = total_frames / ifps;
	char buf[48];
	std::snprintf(buf, sizeof(buf), "%ld:%02ld:%02ld", total_seconds / 60, total_seconds % 60, frames);
	return std::string(buf);
}

// ---------------------------------------------------------------------------------------------
// View mapping (the timeline's zoom and scroll)
// ---------------------------------------------------------------------------------------------

struct ViewMap {
	double scroll = 0.0; // seconds at x = origin_x
	double pps = 100.0; // pixels per second
	double origin_x = 0.0; // x where the lanes start (after the track-name header)

	double time_to_x(double p_time) const { return origin_x + (p_time - scroll) * pps; }
	double x_to_time(double p_x) const { return pps > 0.0 ? scroll + (p_x - origin_x) / pps : scroll; }
};

// Smallest "nice" tick step in seconds whose spacing is at least p_min_px on screen.
inline double choose_tick_step(double p_pps, double p_min_px = 70.0) {
	static const double steps[] = { 0.01, 0.02, 0.05, 0.1, 0.2, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 };
	for (double s : steps) {
		if (s * p_pps >= p_min_px) {
			return s;
		}
	}
	return 600.0;
}

// Pixels-per-second that makes p_length seconds fill p_width pixels (with a margin on both sides).
inline double fit_zoom(double p_length, double p_width, double p_margin = 16.0) {
	const double usable = p_width - 2.0 * p_margin;
	if (p_length <= 0.0 || usable <= 8.0) {
		return 100.0;
	}
	return std::min(std::max(usable / p_length, 4.0), 4000.0);
}

// ---------------------------------------------------------------------------------------------
// Easing (mirrors Math::ease so the curve preview matches what the Animation will do)
// ---------------------------------------------------------------------------------------------

inline double ease_value(double p_x, double p_c) {
	if (p_x < 0.0) {
		p_x = 0.0;
	} else if (p_x > 1.0) {
		p_x = 1.0;
	}
	if (p_c > 0.0) {
		if (p_c < 1.0) {
			return 1.0 - std::pow(1.0 - p_x, 1.0 / p_c);
		}
		return std::pow(p_x, p_c);
	} else if (p_c < 0.0) {
		if (p_x < 0.5) {
			return std::pow(p_x * 2.0, -p_c) * 0.5;
		}
		return (1.0 - std::pow(1.0 - (p_x - 0.5) * 2.0, -p_c)) * 0.5 + 0.5;
	}
	return 0.0;
}

enum EasePreset {
	EASE_LINEAR,
	EASE_IN,
	EASE_OUT,
	EASE_IN_OUT,
	EASE_OUT_IN,
	EASE_CUSTOM,
};

// The key "transition" value Godot's Animation uses for each preset.
inline double preset_transition(EasePreset p_preset) {
	switch (p_preset) {
		case EASE_IN:
			return 2.0;
		case EASE_OUT:
			return 0.5;
		case EASE_IN_OUT:
			return -2.0;
		case EASE_OUT_IN:
			return -0.5;
		default:
			return 1.0;
	}
}

inline EasePreset preset_from_transition(double p_transition) {
	static const EasePreset all[] = { EASE_LINEAR, EASE_IN, EASE_OUT, EASE_IN_OUT, EASE_OUT_IN };
	for (EasePreset p : all) {
		if (std::fabs(preset_transition(p) - p_transition) < 1e-4) {
			return p;
		}
	}
	return EASE_CUSTOM;
}

// ---------------------------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------------------------

// Indices (into p_keys) of keys inside the inclusive time and track ranges. Corner order is free.
inline std::vector<size_t> box_select(const std::vector<KeyRef> &p_keys, double p_t0, double p_t1, int p_track0, int p_track1) {
	const double ta = std::min(p_t0, p_t1) - TIME_EPS, tb = std::max(p_t0, p_t1) + TIME_EPS;
	const int ka = std::min(p_track0, p_track1), kb = std::max(p_track0, p_track1);
	std::vector<size_t> out;
	for (size_t i = 0; i < p_keys.size(); i++) {
		if (p_keys[i].time >= ta && p_keys[i].time <= tb && p_keys[i].track >= ka && p_keys[i].track <= kb) {
			out.push_back(i);
		}
	}
	return out;
}

// ---------------------------------------------------------------------------------------------
// Plans
// ---------------------------------------------------------------------------------------------

struct KeyMove {
	KeyRef from;
	KeyRef to;
};

struct EditPlan {
	std::vector<KeyMove> moves; // selected keys and where they end up
	std::vector<KeyRef> overwritten; // other keys that sit at a destination and get replaced
	std::vector<KeyRef> dropped; // selected keys that collide with each other (scale only) and are lost
	double applied_delta = 0.0; // for plan_move: the shift that was actually applied (after clamp + snap)
};

namespace Detail {
inline bool contains(const std::vector<KeyRef> &p_list, const KeyRef &p_key) {
	for (const KeyRef &k : p_list) {
		if (same_key(k, p_key)) {
			return true;
		}
	}
	return false;
}

// Unselected keys sitting at the destinations of p_moves.
inline void find_overwritten(const std::vector<KeyRef> &p_all, const std::vector<KeyRef> &p_selected, EditPlan &r_plan) {
	for (const KeyMove &m : r_plan.moves) {
		for (const KeyRef &k : p_all) {
			if (contains(p_selected, k)) {
				continue;
			}
			if (k.track == m.to.track && std::fabs(k.time - m.to.time) <= TIME_EPS && !contains(r_plan.overwritten, k)) {
				r_plan.overwritten.push_back(k);
			}
		}
	}
}
} // namespace Detail

// Shifts every selected key by p_delta seconds (same track). The shift is clamped so no key leaves
// [p_min_time, p_max_time], then the earliest selected key is snapped to a frame (the others keep
// their spacing) when p_snap is on. No-op plans (nothing moves) come back with empty `moves`.
inline EditPlan plan_move(const std::vector<KeyRef> &p_all, const std::vector<KeyRef> &p_selected, double p_delta, double p_fps, bool p_snap,
		double p_min_time = 0.0, double p_max_time = std::numeric_limits<double>::infinity()) {
	EditPlan plan;
	if (p_selected.empty()) {
		return plan;
	}
	double first = p_selected[0].time, last = p_selected[0].time;
	for (const KeyRef &k : p_selected) {
		first = std::min(first, k.time);
		last = std::max(last, k.time);
	}
	double delta = p_delta;
	if (p_snap && p_fps > 0.0) {
		delta = snap_to_frame(first + delta, p_fps) - first;
	}
	// Clamp after snapping so the result always stays inside the range.
	if (first + delta < p_min_time) {
		delta = p_min_time - first;
	}
	// Keys that already sit past the limit may stay there (or move back in) but never go further out.
	const double max_allowed = std::max(p_max_time, last);
	if (last + delta > max_allowed) {
		delta = max_allowed - last;
		// Pulling back for the end limit must not push the start below the minimum.
		if (first + delta < p_min_time) {
			delta = p_min_time - first;
		}
	}
	plan.applied_delta = delta;
	if (std::fabs(delta) <= TIME_EPS) {
		return plan;
	}
	for (const KeyRef &k : p_selected) {
		KeyMove m;
		m.from = k;
		m.to.track = k.track;
		m.to.time = k.time + delta;
		plan.moves.push_back(m);
	}
	Detail::find_overwritten(p_all, p_selected, plan);
	return plan;
}

// Scales the selection in time around p_pivot. Keys are snapped to frames when p_snap is on; when two
// selected keys of one track land on the same frame the later one is dropped.
inline EditPlan plan_scale(const std::vector<KeyRef> &p_all, const std::vector<KeyRef> &p_selected, double p_pivot, double p_factor, double p_fps, bool p_snap,
		double p_min_time = 0.0) {
	EditPlan plan;
	if (p_selected.empty() || p_factor <= 0.0 || std::fabs(p_factor - 1.0) <= 1e-9) {
		return plan;
	}
	std::vector<KeyRef> order = p_selected;
	std::sort(order.begin(), order.end(), [](const KeyRef &a, const KeyRef &b) {
		return a.track != b.track ? a.track < b.track : a.time < b.time;
	});
	std::vector<KeyRef> taken; // destinations already used by earlier keys
	for (const KeyRef &k : order) {
		double t = p_pivot + (k.time - p_pivot) * p_factor;
		if (p_snap && p_fps > 0.0) {
			t = snap_to_frame(t, p_fps);
		}
		t = std::max(t, p_min_time);
		KeyRef dest;
		dest.track = k.track;
		dest.time = t;
		if (Detail::contains(taken, dest)) {
			plan.dropped.push_back(k);
			continue;
		}
		taken.push_back(dest);
		KeyMove m;
		m.from = k;
		m.to = dest;
		plan.moves.push_back(m);
	}
	Detail::find_overwritten(p_all, p_selected, plan);
	return plan;
}

// One copied key: where it sits relative to the first copied track and to the earliest copied time.
struct ClipItem {
	int track_offset = 0;
	double time_offset = 0.0;
};

// Builds clipboard items from a selection (relative positions only; values stay with the editor).
inline std::vector<ClipItem> make_clipboard(const std::vector<KeyRef> &p_selected) {
	std::vector<ClipItem> out;
	if (p_selected.empty()) {
		return out;
	}
	int track0 = p_selected[0].track;
	double t0 = p_selected[0].time;
	for (const KeyRef &k : p_selected) {
		track0 = std::min(track0, k.track);
		t0 = std::min(t0, k.time);
	}
	for (const KeyRef &k : p_selected) {
		ClipItem c;
		c.track_offset = k.track - track0;
		c.time_offset = k.time - t0;
		out.push_back(c);
	}
	return out;
}

struct PastePlan {
	std::vector<KeyRef> destinations; // parallel to the clipboard; track < 0 means "does not fit, skipped"
	std::vector<KeyRef> overwritten;
};

// Pastes at p_time starting on p_track. Items whose track would be >= p_track_count are skipped.
inline PastePlan plan_paste(const std::vector<KeyRef> &p_all, const std::vector<ClipItem> &p_clip, int p_track, double p_time, int p_track_count, double p_fps, bool p_snap) {
	PastePlan plan;
	const double base = (p_snap && p_fps > 0.0) ? snap_to_frame(p_time, p_fps) : p_time;
	for (const ClipItem &c : p_clip) {
		KeyRef d;
		d.track = p_track + c.track_offset;
		d.time = std::max(0.0, base + c.time_offset);
		if (p_track < 0 || d.track < 0 || d.track >= p_track_count) {
			d.track = -1;
		} else {
			for (const KeyRef &k : p_all) {
				if (same_key(k, d) && !Detail::contains(plan.overwritten, k)) {
					plan.overwritten.push_back(k);
				}
			}
		}
		plan.destinations.push_back(d);
	}
	return plan;
}

} // namespace DopesheetCore
