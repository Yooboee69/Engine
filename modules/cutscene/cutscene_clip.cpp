/**************************************************************************/
/*  cutscene_clip.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "cutscene_clip.h"

void CutsceneClip::set_kind(Kind p_kind) {
	kind = p_kind;
	notify_property_list_changed();
	emit_changed();
}
void CutsceneClip::set_label(const String &p_label) {
	label = p_label;
	emit_changed();
}
void CutsceneClip::set_track(int p_track) {
	track = MAX(0, p_track);
	emit_changed();
}
void CutsceneClip::set_start(double p_start) {
	start = MAX(0.0, p_start);
	emit_changed();
}
void CutsceneClip::set_duration(double p_duration) {
	duration = MAX(0.05, p_duration);
	emit_changed();
}
void CutsceneClip::set_target(const NodePath &p_target) {
	target = p_target;
	emit_changed();
}
void CutsceneClip::set_property_name(const StringName &p_property) {
	property = p_property;
	emit_changed();
}
void CutsceneClip::set_from_value(const Variant &p_value) {
	from_value = p_value;
	emit_changed();
}
void CutsceneClip::set_to_value(const Variant &p_value) {
	to_value = p_value;
	emit_changed();
}
void CutsceneClip::set_easing(Easing p_easing) {
	easing = p_easing;
	emit_changed();
}
void CutsceneClip::set_text(const String &p_text) {
	text = p_text;
	emit_changed();
}
void CutsceneClip::set_audio(const Ref<AudioStream> &p_audio) {
	audio = p_audio;
	emit_changed();
}
void CutsceneClip::set_audio_offset(double p_offset) {
	audio_offset = MAX(0.0, p_offset);
	emit_changed();
}
void CutsceneClip::set_method(const StringName &p_method) {
	method = p_method;
	emit_changed();
}
void CutsceneClip::set_args(const Array &p_args) {
	args = p_args;
	emit_changed();
}
void CutsceneClip::set_animation_name(const StringName &p_name) {
	animation_name = p_name;
	emit_changed();
}

String CutsceneClip::get_display_label() const {
	if (!label.is_empty()) {
		return label;
	}
	switch (kind) {
		case KIND_PROPERTY:
			return property == StringName() ? String("Animate") : String(property);
		case KIND_TEXT:
			return text.is_empty() ? String("Text") : text.get_slice("\n", 0);
		case KIND_AUDIO:
			return audio.is_valid() && !audio->get_path().is_empty() ? audio->get_path().get_file() : String("Audio");
		case KIND_CAMERA_CUT:
			return "Camera cut";
		case KIND_CALL:
			return method == StringName() ? String("Call") : String(method) + "()";
		case KIND_ANIMATION:
			return animation_name == StringName() ? String("Animation") : String(animation_name);
	}
	return String();
}

// Exponent for Math::ease() as used by Animation keys: 1 = linear, >1 ease in, <1 ease out, <0 in-out.
double CutsceneClip::get_easing_exponent() const {
	switch (easing) {
		case EASING_LINEAR:
			return 1.0;
		case EASING_IN:
			return 2.0;
		case EASING_OUT:
			return 0.5;
		case EASING_IN_OUT:
			return -2.0;
	}
	return 1.0;
}

// Shows only the properties that matter for the clip's kind, so the inspector stays short.
void CutsceneClip::_validate_property(PropertyInfo &p_property) const {
	const String n = p_property.name;
	bool show = true;
	if (n == "property_name" || n == "from_value" || n == "to_value" || n == "easing") {
		show = (kind == KIND_PROPERTY) || (kind == KIND_TEXT && n == "property_name");
	} else if (n == "text") {
		show = kind == KIND_TEXT;
	} else if (n == "audio" || n == "audio_offset") {
		show = kind == KIND_AUDIO;
	} else if (n == "method" || n == "args") {
		show = kind == KIND_CALL;
	} else if (n == "animation_name") {
		show = kind == KIND_ANIMATION;
	}
	if (!show) {
		p_property.usage = PROPERTY_USAGE_STORAGE; // Still saved, just not shown.
	}
}

void CutsceneClip::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &CutsceneClip::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &CutsceneClip::get_kind);
	ClassDB::bind_method(D_METHOD("set_label", "label"), &CutsceneClip::set_label);
	ClassDB::bind_method(D_METHOD("get_label"), &CutsceneClip::get_label);
	ClassDB::bind_method(D_METHOD("set_track", "track"), &CutsceneClip::set_track);
	ClassDB::bind_method(D_METHOD("get_track"), &CutsceneClip::get_track);
	ClassDB::bind_method(D_METHOD("set_start", "start"), &CutsceneClip::set_start);
	ClassDB::bind_method(D_METHOD("get_start"), &CutsceneClip::get_start);
	ClassDB::bind_method(D_METHOD("set_duration", "duration"), &CutsceneClip::set_duration);
	ClassDB::bind_method(D_METHOD("get_duration"), &CutsceneClip::get_duration);
	ClassDB::bind_method(D_METHOD("get_end"), &CutsceneClip::get_end);
	ClassDB::bind_method(D_METHOD("set_target", "target"), &CutsceneClip::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &CutsceneClip::get_target);
	ClassDB::bind_method(D_METHOD("set_property_name", "property"), &CutsceneClip::set_property_name);
	ClassDB::bind_method(D_METHOD("get_property_name"), &CutsceneClip::get_property_name);
	ClassDB::bind_method(D_METHOD("set_from_value", "value"), &CutsceneClip::set_from_value);
	ClassDB::bind_method(D_METHOD("get_from_value"), &CutsceneClip::get_from_value);
	ClassDB::bind_method(D_METHOD("set_to_value", "value"), &CutsceneClip::set_to_value);
	ClassDB::bind_method(D_METHOD("get_to_value"), &CutsceneClip::get_to_value);
	ClassDB::bind_method(D_METHOD("set_easing", "easing"), &CutsceneClip::set_easing);
	ClassDB::bind_method(D_METHOD("get_easing"), &CutsceneClip::get_easing);
	ClassDB::bind_method(D_METHOD("set_text", "text"), &CutsceneClip::set_text);
	ClassDB::bind_method(D_METHOD("get_text"), &CutsceneClip::get_text);
	ClassDB::bind_method(D_METHOD("set_audio", "audio"), &CutsceneClip::set_audio);
	ClassDB::bind_method(D_METHOD("get_audio"), &CutsceneClip::get_audio);
	ClassDB::bind_method(D_METHOD("set_audio_offset", "offset"), &CutsceneClip::set_audio_offset);
	ClassDB::bind_method(D_METHOD("get_audio_offset"), &CutsceneClip::get_audio_offset);
	ClassDB::bind_method(D_METHOD("set_method", "method"), &CutsceneClip::set_method);
	ClassDB::bind_method(D_METHOD("get_method"), &CutsceneClip::get_method);
	ClassDB::bind_method(D_METHOD("set_args", "args"), &CutsceneClip::set_args);
	ClassDB::bind_method(D_METHOD("get_args"), &CutsceneClip::get_args);
	ClassDB::bind_method(D_METHOD("set_animation_name", "name"), &CutsceneClip::set_animation_name);
	ClassDB::bind_method(D_METHOD("get_animation_name"), &CutsceneClip::get_animation_name);
	ClassDB::bind_method(D_METHOD("get_display_label"), &CutsceneClip::get_display_label);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Animate Property,Text / Subtitle,Audio,Camera Cut,Call Method,Play Animation"), "set_kind", "get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "label"), "set_label", "get_label");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "track", PROPERTY_HINT_RANGE, "0,31,1"), "set_track", "get_track");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "start", PROPERTY_HINT_RANGE, "0,3600,0.01,or_greater,suffix:s"), "set_start", "get_start");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "duration", PROPERTY_HINT_RANGE, "0.05,3600,0.01,or_greater,suffix:s"), "set_duration", "get_duration");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "property_name"), "set_property_name", "get_property_name");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "from_value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT), "set_from_value", "get_from_value");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "to_value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT), "set_to_value", "get_to_value");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "easing", PROPERTY_HINT_ENUM, "Linear,Ease In,Ease Out,Ease In-Out"), "set_easing", "get_easing");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", PROPERTY_HINT_MULTILINE_TEXT), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "audio", PROPERTY_HINT_RESOURCE_TYPE, "AudioStream"), "set_audio", "get_audio");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "audio_offset", PROPERTY_HINT_RANGE, "0,3600,0.01,or_greater,suffix:s"), "set_audio_offset", "get_audio_offset");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "method"), "set_method", "get_method");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "args"), "set_args", "get_args");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "animation_name"), "set_animation_name", "get_animation_name");

	BIND_ENUM_CONSTANT(KIND_PROPERTY);
	BIND_ENUM_CONSTANT(KIND_TEXT);
	BIND_ENUM_CONSTANT(KIND_AUDIO);
	BIND_ENUM_CONSTANT(KIND_CAMERA_CUT);
	BIND_ENUM_CONSTANT(KIND_CALL);
	BIND_ENUM_CONSTANT(KIND_ANIMATION);
	BIND_ENUM_CONSTANT(EASING_LINEAR);
	BIND_ENUM_CONSTANT(EASING_IN);
	BIND_ENUM_CONSTANT(EASING_OUT);
	BIND_ENUM_CONSTANT(EASING_IN_OUT);
}
