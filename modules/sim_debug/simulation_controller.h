/**************************************************************************/
/*  simulation_controller.h                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "core/object/class_db.h"
#include "core/object/object.h"
#include "core/variant/dictionary.h"

class DebugOverlay;
class InputRecorder;
class Node;
class PerformanceMonitor;
class RewindRecorder;

class SimulationController : public Object {
	GDCLASS(SimulationController, Object);

	static SimulationController *singleton;

	bool connected = false;
	bool booted = false;
	bool commands_registered = false;
	bool stepping = false;
	int step_frames_left = 0;

	ObjectID tools_root_id;
	ObjectID perf_id;
	ObjectID input_id;
	ObjectID rewind_id;
	ObjectID overlay_id;

	void _connect_tree();
	void _on_process_frame();
	void _register_console_commands();

	String _cmd_pause(const Variant &p_state);
	String _cmd_step(const Variant &p_count);
	String _cmd_slowmo(const Variant &p_scale);
	String _cmd_overlay(const Variant &p_state);
	String _cmd_perf();
	String _cmd_record(const Variant &p_seed);
	String _cmd_stop_record();
	String _cmd_replay(const Variant &p_loop);
	String _cmd_save_replay(const Variant &p_path);
	String _cmd_load_replay(const Variant &p_path);
	String _cmd_watch(const Variant &p_path, const Variant &p_property);
	String _cmd_scrub(const Variant &p_delta);
	String _cmd_go_live();
	String _cmd_resume();

protected:
	static void _bind_methods();

public:
	static SimulationController *get_singleton() { return singleton; }
	// Called every frame by the scene tree; performs one-time startup from project settings.
	static void boot_callback();

	void ensure_runtime();

	void set_paused(bool p_paused);
	bool is_paused() const;
	void toggle_pause();
	void step_frames(int p_count = 1);
	bool is_stepping() const { return stepping; }

	void set_time_scale(double p_scale);
	double get_time_scale() const;
	void cycle_time_scale();

	PerformanceMonitor *get_performance_monitor();
	InputRecorder *get_input_recorder();
	RewindRecorder *get_rewind_recorder();
	DebugOverlay *get_overlay();
	void set_overlay_visible(bool p_visible);
	bool is_overlay_visible();

	Dictionary get_status();

	SimulationController();
	~SimulationController();
};
