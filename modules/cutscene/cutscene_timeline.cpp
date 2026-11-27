/**************************************************************************/
/*  cutscene_timeline.cpp                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "cutscene_timeline.h"

#include "timeline_core.h"

#include "core/object/callable_mp.h"
#include "core/templates/hash_map.h"

struct CutsceneClipStartLess {
	_FORCE_INLINE_ bool operator()(const Ref<CutsceneClip> &a, const Ref<CutsceneClip> &b) const {
		return a->get_start() < b->get_start();
	}
};

static std::vector<TimelineCore::Clip> _to_core(const Vector<Ref<CutsceneClip>> &p_clips) {
	std::vector<TimelineCore::Clip> out;
	for (const Ref<CutsceneClip> &c : p_clips) {
		TimelineCore::Clip k;
		k.track = c->get_track();
		k.start = c->get_start();
		k.duration = c->get_duration();
		out.push_back(k);
	}
	return out;
}

static std::vector<double> _points(const std::vector<TimelineCore::Clip> &p_core, int p_exclude, double p_playhead) {
	std::vector<double> extra;
	if (p_playhead >= 0.0) {
		extra.push_back(p_playhead);
	}
	return TimelineCore::snap_points(p_core, p_exclude, extra);
}

void CutsceneTimeline::_on_clip_changed() {
	emit_changed();
}

void CutsceneTimeline::_connect_clip(const Ref<CutsceneClip> &p_clip) {
	if (p_clip.is_valid()) {
		p_clip->connect_changed(callable_mp(this, &CutsceneTimeline::_on_clip_changed));
	}
}

void CutsceneTimeline::_disconnect_clip(const Ref<CutsceneClip> &p_clip) {
	if (p_clip.is_valid()) {
		p_clip->disconnect_changed(callable_mp(this, &CutsceneTimeline::_on_clip_changed));
	}
}

// Copies edited times back into the clips without firing a change signal per clip.
void CutsceneTimeline::_apply(const void *p_core_clips) {
	const std::vector<TimelineCore::Clip> &core = *(const std::vector<TimelineCore::Clip> *)p_core_clips;
	for (int i = 0; i < clips.size() && i < (int)core.size(); i++) {
		Ref<CutsceneClip> c = clips[i];
		_disconnect_clip(c);
		c->set_track(core[i].track);
		c->set_start(core[i].start);
		c->set_duration(core[i].duration);
		_connect_clip(c);
	}
}

void CutsceneTimeline::set_clips(const Array &p_clips) {
	for (const Ref<CutsceneClip> &c : clips) {
		_disconnect_clip(c);
	}
	clips.clear();
	for (int i = 0; i < p_clips.size(); i++) {
		Ref<CutsceneClip> c = p_clips[i];
		if (c.is_valid()) {
			clips.push_back(c);
			_connect_clip(c);
		}
	}
	emit_changed();
}

Array CutsceneTimeline::get_clips() const {
	Array out;
	for (const Ref<CutsceneClip> &c : clips) {
		out.push_back(c);
	}
	return out;
}

void CutsceneTimeline::set_min_tracks(int p_tracks) {
	min_tracks = CLAMP(p_tracks, 1, 32);
	emit_changed();
}

int CutsceneTimeline::add_clip(const Ref<CutsceneClip> &p_clip) {
	ERR_FAIL_COND_V(p_clip.is_null(), -1);
	clips.push_back(p_clip);
	_connect_clip(p_clip);
	// Keep the invariant "no overlaps on a track": slide the new clip to the nearest free slot.
	std::vector<TimelineCore::Clip> core = _to_core(clips);
	const int idx = (int)core.size() - 1;
	core[idx].start = TimelineCore::find_free_start(core, idx, core[idx].track, core[idx].start, core[idx].duration);
	_apply(&core);
	emit_changed();
	return idx;
}

void CutsceneTimeline::remove_clip(int p_index) {
	ERR_FAIL_INDEX(p_index, clips.size());
	_disconnect_clip(clips[p_index]);
	clips.remove_at(p_index);
	emit_changed();
}

Ref<CutsceneClip> CutsceneTimeline::get_clip(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, clips.size(), Ref<CutsceneClip>());
	return clips[p_index];
}

int CutsceneTimeline::get_track_count() const {
	int n = min_tracks;
	for (const Ref<CutsceneClip> &c : clips) {
		n = MAX(n, c->get_track() + 1);
	}
	return n;
}

double CutsceneTimeline::get_duration() const {
	double d = 0.0;
	for (const Ref<CutsceneClip> &c : clips) {
		d = MAX(d, c->get_end());
	}
	return d;
}

Array CutsceneTimeline::get_clips_at(double p_time) const {
	Array out;
	for (const Ref<CutsceneClip> &c : clips) {
		if (p_time >= c->get_start() && p_time < c->get_end()) {
			out.push_back(c);
		}
	}
	return out;
}

double CutsceneTimeline::move_clip(int p_index, double p_start, int p_track, double p_snap_threshold, double p_playhead) {
	ERR_FAIL_INDEX_V(p_index, clips.size(), 0.0);
	std::vector<TimelineCore::Clip> core = _to_core(clips);
	const double s = TimelineCore::move_clip(core, p_index, p_start, p_track, _points(core, p_index, p_playhead), p_snap_threshold);
	_apply(&core);
	emit_changed();
	return s;
}

double CutsceneTimeline::trim_clip_start(int p_index, double p_start, double p_snap_threshold, double p_playhead) {
	ERR_FAIL_INDEX_V(p_index, clips.size(), 0.0);
	std::vector<TimelineCore::Clip> core = _to_core(clips);
	const double moved = TimelineCore::trim_start(core, p_index, p_start, _points(core, p_index, p_playhead), p_snap_threshold);
	_apply(&core);
	if (clips[p_index]->get_kind() == CutsceneClip::KIND_AUDIO) {
		// Trimming the front of an audio clip skips into the sound instead of shifting it.
		clips.write[p_index]->set_audio_offset(MAX(0.0, clips[p_index]->get_audio_offset() + moved));
	}
	emit_changed();
	return moved;
}

void CutsceneTimeline::trim_clip_end(int p_index, double p_end, double p_snap_threshold, double p_playhead) {
	ERR_FAIL_INDEX(p_index, clips.size());
	std::vector<TimelineCore::Clip> core = _to_core(clips);
	TimelineCore::trim_end(core, p_index, p_end, _points(core, p_index, p_playhead), p_snap_threshold);
	_apply(&core);
	emit_changed();
}

int CutsceneTimeline::split_clip(int p_index, double p_time) {
	ERR_FAIL_INDEX_V(p_index, clips.size(), -1);
	std::vector<TimelineCore::Clip> core = _to_core(clips);
	const int n = TimelineCore::split_clip(core, p_index, p_time);
	if (n < 0) {
		return -1;
	}
	Ref<CutsceneClip> first = clips[p_index];
	Ref<CutsceneClip> second = first->duplicate();
	clips.push_back(second);
	_connect_clip(second);
	_apply(&core);
	if (second->get_kind() == CutsceneClip::KIND_AUDIO) {
		second->set_audio_offset(second->get_audio_offset() + (p_time - first->get_start()));
	}
	emit_changed();
	return n;
}

int CutsceneTimeline::duplicate_clip(int p_index) {
	ERR_FAIL_INDEX_V(p_index, clips.size(), -1);
	std::vector<TimelineCore::Clip> core = _to_core(clips);
	const int n = TimelineCore::duplicate_clip(core, p_index);
	Ref<CutsceneClip> copy = clips[p_index]->duplicate();
	clips.push_back(copy);
	_connect_clip(copy);
	_apply(&core);
	emit_changed();
	return n;
}

void CutsceneTimeline::ripple_delete_clip(int p_index) {
	ERR_FAIL_INDEX(p_index, clips.size());
	std::vector<TimelineCore::Clip> core = _to_core(clips);
	TimelineCore::ripple_delete(core, p_index);
	_disconnect_clip(clips[p_index]);
	clips.remove_at(p_index);
	_apply(&core);
	emit_changed();
}

// Deep copy of the clip list. Undo/redo stores these so later edits never alter stored states.
Array CutsceneTimeline::create_snapshot() const {
	Array out;
	for (const Ref<CutsceneClip> &c : clips) {
		out.push_back(c->duplicate());
	}
	return out;
}

void CutsceneTimeline::restore_snapshot(const Array &p_snapshot) {
	Array copy;
	for (int i = 0; i < p_snapshot.size(); i++) {
		const Ref<CutsceneClip> c = p_snapshot[i];
		if (c.is_valid()) {
			copy.push_back(c->duplicate());
		}
	}
	set_clips(copy);
}

Ref<Animation> CutsceneTimeline::compile() const {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(MAX(get_duration(), 0.05));

	// Process in start order so a later clip wins when two touch the same moment.
	Vector<Ref<CutsceneClip>> sorted = clips;
	sorted.sort_custom<CutsceneClipStartLess>();

	HashMap<String, int> value_tracks, method_tracks, audio_tracks;
	auto get_track = [&](HashMap<String, int> &p_map, const String &p_key, Animation::TrackType p_type, const NodePath &p_path) {
		HashMap<String, int>::Iterator it = p_map.find(p_key);
		if (it) {
			return it->value;
		}
		const int t = anim->add_track(p_type);
		anim->track_set_path(t, p_path);
		p_map[p_key] = t;
		return t;
	};

	for (const Ref<CutsceneClip> &c : sorted) {
		const double s = c->get_start(), e = c->get_end();
		switch (c->get_kind()) {
			case CutsceneClip::KIND_PROPERTY: {
				if (c->get_property_name() == StringName() || c->get_from_value().get_type() == Variant::NIL || c->get_to_value().get_type() == Variant::NIL) {
					break; // Incomplete clip: validate() reports it.
				}
				const NodePath path = NodePath(String(c->get_target()) + ":" + String(c->get_property_name()));
				const int t = get_track(value_tracks, String(path), Animation::TYPE_VALUE, path);
				anim->track_set_interpolation_type(t, Animation::INTERPOLATION_LINEAR);
				double ks = s;
				if (anim->track_find_key(t, ks, Animation::FIND_MODE_APPROX) != -1) {
					ks += 0.0001; // Back-to-back clips: don't overwrite the previous clip's final value.
				}
				anim->track_insert_key(t, ks, c->get_from_value(), c->get_easing_exponent());
				anim->track_insert_key(t, e, c->get_to_value());
			} break;
			case CutsceneClip::KIND_TEXT: {
				const StringName prop = c->get_property_name() == StringName() ? StringName("text") : c->get_property_name();
				const NodePath path = NodePath(String(c->get_target()) + ":" + String(prop));
				const int t = get_track(value_tracks, String(path), Animation::TYPE_VALUE, path);
				anim->value_track_set_update_mode(t, Animation::UPDATE_DISCRETE);
				anim->track_insert_key(t, s, c->get_text());
				anim->track_insert_key(t, e, String());
			} break;
			case CutsceneClip::KIND_AUDIO: {
				if (c->get_audio().is_null()) {
					break;
				}
				const int t = get_track(audio_tracks, String(c->get_target()), Animation::TYPE_AUDIO, c->get_target());
				const double stream_len = c->get_audio()->get_length();
				double end_offset = 0.0;
				if (stream_len > 0.0 && c->get_audio_offset() + c->get_duration() < stream_len) {
					end_offset = stream_len - c->get_audio_offset() - c->get_duration();
				}
				anim->audio_track_insert_key(t, s, c->get_audio(), c->get_audio_offset(), end_offset);
			} break;
			case CutsceneClip::KIND_CAMERA_CUT:
			case CutsceneClip::KIND_CALL:
			case CutsceneClip::KIND_ANIMATION: {
				const int t = get_track(method_tracks, String(c->get_target()), Animation::TYPE_METHOD, c->get_target());
				Dictionary key;
				Array args;
				if (c->get_kind() == CutsceneClip::KIND_CAMERA_CUT) {
					key["method"] = "make_current";
				} else if (c->get_kind() == CutsceneClip::KIND_ANIMATION) {
					key["method"] = "play";
					args.push_back(c->get_animation_name());
				} else {
					if (c->get_method() == StringName()) {
						break;
					}
					key["method"] = c->get_method();
					args = c->get_args();
				}
				key["args"] = args;
				anim->track_insert_key(t, s, key);
			} break;
		}
	}
	return anim;
}

PackedStringArray CutsceneTimeline::validate(Node *p_root) const {
	PackedStringArray out;
	for (int i = 0; i < clips.size(); i++) {
		const Ref<CutsceneClip> &c = clips[i];
		const String name = vformat("Clip %d (%s)", i + 1, c->get_display_label());
		if (c->get_target().is_empty() && c->get_kind() != CutsceneClip::KIND_CAMERA_CUT) {
			out.push_back(name + ": no target node set.");
			continue;
		}
		if (!p_root) {
			continue;
		}
		Node *n = p_root->get_node_or_null(c->get_target());
		if (!n) {
			out.push_back(vformat("%s: node '%s' was not found.", name, String(c->get_target())));
			continue;
		}
		if (c->get_kind() == CutsceneClip::KIND_PROPERTY) {
			if (c->get_from_value().get_type() == Variant::NIL || c->get_to_value().get_type() == Variant::NIL) {
				out.push_back(name + ": set both \"from value\" and \"to value\" (it is skipped until then).");
			}
			bool valid = false;
			n->get_indexed(NodePath(":" + String(c->get_property_name())).get_subnames(), &valid);
			if (!valid) {
				out.push_back(vformat("%s: '%s' has no property '%s'.", name, n->get_name(), c->get_property_name()));
			}
		}
		if (c->get_kind() == CutsceneClip::KIND_CALL && !n->has_method(c->get_method())) {
			out.push_back(vformat("%s: '%s' has no method '%s'.", name, n->get_name(), c->get_method()));
		}
	}
	return out;
}

void CutsceneTimeline::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_clips", "clips"), &CutsceneTimeline::set_clips);
	ClassDB::bind_method(D_METHOD("get_clips"), &CutsceneTimeline::get_clips);
	ClassDB::bind_method(D_METHOD("set_min_tracks", "tracks"), &CutsceneTimeline::set_min_tracks);
	ClassDB::bind_method(D_METHOD("get_min_tracks"), &CutsceneTimeline::get_min_tracks);
	ClassDB::bind_method(D_METHOD("add_clip", "clip"), &CutsceneTimeline::add_clip);
	ClassDB::bind_method(D_METHOD("remove_clip", "index"), &CutsceneTimeline::remove_clip);
	ClassDB::bind_method(D_METHOD("get_clip_count"), &CutsceneTimeline::get_clip_count);
	ClassDB::bind_method(D_METHOD("get_clip", "index"), &CutsceneTimeline::get_clip);
	ClassDB::bind_method(D_METHOD("get_track_count"), &CutsceneTimeline::get_track_count);
	ClassDB::bind_method(D_METHOD("get_duration"), &CutsceneTimeline::get_duration);
	ClassDB::bind_method(D_METHOD("get_clips_at", "time"), &CutsceneTimeline::get_clips_at);
	ClassDB::bind_method(D_METHOD("move_clip", "index", "start", "track", "snap_threshold", "playhead"), &CutsceneTimeline::move_clip, DEFVAL(0.0), DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("trim_clip_start", "index", "start", "snap_threshold", "playhead"), &CutsceneTimeline::trim_clip_start, DEFVAL(0.0), DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("trim_clip_end", "index", "end", "snap_threshold", "playhead"), &CutsceneTimeline::trim_clip_end, DEFVAL(0.0), DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("split_clip", "index", "time"), &CutsceneTimeline::split_clip);
	ClassDB::bind_method(D_METHOD("duplicate_clip", "index"), &CutsceneTimeline::duplicate_clip);
	ClassDB::bind_method(D_METHOD("ripple_delete_clip", "index"), &CutsceneTimeline::ripple_delete_clip);
	ClassDB::bind_method(D_METHOD("create_snapshot"), &CutsceneTimeline::create_snapshot);
	ClassDB::bind_method(D_METHOD("restore_snapshot", "snapshot"), &CutsceneTimeline::restore_snapshot);
	ClassDB::bind_method(D_METHOD("compile"), &CutsceneTimeline::compile);
	ClassDB::bind_method(D_METHOD("validate", "root"), &CutsceneTimeline::validate);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "clips", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:CutsceneClip", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE), PROPERTY_USAGE_STORAGE), "set_clips", "get_clips");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "min_tracks", PROPERTY_HINT_RANGE, "1,32,1"), "set_min_tracks", "get_min_tracks");
}
