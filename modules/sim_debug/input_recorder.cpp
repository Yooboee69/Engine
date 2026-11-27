/**************************************************************************/
/*  input_recorder.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "input_recorder.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/os.h"

InputRecorder::InputRecorder() {
	// Inject before gameplay nodes run so replayed input is visible in the same physics step.
	set_physics_process_priority(-1000);
}

// Events are stored as {class, {property: value}} using only plain Variants, so a replay
// file can never carry objects or scripts.
bool InputRecorder::_encode_event(const Ref<InputEvent> &p_event, Vector<uint8_t> &r_bytes) {
	if (p_event.is_null()) {
		return false;
	}
	List<PropertyInfo> props;
	p_event->get_property_list(&props);
	Dictionary values;
	for (const PropertyInfo &pi : props) {
		if (!(pi.usage & PROPERTY_USAGE_STORAGE) || pi.type == Variant::OBJECT || pi.type == Variant::NIL || pi.name.begins_with("resource_") || pi.name == "script") {
			continue;
		}
		values[pi.name] = p_event->get(pi.name);
	}
	Dictionary d;
	d["c"] = p_event->get_class();
	d["p"] = values;

	int len = 0;
	if (encode_variant(d, nullptr, len, false) != OK || len <= 0) {
		return false;
	}
	r_bytes.resize(len);
	return encode_variant(d, r_bytes.ptrw(), len, false) == OK;
}

Ref<InputEvent> InputRecorder::_decode_event(const uint8_t *p_data, size_t p_len) {
	Variant v;
	if (p_len == 0 || p_len > (size_t)INT32_MAX || decode_variant(v, p_data, (int)p_len, nullptr, false) != OK || v.get_type() != Variant::DICTIONARY) {
		return Ref<InputEvent>();
	}
	const Dictionary d = v;
	if (!d.has("c") || !d.has("p") || d["c"].get_type() != Variant::STRING || d["p"].get_type() != Variant::DICTIONARY) {
		return Ref<InputEvent>();
	}
	const StringName cls = String(d["c"]);
	if (!ClassDB::class_exists(cls) || !ClassDB::is_parent_class(cls, SNAME("InputEvent")) || !ClassDB::can_instantiate(cls)) {
		return Ref<InputEvent>();
	}
	Ref<InputEvent> ev = Ref<InputEvent>(Object::cast_to<InputEvent>(ClassDB::instantiate(cls)));
	if (ev.is_null()) {
		return ev;
	}
	// Only restore properties the freshly created event really has as stored data.
	HashSet<StringName> allowed;
	List<PropertyInfo> props;
	ev->get_property_list(&props);
	for (const PropertyInfo &pi : props) {
		if ((pi.usage & PROPERTY_USAGE_STORAGE) && pi.type != Variant::OBJECT && !pi.name.begins_with("resource_")) {
			allowed.insert(pi.name);
		}
	}
	const Dictionary values = d["p"];
	for (const Variant &key : values.keys()) {
		if (key.get_type() != Variant::STRING) {
			continue;
		}
		const StringName name = String(key);
		if (allowed.has(name)) {
			bool valid = false;
			ev->set(name, values[key], &valid);
		}
	}
	return ev;
}

void InputRecorder::input(const Ref<InputEvent> &p_event) {
	if (state != STATE_RECORDING || injecting) {
		return;
	}
	Vector<uint8_t> bytes;
	if (_encode_event(p_event, bytes)) {
		log.append(tick_counter, bytes.ptr(), (size_t)bytes.size());
	}
}

void InputRecorder::start_recording(int64_t p_seed) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	stop_playback();
	log.clear();
	const uint64_t seed = p_seed >= 0 ? (uint64_t)p_seed : (OS::get_singleton()->get_ticks_usec() & 0x7FFFFFFFFFFFFFFFull);
	log.seed = seed;
	log.physics_hz = (uint16_t)CLAMP(Engine::get_singleton()->get_physics_ticks_per_second(), 1, 65535);
	Math::seed(seed); // Same seed on playback, so the global random generator replays identically.
	tick_counter = 0;
	state = STATE_RECORDING;
	set_process_input(true);
	set_physics_process(true); // Counts steps so event times ignore paused periods.
	emit_signal(SNAME("recording_started"));
}

PackedByteArray InputRecorder::stop_recording() {
	if (state != STATE_RECORDING) {
		return PackedByteArray();
	}
	state = STATE_IDLE;
	set_process_input(false);
	set_physics_process(false);
	emit_signal(SNAME("recording_stopped"), (int)log.entries.size());
	return get_data();
}

Error InputRecorder::start_playback(const PackedByteArray &p_data, bool p_loop) {
	ERR_FAIL_COND_V(Engine::get_singleton()->is_editor_hint(), ERR_UNAVAILABLE);
	if (state == STATE_RECORDING) {
		stop_recording(); // Finish the take first so a fresh recording can be played straight away.
	}
	if (!p_data.is_empty()) {
		vxdbg::ReplayLog parsed;
		const vxdbg::ReplayLog::Status status = vxdbg::ReplayLog::parse(p_data.ptr(), (size_t)p_data.size(), parsed);
		ERR_FAIL_COND_V_MSG(status != vxdbg::ReplayLog::Status::OK, ERR_FILE_CORRUPT, "InputRecorder: replay data is invalid or corrupted.");
		log = std::move(parsed);
	}
	ERR_FAIL_COND_V_MSG(log.entries.empty(), ERR_UNCONFIGURED, "InputRecorder: nothing to play back.");
	Math::seed(log.seed);
	log.rewind();
	loop = p_loop;
	tick_counter = 0;
	state = STATE_PLAYING;
	set_physics_process(true);
	emit_signal(SNAME("playback_started"));
	return OK;
}

void InputRecorder::stop_playback() {
	if (state != STATE_PLAYING) {
		return;
	}
	state = STATE_IDLE;
	set_physics_process(false);
	// Do not leave replayed keys or buttons held down.
	Input::get_singleton()->release_pressed_events();
}

void InputRecorder::_inject_due_events() {
	std::vector<size_t> due;
	log.collect_due(tick_counter, due);
	injecting = true;
	for (size_t idx : due) {
		const vxdbg::ReplayEntry &e = log.entries[idx];
		Ref<InputEvent> ev = _decode_event(e.data.data(), e.data.size());
		if (ev.is_valid()) {
			Input::get_singleton()->parse_input_event(ev);
		}
	}
	injecting = false;
}

void InputRecorder::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PHYSICS_PROCESS: {
			if (state == STATE_IDLE) {
				return;
			}
			if (state == STATE_PLAYING) {
				_inject_due_events();
				if (log.finished()) {
					if (loop) {
						Input::get_singleton()->release_pressed_events();
						log.rewind();
						Math::seed(log.seed);
						tick_counter = 0;
					} else {
						stop_playback();
						emit_signal(SNAME("playback_finished"));
					}
					return;
				}
			}
			if (tick_counter < 0xFFFFFFFFu) {
				tick_counter++;
			}
		} break;

		case NOTIFICATION_EXIT_TREE: {
			if (state == STATE_PLAYING) {
				stop_playback();
			}
			state = STATE_IDLE;
		} break;
	}
}

double InputRecorder::get_duration_seconds() const {
	return double(log.last_tick()) / double(MAX<int>(1, log.physics_hz));
}

PackedByteArray InputRecorder::get_data() const {
	const std::vector<uint8_t> blob = log.serialize();
	PackedByteArray out;
	out.resize((int)blob.size());
	if (!blob.empty()) {
		memcpy(out.ptrw(), blob.data(), blob.size());
	}
	return out;
}

Error InputRecorder::save_to_file(const String &p_path) const {
	Error err = OK;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE, &err);
	ERR_FAIL_COND_V_MSG(f.is_null(), err, vformat("InputRecorder: cannot write '%s'.", p_path));
	const PackedByteArray data = get_data();
	f->store_buffer(data.ptr(), (uint64_t)data.size());
	return f->get_error();
}

Error InputRecorder::load_from_file(const String &p_path) {
	Error err = OK;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ, &err);
	ERR_FAIL_COND_V_MSG(f.is_null(), err, vformat("InputRecorder: cannot read '%s'.", p_path));
	const uint64_t len = f->get_length();
	ERR_FAIL_COND_V_MSG(len > 256u * 1024u * 1024u, ERR_FILE_CORRUPT, "InputRecorder: replay file is too large.");
	const PackedByteArray data = f->get_buffer((int64_t)len);
	vxdbg::ReplayLog parsed;
	const vxdbg::ReplayLog::Status status = vxdbg::ReplayLog::parse(data.ptr(), (size_t)data.size(), parsed);
	ERR_FAIL_COND_V_MSG(status != vxdbg::ReplayLog::Status::OK, ERR_FILE_CORRUPT, vformat("InputRecorder: '%s' is not a valid replay file.", p_path));
	if (state != STATE_IDLE) {
		stop_playback();
		stop_recording();
	}
	log = std::move(parsed);
	return OK;
}

void InputRecorder::clear() {
	if (state == STATE_PLAYING) {
		stop_playback();
	}
	if (state == STATE_RECORDING) {
		stop_recording();
	}
	log.clear();
}

void InputRecorder::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start_recording", "seed"), &InputRecorder::start_recording, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("stop_recording"), &InputRecorder::stop_recording);
	ClassDB::bind_method(D_METHOD("start_playback", "data", "loop"), &InputRecorder::start_playback, DEFVAL(PackedByteArray()), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("stop_playback"), &InputRecorder::stop_playback);
	ClassDB::bind_method(D_METHOD("get_state"), &InputRecorder::get_state);
	ClassDB::bind_method(D_METHOD("is_recording"), &InputRecorder::is_recording);
	ClassDB::bind_method(D_METHOD("is_playing"), &InputRecorder::is_playing);
	ClassDB::bind_method(D_METHOD("get_event_count"), &InputRecorder::get_event_count);
	ClassDB::bind_method(D_METHOD("get_duration_ticks"), &InputRecorder::get_duration_ticks);
	ClassDB::bind_method(D_METHOD("get_duration_seconds"), &InputRecorder::get_duration_seconds);
	ClassDB::bind_method(D_METHOD("get_seed"), &InputRecorder::get_seed);
	ClassDB::bind_method(D_METHOD("get_data"), &InputRecorder::get_data);
	ClassDB::bind_method(D_METHOD("save_to_file", "path"), &InputRecorder::save_to_file);
	ClassDB::bind_method(D_METHOD("load_from_file", "path"), &InputRecorder::load_from_file);
	ClassDB::bind_method(D_METHOD("clear"), &InputRecorder::clear);

	ADD_SIGNAL(MethodInfo("recording_started"));
	ADD_SIGNAL(MethodInfo("recording_stopped", PropertyInfo(Variant::INT, "event_count")));
	ADD_SIGNAL(MethodInfo("playback_started"));
	ADD_SIGNAL(MethodInfo("playback_finished"));

	BIND_ENUM_CONSTANT(STATE_IDLE);
	BIND_ENUM_CONSTANT(STATE_RECORDING);
	BIND_ENUM_CONSTANT(STATE_PLAYING);
}
