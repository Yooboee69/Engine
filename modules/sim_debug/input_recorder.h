/**************************************************************************/
/*  input_recorder.h                                                      */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "debug_core.h"

#include "core/input/input_event.h"
#include "core/object/class_db.h"
#include "scene/main/node.h"

class InputRecorder : public Node {
	GDCLASS(InputRecorder, Node);

public:
	enum State {
		STATE_IDLE,
		STATE_RECORDING,
		STATE_PLAYING,
	};

private:
	State state = STATE_IDLE;
	vxdbg::ReplayLog log;
	uint32_t tick_counter = 0; // Physics steps this node has processed; paused time does not count.
	bool loop = false;
	bool injecting = false;

	static bool _encode_event(const Ref<InputEvent> &p_event, Vector<uint8_t> &r_bytes);
	static Ref<InputEvent> _decode_event(const uint8_t *p_data, size_t p_len);
	void _inject_due_events();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	virtual void input(const Ref<InputEvent> &p_event) override;

	void start_recording(int64_t p_seed = -1);
	PackedByteArray stop_recording();
	Error start_playback(const PackedByteArray &p_data = PackedByteArray(), bool p_loop = false);
	void stop_playback();

	State get_state() const { return state; }
	bool is_recording() const { return state == STATE_RECORDING; }
	bool is_playing() const { return state == STATE_PLAYING; }
	int get_event_count() const { return (int)log.entries.size(); }
	int get_duration_ticks() const { return (int)log.last_tick(); }
	double get_duration_seconds() const;
	int64_t get_seed() const { return (int64_t)log.seed; }
	PackedByteArray get_data() const;

	Error save_to_file(const String &p_path) const;
	Error load_from_file(const String &p_path);
	void clear();

	InputRecorder();
};

VARIANT_ENUM_CAST(InputRecorder::State);
