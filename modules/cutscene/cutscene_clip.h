/**************************************************************************/
/*  cutscene_clip.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "core/io/resource.h"
#include "core/object/class_db.h"
#include "scene/resources/audio/audio_stream.h"

class CutsceneClip : public Resource {
	GDCLASS(CutsceneClip, Resource);

public:
	enum Kind {
		KIND_PROPERTY,
		KIND_TEXT,
		KIND_AUDIO,
		KIND_CAMERA_CUT,
		KIND_CALL,
		KIND_ANIMATION,
	};

	enum Easing {
		EASING_LINEAR,
		EASING_IN,
		EASING_OUT,
		EASING_IN_OUT,
	};

private:
	Kind kind = KIND_PROPERTY;
	String label;
	int track = 0;
	double start = 0.0;
	double duration = 1.0;
	NodePath target;
	StringName property;
	Variant from_value;
	Variant to_value;
	Easing easing = EASING_IN_OUT;
	String text;
	Ref<AudioStream> audio;
	double audio_offset = 0.0;
	StringName method;
	Array args;
	StringName animation_name;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_kind(Kind p_kind);
	Kind get_kind() const { return kind; }
	void set_label(const String &p_label);
	String get_label() const { return label; }
	void set_track(int p_track);
	int get_track() const { return track; }
	void set_start(double p_start);
	double get_start() const { return start; }
	void set_duration(double p_duration);
	double get_duration() const { return duration; }
	double get_end() const { return start + duration; }
	void set_target(const NodePath &p_target);
	NodePath get_target() const { return target; }
	void set_property_name(const StringName &p_property);
	StringName get_property_name() const { return property; }
	void set_from_value(const Variant &p_value);
	Variant get_from_value() const { return from_value; }
	void set_to_value(const Variant &p_value);
	Variant get_to_value() const { return to_value; }
	void set_easing(Easing p_easing);
	Easing get_easing() const { return easing; }
	void set_text(const String &p_text);
	String get_text() const { return text; }
	void set_audio(const Ref<AudioStream> &p_audio);
	Ref<AudioStream> get_audio() const { return audio; }
	void set_audio_offset(double p_offset);
	double get_audio_offset() const { return audio_offset; }
	void set_method(const StringName &p_method);
	StringName get_method() const { return method; }
	void set_args(const Array &p_args);
	Array get_args() const { return args; }
	void set_animation_name(const StringName &p_name);
	StringName get_animation_name() const { return animation_name; }

	String get_display_label() const;
	double get_easing_exponent() const;
};

VARIANT_ENUM_CAST(CutsceneClip::Kind);
VARIANT_ENUM_CAST(CutsceneClip::Easing);
