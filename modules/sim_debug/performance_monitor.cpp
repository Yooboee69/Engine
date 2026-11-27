/**************************************************************************/
/*  performance_monitor.cpp                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "performance_monitor.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "main/performance.h"

// Custom monitor ids shown in the editor's Debugger > Monitors tab.
// The part before the slash becomes the category.
struct MonitorDef {
	const char *id;
	Performance::MonitorType type;
};

static const MonitorDef MONITOR_DEFS[] = {
	{ "voxel_engine/frame_time_average", Performance::MONITOR_TYPE_TIME },
	{ "voxel_engine/frame_time_p99", Performance::MONITOR_TYPE_TIME },
	{ "voxel_engine/frame_time_max", Performance::MONITOR_TYPE_TIME },
	{ "voxel_engine/frame_time_jitter", Performance::MONITOR_TYPE_TIME },
	{ "voxel_engine/fps_1_percent_low", Performance::MONITOR_TYPE_QUANTITY },
	{ "voxel_engine/frame_spikes", Performance::MONITOR_TYPE_QUANTITY },
};

PerformanceMonitor::PerformanceMonitor() :
		stats(300) {
	// Keep measuring while the tree is paused so a paused game still shows live numbers.
	set_process_mode(PROCESS_MODE_ALWAYS);
	_apply_rule();
}

void PerformanceMonitor::_apply_rule() {
	stats.set_spike_rule(spike_multiplier, spike_min_ms / 1000.0);
}

void PerformanceMonitor::set_window_size(int p_size) {
	window_size = CLAMP(p_size, 10, 10000);
	stats.set_window((size_t)window_size);
}

void PerformanceMonitor::set_spike_multiplier(double p_multiplier) {
	spike_multiplier = MAX(1.0, p_multiplier);
	_apply_rule();
}

void PerformanceMonitor::set_spike_min_ms(double p_ms) {
	spike_min_ms = MAX(0.0, p_ms);
	_apply_rule();
}

void PerformanceMonitor::set_register_editor_monitors(bool p_enable) {
	register_editor_monitors = p_enable;
	if (is_inside_tree()) {
		_unregister_monitors();
		if (register_editor_monitors) {
			_register_monitors();
		}
	}
}

double PerformanceMonitor::_monitor_value(int p_which) const {
	switch (p_which) {
		case 0:
			return stats.average();
		case 1:
			return stats.percentile(99.0);
		case 2:
			return stats.max();
		case 3:
			return stats.jitter();
		case 4:
			return stats.fps_1percent_low();
		case 5:
			return (double)spike_count;
		default:
			return 0.0;
	}
}

void PerformanceMonitor::_register_monitors() {
	Performance *perf = Performance::get_singleton();
	if (!perf || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	for (int i = 0; i < (int)(sizeof(MONITOR_DEFS) / sizeof(MONITOR_DEFS[0])); i++) {
		const StringName id = MONITOR_DEFS[i].id;
		if (perf->has_custom_monitor(id)) {
			continue; // Another PerformanceMonitor already owns it.
		}
		Vector<Variant> args;
		args.push_back(i);
		perf->add_custom_monitor(id, callable_mp(this, &PerformanceMonitor::_monitor_value), args, MONITOR_DEFS[i].type);
		owned_monitors.push_back(id);
	}
}

void PerformanceMonitor::_unregister_monitors() {
	Performance *perf = Performance::get_singleton();
	if (perf) {
		for (const StringName &id : owned_monitors) {
			if (perf->has_custom_monitor(id)) {
				perf->remove_custom_monitor(id);
			}
		}
	}
	owned_monitors.clear();
}

void PerformanceMonitor::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			last_usec = OS::get_singleton()->get_ticks_usec();
			set_process(true);
			if (register_editor_monitors) {
				_register_monitors();
			}
		} break;

		case NOTIFICATION_EXIT_TREE: {
			_unregister_monitors();
		} break;

		case NOTIFICATION_PROCESS: {
			// Real time, not the (scaled) delta, so time scale and pause do not skew the numbers.
			const uint64_t now = OS::get_singleton()->get_ticks_usec();
			const double dt = double(now - last_usec) * 1e-6;
			last_usec = now;
			if (stats.push(dt)) {
				spike_count++;
				emit_signal(SNAME("spike_detected"), dt * 1000.0);
			}
		} break;
	}
}

Dictionary PerformanceMonitor::get_frame_stats() const {
	Dictionary d;
	d["frames"] = (int64_t)stats.total();
	d["samples"] = (int64_t)stats.size();
	d["last_ms"] = stats.last() * 1000.0;
	d["average_ms"] = stats.average() * 1000.0;
	d["min_ms"] = stats.min() * 1000.0;
	d["max_ms"] = stats.max() * 1000.0;
	d["p50_ms"] = stats.percentile(50.0) * 1000.0;
	d["p95_ms"] = stats.percentile(95.0) * 1000.0;
	d["p99_ms"] = stats.percentile(99.0) * 1000.0;
	d["jitter_ms"] = stats.jitter() * 1000.0;
	d["fps_average"] = stats.fps_average();
	d["fps_1_percent_low"] = stats.fps_1percent_low();
	d["spikes"] = spike_count;
	return d;
}

Dictionary PerformanceMonitor::get_counters() const {
	Dictionary d;
	Performance *perf = Performance::get_singleton();
	if (!perf) {
		return d;
	}
	d["fps"] = perf->get_monitor(Performance::TIME_FPS);
	d["process_ms"] = perf->get_monitor(Performance::TIME_PROCESS) * 1000.0;
	d["physics_process_ms"] = perf->get_monitor(Performance::TIME_PHYSICS_PROCESS) * 1000.0;
	d["objects"] = (int64_t)perf->get_monitor(Performance::OBJECT_COUNT);
	d["nodes"] = (int64_t)perf->get_monitor(Performance::OBJECT_NODE_COUNT);
	d["orphan_nodes"] = (int64_t)perf->get_monitor(Performance::OBJECT_ORPHAN_NODE_COUNT);
	d["draw_calls"] = (int64_t)perf->get_monitor(Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME);
	d["static_memory_bytes"] = (int64_t)perf->get_monitor(Performance::MEMORY_STATIC);
	return d;
}

PackedFloat32Array PerformanceMonitor::get_frame_times_ms() const {
	std::vector<double> v;
	stats.copy_chronological(v);
	PackedFloat32Array out;
	out.resize((int)v.size());
	for (int i = 0; i < (int)v.size(); i++) {
		out.write[i] = (float)(v[i] * 1000.0);
	}
	return out;
}

double PerformanceMonitor::get_last_frame_ms() const {
	return stats.last() * 1000.0;
}

void PerformanceMonitor::reset() {
	stats.clear();
	spike_count = 0;
}

void PerformanceMonitor::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_window_size", "size"), &PerformanceMonitor::set_window_size);
	ClassDB::bind_method(D_METHOD("get_window_size"), &PerformanceMonitor::get_window_size);
	ClassDB::bind_method(D_METHOD("set_spike_multiplier", "multiplier"), &PerformanceMonitor::set_spike_multiplier);
	ClassDB::bind_method(D_METHOD("get_spike_multiplier"), &PerformanceMonitor::get_spike_multiplier);
	ClassDB::bind_method(D_METHOD("set_spike_min_ms", "milliseconds"), &PerformanceMonitor::set_spike_min_ms);
	ClassDB::bind_method(D_METHOD("get_spike_min_ms"), &PerformanceMonitor::get_spike_min_ms);
	ClassDB::bind_method(D_METHOD("set_register_editor_monitors", "enable"), &PerformanceMonitor::set_register_editor_monitors);
	ClassDB::bind_method(D_METHOD("get_register_editor_monitors"), &PerformanceMonitor::get_register_editor_monitors);

	ClassDB::bind_method(D_METHOD("get_frame_stats"), &PerformanceMonitor::get_frame_stats);
	ClassDB::bind_method(D_METHOD("get_counters"), &PerformanceMonitor::get_counters);
	ClassDB::bind_method(D_METHOD("get_frame_times_ms"), &PerformanceMonitor::get_frame_times_ms);
	ClassDB::bind_method(D_METHOD("get_last_frame_ms"), &PerformanceMonitor::get_last_frame_ms);
	ClassDB::bind_method(D_METHOD("get_spike_count"), &PerformanceMonitor::get_spike_count);
	ClassDB::bind_method(D_METHOD("reset"), &PerformanceMonitor::reset);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "window_size", PROPERTY_HINT_RANGE, "10,10000,1"), "set_window_size", "get_window_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spike_multiplier", PROPERTY_HINT_RANGE, "1,20,0.1,or_greater"), "set_spike_multiplier", "get_spike_multiplier");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spike_min_ms", PROPERTY_HINT_RANGE, "0,1000,0.5,suffix:ms,or_greater"), "set_spike_min_ms", "get_spike_min_ms");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "register_editor_monitors"), "set_register_editor_monitors", "get_register_editor_monitors");

	ADD_SIGNAL(MethodInfo("spike_detected", PropertyInfo(Variant::FLOAT, "frame_ms")));
}
