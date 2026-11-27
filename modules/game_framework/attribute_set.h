/**************************************************************************/
/*  attribute_set.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "framework_core.h"

#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"
#include "core/variant/typed_array.h"

class AttributeSet : public RefCounted {
	GDCLASS(AttributeSet, RefCounted);

public:
	enum ModifierType {
		MODIFIER_ADD = FrameworkCore::MOD_ADD,
		MODIFIER_PERCENT_ADD = FrameworkCore::MOD_PERCENT_ADD,
		MODIFIER_MULTIPLY = FrameworkCore::MOD_MULTIPLY,
		MODIFIER_OVERRIDE = FrameworkCore::MOD_OVERRIDE,
	};

private:
	struct Mod {
		StringName source;
		FrameworkCore::Modifier mod;
		double remaining = 0.0; // <= 0 means permanent.
	};

	struct Attribute {
		double base = 0.0;
		bool has_range = false;
		double min_value = 0.0;
		double max_value = 0.0;
		double cached = 0.0;
		Vector<Mod> mods;
	};

	HashMap<StringName, Attribute> attributes;

	double _compute(const Attribute &p_attr) const;
	void _refresh(const StringName &p_name, Attribute &r_attr);

protected:
	static void _bind_methods();

public:
	void set_base(const StringName &p_attribute, double p_value);
	double get_base(const StringName &p_attribute) const;
	double get_value(const StringName &p_attribute) const;
	bool has_attribute(const StringName &p_attribute) const;
	void remove_attribute(const StringName &p_attribute);
	TypedArray<StringName> get_attribute_names() const;
	void set_range(const StringName &p_attribute, double p_min, double p_max);
	void clear_range(const StringName &p_attribute);

	void add_modifier(const StringName &p_attribute, const StringName &p_source, ModifierType p_type, double p_value, double p_duration = 0.0);
	int remove_modifiers_from(const StringName &p_source);
	void clear_modifiers(const StringName &p_attribute = StringName());
	int get_modifier_count(const StringName &p_attribute) const;
	void tick(double p_delta);

	Dictionary to_dictionary() const;
	void from_dictionary(const Dictionary &p_data);
};

VARIANT_ENUM_CAST(AttributeSet::ModifierType);
