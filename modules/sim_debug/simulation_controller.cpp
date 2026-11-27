/**************************************************************************/
/*  simulation_controller.cpp                                             */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "simulation_controller.h"

#include "debug_overlay.h"
#include "input_recorder.h"
#include "performance_monitor.h"
#include "rewind_recorder.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/object_id.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

SimulationController *SimulationController::singleton = nullptr;

static const double TIME_SCALE_PRESETS[] = { 0.1, 0.25, 0.5, 1.0, 2.0, 4.0 };
static const char *OVERLAY_SETTING = "debug/voxel_engine/overlay";

SimulationController::SimulationController() {
	singleton = this;
	GLOBAL_DEF(PropertyInfo(Variant::INT, OVERLAY_SETTING, PROPERTY_HINT_ENUM, "Off,Hotkeys Only,Always Visible"), 0);
}

SimulationController::~SimulationController() {
	if (singleton == this) {
		singleton = nullptr;
	}
}

void SimulationController::boot_callback() {
	// Runs every frame from the scene tree; the real work happens once.
	SimulationController *self = singleton;
	if (!self || self->booted) {
		return;
	}
	self->booted = true;
	if (Engine::get_singleton()->is_editor_hint() || SceneTree::get_singleton() == nullptr) {
		return;
	}
	self->_connect_tree();
#ifdef DEBUG_ENABLED
	const int mode = GLOBAL_GET(OVERLAY_SETTING);
	if (mode > 0) {
		self->ensure_runtime();
		self->set_overlay_visible(mode == 2);
	}
#endif
}

void SimulationController::_connect_tree() {
	SceneTree *tree = SceneTree::get_singleton();
	if (connected || !tree) {
		return;
	}
	tree->connect(SNAME("process_frame"), callable_mp(this, &SimulationController::_on_process_frame));
	connected = true;
}

void SimulationController::_on_process_frame() {
	// Frame stepping: let `step_frames_left` frames run, then pause again. The signal fires at the
	// start of a frame, before nodes are processed, so pausing here freezes that very frame.
	if (!stepping) {
		return;
	}
	if (step_frames_left > 0) {
		step_frames_left--;
		return;
	}
	stepping = false;
	if (SceneTree *tree = SceneTree::get_singleton()) {
		tree->set_pause(true);
	}
	emit_signal(SNAME("step_finished"));
}

void SimulationController::ensure_runtime() {
	SceneTree *tree = SceneTree::get_singleton();
	ERR_FAIL_NULL_MSG(tree, "SimulationController: the scene tree is not running yet.");
	ERR_FAIL_COND_MSG(Engine::get_singleton()->is_editor_hint(), "SimulationController: runtime tools are not available inside the editor.");
	_connect_tree();
	if (ObjectDB::get_instance(tools_root_id)) {
		return;
	}

	Node *root = memnew(Node);
	// Left pausable on purpose: the recorders must stop while the game is paused.
	// The monitor and the overlay switch themselves to "always" in their constructors.
	root->set_name("VoxelDebugTools");

	PerformanceMonitor *perf = memnew(PerformanceMonitor);
	perf->set_name("PerformanceMonitor");
	root->add_child(perf);

	InputRecorder *input = memnew(InputRecorder);
	input->set_name("InputRecorder");
	root->add_child(input);

	RewindRecorder *rewind = memnew(RewindRecorder);
	rewind->set_name("RewindRecorder");
	root->add_child(rewind);

	CanvasLayer *layer = memnew(CanvasLayer);
	layer->set_name("OverlayLayer");
	layer->set_layer(128);
	root->add_child(layer);

	DebugOverlay *overlay = memnew(DebugOverlay);
	overlay->set_name("DebugOverlay");
	overlay->set_visible(false);
	layer->add_child(overlay);

	tools_root_id = root->get_instance_id();
	perf_id = perf->get_instance_id();
	input_id = input->get_instance_id();
	rewind_id = rewind->get_instance_id();
	overlay_id = overlay->get_instance_id();

	// Deferred: this may be called from a scene's _ready, while the root is still busy adding children.
	tree->get_root()->call_deferred(SNAME("add_child"), root);
	_register_console_commands();
}

PerformanceMonitor *SimulationController::get_performance_monitor() {
	ensure_runtime();
	return ObjectDB::get_instance<PerformanceMonitor>(perf_id);
}

InputRecorder *SimulationController::get_input_recorder() {
	ensure_runtime();
	return ObjectDB::get_instance<InputRecorder>(input_id);
}

RewindRecorder *SimulationController::get_rewind_recorder() {
	ensure_runtime();
	return ObjectDB::get_instance<RewindRecorder>(rewind_id);
}

DebugOverlay *SimulationController::get_overlay() {
	ensure_runtime();
	return ObjectDB::get_instance<DebugOverlay>(overlay_id);
}

void SimulationController::set_overlay_visible(bool p_visible) {
	if (DebugOverlay *o = get_overlay()) {
		o->set_visible(p_visible);
	}
}

bool SimulationController::is_overlay_visible() {
	DebugOverlay *o = get_overlay();
	return o && o->is_visible();
}

void SimulationController::set_paused(bool p_paused) {
	SceneTree *tree = SceneTree::get_singleton();
	ERR_FAIL_NULL_MSG(tree, "SimulationController: the scene tree is not running yet.");
	_connect_tree();
	stepping = false; // Pausing or resuming by hand cancels a step in progress.
	step_frames_left = 0;
	if (tree->is_paused() != p_paused) {
		tree->set_pause(p_paused);
		emit_signal(SNAME("paused_changed"), p_paused);
	}
}

bool SimulationController::is_paused() const {
	SceneTree *tree = SceneTree::get_singleton();
	return tree && tree->is_paused();
}

void SimulationController::toggle_pause() {
	set_paused(!is_paused());
}

void SimulationController::step_frames(int p_count) {
	SceneTree *tree = SceneTree::get_singleton();
	ERR_FAIL_NULL_MSG(tree, "SimulationController: the scene tree is not running yet.");
	ERR_FAIL_COND_MSG(p_count < 1, "SimulationController: step_frames needs at least one frame.");
	_connect_tree();
	if (!tree->is_paused()) {
		tree->set_pause(true);
		emit_signal(SNAME("paused_changed"), true);
	}
	stepping = true;
	step_frames_left = MIN(p_count, 100000);
	tree->set_pause(false);
}

void SimulationController::set_time_scale(double p_scale) {
	const double s = CLAMP(p_scale, 0.0, 100.0);
	if (!Math::is_equal_approx(s, Engine::get_singleton()->get_time_scale())) {
		Engine::get_singleton()->set_time_scale(s);
		emit_signal(SNAME("time_scale_changed"), s);
	}
}

double SimulationController::get_time_scale() const {
	return Engine::get_singleton()->get_time_scale();
}

void SimulationController::cycle_time_scale() {
	const double current = get_time_scale();
	const int count = (int)(sizeof(TIME_SCALE_PRESETS) / sizeof(TIME_SCALE_PRESETS[0]));
	for (int i = 0; i < count; i++) {
		if (TIME_SCALE_PRESETS[i] > current + 1e-6) {
			set_time_scale(TIME_SCALE_PRESETS[i]);
			return;
		}
	}
	set_time_scale(TIME_SCALE_PRESETS[0]); // Past the fastest preset: wrap to the slowest.
}

Dictionary SimulationController::get_status() {
	Dictionary d;
	d["paused"] = is_paused();
	d["stepping"] = stepping;
	d["time_scale"] = get_time_scale();
	d["runtime_tools_active"] = ObjectDB::get_instance(tools_root_id) != nullptr;
	if (PerformanceMonitor *p = ObjectDB::get_instance<PerformanceMonitor>(perf_id)) {
		d["frame_stats"] = p->get_frame_stats();
	}
	if (InputRecorder *r = ObjectDB::get_instance<InputRecorder>(input_id)) {
		d["input_state"] = (int)r->get_state();
		d["input_events"] = r->get_event_count();
	}
	if (RewindRecorder *r = ObjectDB::get_instance<RewindRecorder>(rewind_id)) {
		d["rewind_snapshots"] = r->get_snapshot_count();
		d["rewind_scrub_index"] = r->get_scrub_index();
	}
	return d;
}

// ---------------------------------------------------------------------------
// Console commands. Registered only if the DebugConsole singleton exists.
// ---------------------------------------------------------------------------

void SimulationController::_register_console_commands() {
	if (commands_registered) {
		return;
	}
	Object *console = Engine::get_singleton()->get_singleton_object("DebugConsole");
	if (!console) {
		return;
	}
	commands_registered = true;

	struct Cmd {
		const char *name;
		Callable callable;
		const char *help;
	};
	const Cmd cmds[] = {
		{ "pause", callable_mp(this, &SimulationController::_cmd_pause), "pause [true|false] - freeze or resume the game (toggles without an argument)" },
		{ "step", callable_mp(this, &SimulationController::_cmd_step), "step [frames] - advance a paused game by N frames" },
		{ "slowmo", callable_mp(this, &SimulationController::_cmd_slowmo), "slowmo [scale] - set the time scale, or cycle presets without an argument" },
		{ "overlay", callable_mp(this, &SimulationController::_cmd_overlay), "overlay [true|false] - show or hide the performance overlay" },
		{ "perf", callable_mp(this, &SimulationController::_cmd_perf), "perf - print frame time statistics" },
		{ "record", callable_mp(this, &SimulationController::_cmd_record), "record [seed] - start recording input" },
		{ "stop_record", callable_mp(this, &SimulationController::_cmd_stop_record), "stop_record - finish the recording" },
		{ "replay", callable_mp(this, &SimulationController::_cmd_replay), "replay [loop] - play the recorded input back" },
		{ "save_replay", callable_mp(this, &SimulationController::_cmd_save_replay), "save_replay <path> - write the recording to a file" },
		{ "load_replay", callable_mp(this, &SimulationController::_cmd_load_replay), "load_replay <path> - read a recording from a file" },
		{ "watch", callable_mp(this, &SimulationController::_cmd_watch), "watch <node_path> <property> - record a property for rewinding" },
		{ "scrub", callable_mp(this, &SimulationController::_cmd_scrub), "scrub <delta> - move through rewind history (pauses the game)" },
		{ "go_live", callable_mp(this, &SimulationController::_cmd_go_live), "go_live - jump back to the newest state" },
		{ "resume_here", callable_mp(this, &SimulationController::_cmd_resume), "resume_here - continue the game from the scrubbed moment" },
	};
	for (const Cmd &c : cmds) {
		// Native handlers take Variant parameters; true makes the console pass null for omitted ones.
		console->call(SNAME("register_command"), String(c.name), c.callable, String(c.help), true);
	}
}

String SimulationController::_cmd_pause(const Variant &p_state) {
	if (p_state.get_type() == Variant::BOOL) {
		set_paused(p_state);
	} else {
		toggle_pause();
	}
	return is_paused() ? "paused" : "running";
}

String SimulationController::_cmd_step(const Variant &p_count) {
	const int n = (p_count.get_type() == Variant::INT || p_count.get_type() == Variant::FLOAT) ? (int)(double)p_count : 1;
	if (n < 1) {
		return "step needs a frame count of 1 or more.";
	}
	step_frames(n);
	return vformat("stepping %d frame(s)", n);
}

String SimulationController::_cmd_slowmo(const Variant &p_scale) {
	if (p_scale.get_type() == Variant::INT || p_scale.get_type() == Variant::FLOAT) {
		set_time_scale(p_scale);
	} else {
		cycle_time_scale();
	}
	return vformat("time scale = %s", String::num(get_time_scale()));
}

String SimulationController::_cmd_overlay(const Variant &p_state) {
	const bool show = p_state.get_type() == Variant::BOOL ? (bool)p_state : !is_overlay_visible();
	set_overlay_visible(show);
	return show ? "overlay on" : "overlay off";
}

String SimulationController::_cmd_perf() {
	PerformanceMonitor *p = get_performance_monitor();
	if (!p) {
		return "performance monitor unavailable";
	}
	const Dictionary st = p->get_frame_stats();
	return vformat("%d FPS (%.2f ms avg, %.2f ms p99, %.2f ms max), 1%% low %d FPS, jitter %.2f ms, %d spike(s)",
			(int)(double)st["fps_average"], (double)st["average_ms"], (double)st["p99_ms"], (double)st["max_ms"],
			(int)(double)st["fps_1_percent_low"], (double)st["jitter_ms"], (int)st["spikes"]);
}

String SimulationController::_cmd_record(const Variant &p_seed) {
	InputRecorder *r = get_input_recorder();
	ERR_FAIL_NULL_V(r, "input recorder unavailable");
	const int64_t seed = (p_seed.get_type() == Variant::INT) ? (int64_t)p_seed : -1;
	r->start_recording(seed);
	return vformat("recording (seed %d)", (int64_t)r->get_seed());
}

String SimulationController::_cmd_stop_record() {
	InputRecorder *r = get_input_recorder();
	ERR_FAIL_NULL_V(r, "input recorder unavailable");
	if (!r->is_recording()) {
		return "not recording";
	}
	r->stop_recording();
	return vformat("recorded %d events over %.1f s", r->get_event_count(), r->get_duration_seconds());
}

String SimulationController::_cmd_replay(const Variant &p_loop) {
	InputRecorder *r = get_input_recorder();
	ERR_FAIL_NULL_V(r, "input recorder unavailable");
	const bool loop = p_loop.get_type() == Variant::BOOL ? (bool)p_loop : false;
	const Error err = r->start_playback(PackedByteArray(), loop);
	return err == OK ? String("replaying") : String("cannot replay: nothing recorded or loaded");
}

String SimulationController::_cmd_save_replay(const Variant &p_path) {
	InputRecorder *r = get_input_recorder();
	ERR_FAIL_NULL_V(r, "input recorder unavailable");
	if (p_path.get_type() != Variant::STRING) {
		return "usage: save_replay <path>";
	}
	const Error err = r->save_to_file(p_path);
	return err == OK ? vformat("saved %d events", r->get_event_count()) : String("could not write the file");
}

String SimulationController::_cmd_load_replay(const Variant &p_path) {
	InputRecorder *r = get_input_recorder();
	ERR_FAIL_NULL_V(r, "input recorder unavailable");
	if (p_path.get_type() != Variant::STRING) {
		return "usage: load_replay <path>";
	}
	const Error err = r->load_from_file(p_path);
	return err == OK ? vformat("loaded %d events", r->get_event_count()) : String("could not read a valid replay file");
}

String SimulationController::_cmd_watch(const Variant &p_path, const Variant &p_property) {
	RewindRecorder *r = get_rewind_recorder();
	ERR_FAIL_NULL_V(r, "rewind recorder unavailable");
	if (p_path.get_type() != Variant::STRING || p_property.get_type() != Variant::STRING) {
		return "usage: watch <node_path> <property>";
	}
	r->watch(NodePath(String(p_path)), StringName(String(p_property)));
	return vformat("watching %s:%s", String(p_path), String(p_property));
}

String SimulationController::_cmd_scrub(const Variant &p_delta) {
	RewindRecorder *r = get_rewind_recorder();
	ERR_FAIL_NULL_V(r, "rewind recorder unavailable");
	if (r->get_snapshot_count() == 0) {
		return "no rewind history yet - use 'watch' first and let the game run";
	}
	const int delta = (p_delta.get_type() == Variant::INT || p_delta.get_type() == Variant::FLOAT) ? (int)(double)p_delta : -1;
	set_paused(true);
	r->scrub_by(delta);
	return vformat("snapshot %d / %d", r->get_scrub_index() + 1, r->get_snapshot_count());
}

String SimulationController::_cmd_go_live() {
	RewindRecorder *r = get_rewind_recorder();
	ERR_FAIL_NULL_V(r, "rewind recorder unavailable");
	r->go_live();
	return "newest state restored";
}

String SimulationController::_cmd_resume() {
	RewindRecorder *r = get_rewind_recorder();
	ERR_FAIL_NULL_V(r, "rewind recorder unavailable");
	r->resume_here();
	set_paused(false);
	return "continuing from the scrubbed moment";
}

void SimulationController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("ensure_runtime"), &SimulationController::ensure_runtime);
	ClassDB::bind_method(D_METHOD("set_paused", "paused"), &SimulationController::set_paused);
	ClassDB::bind_method(D_METHOD("is_paused"), &SimulationController::is_paused);
	ClassDB::bind_method(D_METHOD("toggle_pause"), &SimulationController::toggle_pause);
	ClassDB::bind_method(D_METHOD("step_frames", "count"), &SimulationController::step_frames, DEFVAL(1));
	ClassDB::bind_method(D_METHOD("is_stepping"), &SimulationController::is_stepping);
	ClassDB::bind_method(D_METHOD("set_time_scale", "scale"), &SimulationController::set_time_scale);
	ClassDB::bind_method(D_METHOD("get_time_scale"), &SimulationController::get_time_scale);
	ClassDB::bind_method(D_METHOD("cycle_time_scale"), &SimulationController::cycle_time_scale);
	ClassDB::bind_method(D_METHOD("get_performance_monitor"), &SimulationController::get_performance_monitor);
	ClassDB::bind_method(D_METHOD("get_input_recorder"), &SimulationController::get_input_recorder);
	ClassDB::bind_method(D_METHOD("get_rewind_recorder"), &SimulationController::get_rewind_recorder);
	ClassDB::bind_method(D_METHOD("get_overlay"), &SimulationController::get_overlay);
	ClassDB::bind_method(D_METHOD("set_overlay_visible", "visible"), &SimulationController::set_overlay_visible);
	ClassDB::bind_method(D_METHOD("is_overlay_visible"), &SimulationController::is_overlay_visible);
	ClassDB::bind_method(D_METHOD("get_status"), &SimulationController::get_status);

	ADD_SIGNAL(MethodInfo("paused_changed", PropertyInfo(Variant::BOOL, "paused")));
	ADD_SIGNAL(MethodInfo("time_scale_changed", PropertyInfo(Variant::FLOAT, "scale")));
	ADD_SIGNAL(MethodInfo("step_finished"));
}
