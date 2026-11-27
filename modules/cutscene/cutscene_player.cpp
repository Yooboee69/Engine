/**************************************************************************/
/*  cutscene_player.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "cutscene_player.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "scene/resources/animation_library.h"

static const char *ANIM_NAME = "cutscene";

void CutscenePlayer::set_timeline(const Ref<CutsceneTimeline> &p_timeline) {
	if (timeline.is_valid()) {
		timeline->disconnect_changed(callable_mp(this, &CutscenePlayer::_on_timeline_changed));
	}
	timeline = p_timeline;
	if (timeline.is_valid()) {
		timeline->connect_changed(callable_mp(this, &CutscenePlayer::_on_timeline_changed));
	}
	dirty = true;
}

void CutscenePlayer::_on_timeline_changed() {
	dirty = true;
}

void CutscenePlayer::set_root_path(const NodePath &p_path) {
	root_path = p_path;
	dirty = true;
}

void CutscenePlayer::set_loop(bool p_enabled) {
	loop = p_enabled;
	dirty = true;
}

void CutscenePlayer::set_speed_scale(double p_speed) {
	speed_scale = p_speed;
	if (player) {
		player->set_speed_scale((float)p_speed);
	}
}

Node *CutscenePlayer::_get_root() const {
	return is_inside_tree() ? get_node_or_null(root_path) : nullptr;
}

bool CutscenePlayer::_rebuild() {
	if (!is_inside_tree() || timeline.is_null()) {
		return false;
	}
	Node *root = _get_root();
	ERR_FAIL_NULL_V_MSG(root, false, vformat("CutscenePlayer: root_path '%s' does not point to a node.", String(root_path)));
	if (!player) {
		player = memnew(AnimationPlayer);
		add_child(player, false, INTERNAL_MODE_FRONT);
		player->connect("animation_finished", callable_mp(this, &CutscenePlayer::_on_animation_finished));
	}
	if (!dirty) {
		return true;
	}
	Ref<Animation> anim = timeline->compile();
	anim->set_loop_mode(loop ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);
	if (player->has_animation_library(StringName())) {
		player->remove_animation_library(StringName());
	}
	Ref<AnimationLibrary> lib;
	lib.instantiate();
	lib->add_animation(ANIM_NAME, anim);
	player->add_animation_library(StringName(), lib);
	player->set_root_node(player->get_path_to(root));
	player->set_speed_scale((float)speed_scale);
	dirty = false;
	return true;
}

void CutscenePlayer::_on_animation_finished(const StringName &p_name) {
	if (p_name == StringName(ANIM_NAME) && !finished_emitted) {
		finished_emitted = true;
		emit_signal(SNAME("finished"));
	}
}

void CutscenePlayer::play(bool p_from_start) {
	if (!_rebuild()) {
		return;
	}
	finished_emitted = false;
	if (p_from_start || !player->is_playing()) {
		if (p_from_start) {
			player->stop();
		}
		player->play(ANIM_NAME, -1.0, 1.0f, false);
		if (p_from_start) {
			player->seek(0.0, true);
		}
	}
	emit_signal(SNAME("started"));
}

void CutscenePlayer::pause() {
	if (player && player->is_playing()) {
		player->pause();
		emit_signal(SNAME("paused"));
	}
}

void CutscenePlayer::stop() {
	if (player) {
		player->stop();
	}
}

void CutscenePlayer::seek(double p_time, bool p_update) {
	if (!_rebuild()) {
		return;
	}
	if (player->get_assigned_animation() != StringName(ANIM_NAME)) {
		player->set_assigned_animation(ANIM_NAME);
	}
	player->seek(CLAMP(p_time, 0.0, get_duration()), p_update);
}

void CutscenePlayer::skip_to_end() {
	if (!_rebuild()) {
		return;
	}
	seek(get_duration(), true);
	if (!finished_emitted) {
		finished_emitted = true;
		if (player) {
			player->stop(true);
		}
		emit_signal(SNAME("finished"));
	}
}

bool CutscenePlayer::is_playing() const {
	return player && player->is_playing();
}

double CutscenePlayer::get_position() const {
	return player ? player->get_current_animation_position() : 0.0;
}

double CutscenePlayer::get_duration() const {
	return timeline.is_valid() ? timeline->get_duration() : 0.0;
}

// Remembers the current value of every property a clip animates, so previewing in the editor (or a
// skipped cutscene) can be undone with restore_state().
void CutscenePlayer::capture_state() {
	Node *root = _get_root();
	if (!root || timeline.is_null() || !saved_state.is_empty()) {
		return;
	}
	for (int i = 0; i < timeline->get_clip_count(); i++) {
		const Ref<CutsceneClip> c = timeline->get_clip(i);
		if (c->get_kind() != CutsceneClip::KIND_PROPERTY && c->get_kind() != CutsceneClip::KIND_TEXT) {
			continue;
		}
		const StringName prop = c->get_property_name() == StringName() ? StringName("text") : c->get_property_name();
		Node *n = root->get_node_or_null(c->get_target());
		if (!n) {
			continue;
		}
		bool valid = false;
		const Vector<StringName> parts = NodePath(":" + String(prop)).get_subnames();
		const Variant v = n->get_indexed(parts, &valid);
		if (!valid) {
			continue;
		}
		Dictionary d;
		d["target"] = c->get_target();
		d["property"] = String(prop);
		d["value"] = v;
		saved_state.push_back(d);
	}
}

void CutscenePlayer::restore_state() {
	Node *root = _get_root();
	if (root) {
		// Restore in reverse so a property captured twice ends at its earliest value.
		for (int i = saved_state.size() - 1; i >= 0; i--) {
			const Dictionary d = saved_state[i];
			Node *n = root->get_node_or_null(NodePath(d["target"]));
			if (n) {
				n->set_indexed(NodePath(":" + String(d["property"])).get_subnames(), d["value"]);
			}
		}
	}
	saved_state.clear();
}

void CutscenePlayer::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (autoplay && !Engine::get_singleton()->is_editor_hint()) {
				play();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			player = nullptr; // Freed together with the other children.
			dirty = true;
		} break;
	}
}

void CutscenePlayer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_timeline", "timeline"), &CutscenePlayer::set_timeline);
	ClassDB::bind_method(D_METHOD("get_timeline"), &CutscenePlayer::get_timeline);
	ClassDB::bind_method(D_METHOD("set_root_path", "path"), &CutscenePlayer::set_root_path);
	ClassDB::bind_method(D_METHOD("get_root_path"), &CutscenePlayer::get_root_path);
	ClassDB::bind_method(D_METHOD("set_autoplay", "enabled"), &CutscenePlayer::set_autoplay);
	ClassDB::bind_method(D_METHOD("is_autoplay"), &CutscenePlayer::is_autoplay);
	ClassDB::bind_method(D_METHOD("set_loop", "enabled"), &CutscenePlayer::set_loop);
	ClassDB::bind_method(D_METHOD("is_loop"), &CutscenePlayer::is_loop);
	ClassDB::bind_method(D_METHOD("set_speed_scale", "speed"), &CutscenePlayer::set_speed_scale);
	ClassDB::bind_method(D_METHOD("get_speed_scale"), &CutscenePlayer::get_speed_scale);
	ClassDB::bind_method(D_METHOD("play", "from_start"), &CutscenePlayer::play, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("pause"), &CutscenePlayer::pause);
	ClassDB::bind_method(D_METHOD("stop"), &CutscenePlayer::stop);
	ClassDB::bind_method(D_METHOD("seek", "time", "update"), &CutscenePlayer::seek, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("skip_to_end"), &CutscenePlayer::skip_to_end);
	ClassDB::bind_method(D_METHOD("is_playing"), &CutscenePlayer::is_playing);
	ClassDB::bind_method(D_METHOD("get_position"), &CutscenePlayer::get_position);
	ClassDB::bind_method(D_METHOD("get_duration"), &CutscenePlayer::get_duration);
	ClassDB::bind_method(D_METHOD("capture_state"), &CutscenePlayer::capture_state);
	ClassDB::bind_method(D_METHOD("restore_state"), &CutscenePlayer::restore_state);
	ClassDB::bind_method(D_METHOD("has_captured_state"), &CutscenePlayer::has_captured_state);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "timeline", PROPERTY_HINT_RESOURCE_TYPE, "CutsceneTimeline"), "set_timeline", "get_timeline");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "root_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_root_path", "get_root_path");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autoplay"), "set_autoplay", "is_autoplay");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "loop"), "set_loop", "is_loop");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale", PROPERTY_HINT_RANGE, "0.1,4,0.01,or_greater"), "set_speed_scale", "get_speed_scale");

	ADD_SIGNAL(MethodInfo("started"));
	ADD_SIGNAL(MethodInfo("paused"));
	ADD_SIGNAL(MethodInfo("finished"));
}
