/**************************************************************************/
/*  rewind_recorder.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "rewind_recorder.h"

#include "core/config/engine.h"

RewindRecorder::RewindRecorder() :
		history(900) {
}

Node *RewindRecorder::_resolve(const NodePath &p_path) const {
	if (!is_inside_tree()) {
		return nullptr;
	}
	return get_node_or_null(p_path);
}

void RewindRecorder::set_max_snapshots(int p_max) {
	max_snapshots = CLAMP(p_max, 2, 100000);
	history.set_capacity((size_t)max_snapshots);
	if (scrub_index >= (int)history.size()) {
		scrub_index = (int)history.size() - 1;
	}
}

void RewindRecorder::set_capture_interval(int p_frames) {
	capture_interval = CLAMP(p_frames, 1, 600);
}

void RewindRecorder::set_recording(bool p_enable) {
	recording = p_enable;
}

void RewindRecorder::watch(const NodePath &p_path, const StringName &p_property) {
	ERR_FAIL_COND_MSG(p_path.is_empty() || p_property == StringName(), "RewindRecorder: watch needs a node path and a property name.");
	for (const Watch &w : watches) {
		if (w.path == p_path && w.property == p_property) {
			return;
		}
	}
	Watch w;
	w.path = p_path;
	w.property = p_property;
	watches.push_back(w);
	clear_history(); // Old snapshots no longer line up with the watch list.
}

void RewindRecorder::watch_node(Node *p_node, const StringName &p_property) {
	ERR_FAIL_NULL(p_node);
	ERR_FAIL_COND_MSG(!p_node->is_inside_tree(), "RewindRecorder: the node must be inside the scene tree.");
	watch(p_node->get_path(), p_property);
}

void RewindRecorder::unwatch(const NodePath &p_path, const StringName &p_property) {
	for (int i = 0; i < watches.size(); i++) {
		if (watches[i].path == p_path && watches[i].property == p_property) {
			watches.remove_at(i);
			clear_history();
			return;
		}
	}
}

void RewindRecorder::clear_watches() {
	watches.clear();
	clear_history();
}

Array RewindRecorder::get_watches() const {
	Array out;
	for (const Watch &w : watches) {
		Dictionary d;
		d["path"] = w.path;
		d["property"] = w.property;
		out.push_back(d);
	}
	return out;
}

Dictionary RewindRecorder::get_watch_values() const {
	Dictionary out;
	for (const Watch &w : watches) {
		Node *n = _resolve(w.path);
		if (n) {
			bool valid = false;
			const Variant v = n->get(w.property, &valid);
			if (valid) {
				out[String(w.path) + ":" + String(w.property)] = v;
			}
		}
	}
	return out;
}

void RewindRecorder::_capture() {
	if (watches.is_empty()) {
		return;
	}
	Snapshot s;
	s.tick = tick_counter;
	s.values.resize(watches.size());
	for (int i = 0; i < watches.size(); i++) {
		Node *n = _resolve(watches[i].path);
		if (n) {
			bool valid = false;
			const Variant v = n->get(watches[i].property, &valid);
			if (valid) {
				s.values.write[i] = v;
			}
		}
	}
	history.push(s);
}

void RewindRecorder::_apply(int p_index) {
	ERR_FAIL_INDEX(p_index, (int)history.size());
	const Snapshot &s = history.at((size_t)p_index);
	if (s.values.size() != watches.size()) {
		return;
	}
	for (int i = 0; i < watches.size(); i++) {
		if (s.values[i].get_type() == Variant::NIL) {
			continue; // The node or property was missing when this snapshot was taken.
		}
		Node *n = _resolve(watches[i].path);
		if (n) {
			bool valid = false;
			n->set(watches[i].property, s.values[i], &valid);
		}
	}
}

double RewindRecorder::get_snapshot_age_seconds(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, (int)history.size(), 0.0);
	const uint64_t newest = history.at(history.size() - 1).tick;
	const uint64_t at = history.at((size_t)p_index).tick;
	return double(newest - at) / double(MAX(1, Engine::get_singleton()->get_physics_ticks_per_second()));
}

void RewindRecorder::scrub_to(int p_index) {
	if (history.empty()) {
		return;
	}
	scrub_index = CLAMP(p_index, 0, (int)history.size() - 1);
	_apply(scrub_index);
	emit_signal(SNAME("scrubbed"), scrub_index);
}

void RewindRecorder::scrub_by(int p_delta) {
	const int next = vxdbg::scrub_step(scrub_index, p_delta, history.size());
	if (next >= 0) {
		scrub_to(next);
	}
}

void RewindRecorder::go_live() {
	if (history.empty()) {
		scrub_index = -1;
		return;
	}
	_apply((int)history.size() - 1);
	scrub_index = -1;
	emit_signal(SNAME("scrubbed"), -1);
}

void RewindRecorder::resume_here() {
	if (scrub_index < 0 || history.empty()) {
		return;
	}
	history.truncate_after((size_t)scrub_index);
	scrub_index = -1;
	frame_counter = 0;
	emit_signal(SNAME("scrubbed"), -1);
}

void RewindRecorder::clear_history() {
	history.clear();
	scrub_index = -1;
	frame_counter = 0;
}

void RewindRecorder::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_physics_process(true);
			}
		} break;

		case NOTIFICATION_PHYSICS_PROCESS: {
			// Stopped by pausing the tree and by scrubbing, so the timeline never records itself.
			if (!recording || scrub_index >= 0) {
				return;
			}
			tick_counter++;
			if (++frame_counter >= capture_interval) {
				frame_counter = 0;
				_capture();
			}
		} break;
	}
}

void RewindRecorder::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_max_snapshots", "max"), &RewindRecorder::set_max_snapshots);
	ClassDB::bind_method(D_METHOD("get_max_snapshots"), &RewindRecorder::get_max_snapshots);
	ClassDB::bind_method(D_METHOD("set_capture_interval", "physics_frames"), &RewindRecorder::set_capture_interval);
	ClassDB::bind_method(D_METHOD("get_capture_interval"), &RewindRecorder::get_capture_interval);
	ClassDB::bind_method(D_METHOD("set_recording", "enable"), &RewindRecorder::set_recording);
	ClassDB::bind_method(D_METHOD("is_recording"), &RewindRecorder::is_recording);

	ClassDB::bind_method(D_METHOD("watch", "path", "property"), &RewindRecorder::watch);
	ClassDB::bind_method(D_METHOD("watch_node", "node", "property"), &RewindRecorder::watch_node);
	ClassDB::bind_method(D_METHOD("unwatch", "path", "property"), &RewindRecorder::unwatch);
	ClassDB::bind_method(D_METHOD("clear_watches"), &RewindRecorder::clear_watches);
	ClassDB::bind_method(D_METHOD("get_watches"), &RewindRecorder::get_watches);
	ClassDB::bind_method(D_METHOD("get_watch_values"), &RewindRecorder::get_watch_values);

	ClassDB::bind_method(D_METHOD("get_snapshot_count"), &RewindRecorder::get_snapshot_count);
	ClassDB::bind_method(D_METHOD("get_scrub_index"), &RewindRecorder::get_scrub_index);
	ClassDB::bind_method(D_METHOD("is_scrubbing"), &RewindRecorder::is_scrubbing);
	ClassDB::bind_method(D_METHOD("get_snapshot_age_seconds", "index"), &RewindRecorder::get_snapshot_age_seconds);
	ClassDB::bind_method(D_METHOD("scrub_to", "index"), &RewindRecorder::scrub_to);
	ClassDB::bind_method(D_METHOD("scrub_by", "delta"), &RewindRecorder::scrub_by);
	ClassDB::bind_method(D_METHOD("go_live"), &RewindRecorder::go_live);
	ClassDB::bind_method(D_METHOD("resume_here"), &RewindRecorder::resume_here);
	ClassDB::bind_method(D_METHOD("clear_history"), &RewindRecorder::clear_history);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_snapshots", PROPERTY_HINT_RANGE, "2,100000,1"), "set_max_snapshots", "get_max_snapshots");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "capture_interval", PROPERTY_HINT_RANGE, "1,600,1,suffix:physics frames"), "set_capture_interval", "get_capture_interval");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "recording"), "set_recording", "is_recording");

	ADD_SIGNAL(MethodInfo("scrubbed", PropertyInfo(Variant::INT, "index")));
}
