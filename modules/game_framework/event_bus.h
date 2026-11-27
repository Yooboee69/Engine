/**************************************************************************/
/*  event_bus.h                                                           */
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
#include "core/templates/hash_map.h"
#include "core/variant/callable.h"
#include "core/variant/typed_array.h"

class EventBus : public Object {
	GDCLASS(EventBus, Object);

	struct Subscription {
		Callable callable;
		bool one_shot = false;
	};

	HashMap<StringName, Vector<Subscription>> subscriptions;
	static EventBus *singleton;

protected:
	static void _bind_methods();

public:
	static EventBus *get_singleton() { return singleton; }

	void subscribe(const StringName &p_event, const Callable &p_callable, bool p_one_shot = false);
	void unsubscribe(const StringName &p_event, const Callable &p_callable);
	int unsubscribe_object(Object *p_object);
	int publish(const StringName &p_event, const Array &p_args = Array());
	bool has_subscribers(const StringName &p_event) const;
	int get_subscriber_count(const StringName &p_event) const;
	TypedArray<StringName> get_events() const;
	void clear(const StringName &p_event = StringName());

	EventBus();
	~EventBus();
};
