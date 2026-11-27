/**************************************************************************/
/*  attribute_set.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "attribute_set.h"

double AttributeSet::_compute(const Attribute &p_attr) const {
	std::vector<FrameworkCore::Modifier> mods;
	mods.reserve(p_attr.mods.size());
	for (const Mod &m : p_attr.mods) {
		mods.push_back(m.mod);
	}
	double v = FrameworkCore::compute_attribute(p_attr.base, mods);
	if (p_attr.has_range) {
		v = CLAMP(v, p_attr.min_value, p_attr.max_value);
	}
	return v;
}

void AttributeSet::_refresh(const StringName &p_name, Attribute &r_attr) {
	const double old_value = r_attr.cached;
	r_attr.cached = _compute(r_attr);
	if (r_attr.cached != old_value) {
		emit_signal(SNAME("value_changed"), p_name, old_value, r_attr.cached);
	}
}

void AttributeSet::set_base(const StringName &p_attribute, double p_value) {
	ERR_FAIL_COND_MSG(p_attribute == StringName(), "AttributeSet: attribute name must not be empty.");
	HashMap<StringName, Attribute>::Iterator it = attributes.find(p_attribute);
	if (!it) {
		Attribute a;
		a.base = p_value;
		a.cached = p_value;
		attributes[p_attribute] = a;
		emit_signal(SNAME("value_changed"), p_attribute, 0.0, p_value);
		return;
	}
	it->value.base = p_value;
	_refresh(p_attribute, it->value);
}

double AttributeSet::get_base(const StringName &p_attribute) const {
	HashMap<StringName, Attribute>::ConstIterator it = attributes.find(p_attribute);
	return it ? it->value.base : 0.0;
}

double AttributeSet::get_value(const StringName &p_attribute) const {
	HashMap<StringName, Attribute>::ConstIterator it = attributes.find(p_attribute);
	return it ? it->value.cached : 0.0;
}

bool AttributeSet::has_attribute(const StringName &p_attribute) const {
	return attributes.has(p_attribute);
}

void AttributeSet::remove_attribute(const StringName &p_attribute) {
	attributes.erase(p_attribute);
}

TypedArray<StringName> AttributeSet::get_attribute_names() const {
	TypedArray<StringName> out;
	for (const KeyValue<StringName, Attribute> &kv : attributes) {
		out.push_back(kv.key);
	}
	out.sort();
	return out;
}

void AttributeSet::set_range(const StringName &p_attribute, double p_min, double p_max) {
	ERR_FAIL_COND_MSG(p_min > p_max, "AttributeSet: range minimum must not exceed maximum.");
	HashMap<StringName, Attribute>::Iterator it = attributes.find(p_attribute);
	ERR_FAIL_COND_MSG(!it, vformat("AttributeSet: unknown attribute '%s'; call set_base() first.", p_attribute));
	it->value.has_range = true;
	it->value.min_value = p_min;
	it->value.max_value = p_max;
	_refresh(p_attribute, it->value);
}

void AttributeSet::clear_range(const StringName &p_attribute) {
	HashMap<StringName, Attribute>::Iterator it = attributes.find(p_attribute);
	if (it) {
		it->value.has_range = false;
		_refresh(p_attribute, it->value);
	}
}

void AttributeSet::add_modifier(const StringName &p_attribute, const StringName &p_source, ModifierType p_type, double p_value, double p_duration) {
	HashMap<StringName, Attribute>::Iterator it = attributes.find(p_attribute);
	ERR_FAIL_COND_MSG(!it, vformat("AttributeSet: unknown attribute '%s'; call set_base() first.", p_attribute));
	Mod m;
	m.source = p_source;
	m.mod.type = p_type;
	m.mod.value = p_value;
	m.remaining = p_duration > 0.0 ? p_duration : 0.0;
	it->value.mods.push_back(m);
	_refresh(p_attribute, it->value);
}

int AttributeSet::remove_modifiers_from(const StringName &p_source) {
	int removed = 0;
	for (KeyValue<StringName, Attribute> &kv : attributes) {
		Vector<Mod> kept;
		for (const Mod &m : kv.value.mods) {
			if (m.source == p_source) {
				removed++;
			} else {
				kept.push_back(m);
			}
		}
		if (kept.size() != kv.value.mods.size()) {
			kv.value.mods = kept;
			_refresh(kv.key, kv.value);
		}
	}
	return removed;
}

void AttributeSet::clear_modifiers(const StringName &p_attribute) {
	for (KeyValue<StringName, Attribute> &kv : attributes) {
		if (p_attribute != StringName() && kv.key != p_attribute) {
			continue;
		}
		if (!kv.value.mods.is_empty()) {
			kv.value.mods.clear();
			_refresh(kv.key, kv.value);
		}
	}
}

int AttributeSet::get_modifier_count(const StringName &p_attribute) const {
	HashMap<StringName, Attribute>::ConstIterator it = attributes.find(p_attribute);
	return it ? it->value.mods.size() : 0;
}

void AttributeSet::tick(double p_delta) {
	if (p_delta <= 0.0) {
		return;
	}
	for (KeyValue<StringName, Attribute> &kv : attributes) {
		bool changed = false;
		Vector<Mod> kept;
		for (Mod m : kv.value.mods) {
			if (m.remaining > 0.0) {
				m.remaining -= p_delta;
				if (m.remaining <= 0.0) {
					changed = true;
					continue; // Expired.
				}
			}
			kept.push_back(m);
		}
		if (changed) {
			kv.value.mods = kept;
			_refresh(kv.key, kv.value);
		}
	}
}

Dictionary AttributeSet::to_dictionary() const {
	Dictionary out;
	for (const KeyValue<StringName, Attribute> &kv : attributes) {
		Dictionary a;
		a["base"] = kv.value.base;
		if (kv.value.has_range) {
			a["min"] = kv.value.min_value;
			a["max"] = kv.value.max_value;
		}
		out[String(kv.key)] = a;
	}
	return out;
}

void AttributeSet::from_dictionary(const Dictionary &p_data) {
	attributes.clear();
	for (const KeyValue<Variant, Variant> &kv : p_data) {
		if (kv.key.get_type() != Variant::STRING && kv.key.get_type() != Variant::STRING_NAME) {
			continue;
		}
		const Dictionary a = kv.value;
		Attribute attr;
		attr.base = a.get("base", 0.0);
		if (a.has("min") && a.has("max")) {
			attr.has_range = true;
			attr.min_value = a["min"];
			attr.max_value = a["max"];
			if (attr.min_value > attr.max_value) {
				attr.has_range = false;
			}
		}
		attr.cached = _compute(attr);
		attributes[StringName(String(kv.key))] = attr;
	}
}

void AttributeSet::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_base", "attribute", "value"), &AttributeSet::set_base);
	ClassDB::bind_method(D_METHOD("get_base", "attribute"), &AttributeSet::get_base);
	ClassDB::bind_method(D_METHOD("get_value", "attribute"), &AttributeSet::get_value);
	ClassDB::bind_method(D_METHOD("has_attribute", "attribute"), &AttributeSet::has_attribute);
	ClassDB::bind_method(D_METHOD("remove_attribute", "attribute"), &AttributeSet::remove_attribute);
	ClassDB::bind_method(D_METHOD("get_attribute_names"), &AttributeSet::get_attribute_names);
	ClassDB::bind_method(D_METHOD("set_range", "attribute", "min_value", "max_value"), &AttributeSet::set_range);
	ClassDB::bind_method(D_METHOD("clear_range", "attribute"), &AttributeSet::clear_range);
	ClassDB::bind_method(D_METHOD("add_modifier", "attribute", "source", "type", "value", "duration"), &AttributeSet::add_modifier, DEFVAL(0.0));
	ClassDB::bind_method(D_METHOD("remove_modifiers_from", "source"), &AttributeSet::remove_modifiers_from);
	ClassDB::bind_method(D_METHOD("clear_modifiers", "attribute"), &AttributeSet::clear_modifiers, DEFVAL(StringName()));
	ClassDB::bind_method(D_METHOD("get_modifier_count", "attribute"), &AttributeSet::get_modifier_count);
	ClassDB::bind_method(D_METHOD("tick", "delta"), &AttributeSet::tick);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &AttributeSet::to_dictionary);
	ClassDB::bind_method(D_METHOD("from_dictionary", "data"), &AttributeSet::from_dictionary);

	ADD_SIGNAL(MethodInfo("value_changed", PropertyInfo(Variant::STRING_NAME, "attribute"), PropertyInfo(Variant::FLOAT, "old_value"), PropertyInfo(Variant::FLOAT, "new_value")));

	BIND_ENUM_CONSTANT(MODIFIER_ADD);
	BIND_ENUM_CONSTANT(MODIFIER_PERCENT_ADD);
	BIND_ENUM_CONSTANT(MODIFIER_MULTIPLY);
	BIND_ENUM_CONSTANT(MODIFIER_OVERRIDE);
}
