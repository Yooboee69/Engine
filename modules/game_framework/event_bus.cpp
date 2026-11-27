/**************************************************************************/
/*  event_bus.cpp                                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "event_bus.h"

EventBus *EventBus::singleton = nullptr;

void EventBus::subscribe(const StringName &p_event, const Callable &p_callable, bool p_one_shot) {
	ERR_FAIL_COND_MSG(p_event == StringName(), "EventBus: event name must not be empty.");
	ERR_FAIL_COND_MSG(p_callable.is_null(), "EventBus: cannot subscribe a null Callable.");
	Vector<Subscription> &list = subscriptions[p_event];
	for (const Subscription &s : list) {
		if (s.callable == p_callable) {
			return; // Already subscribed; keep the original order and one-shot flag.
		}
	}
	Subscription sub;
	sub.callable = p_callable;
	sub.one_shot = p_one_shot;
	list.push_back(sub);
}

void EventBus::unsubscribe(const StringName &p_event, const Callable &p_callable) {
	HashMap<StringName, Vector<Subscription>>::Iterator it = subscriptions.find(p_event);
	if (!it) {
		return;
	}
	Vector<Subscription> &list = it->value;
	for (int i = 0; i < list.size(); i++) {
		if (list[i].callable == p_callable) {
			list.remove_at(i);
			break;
		}
	}
	if (list.is_empty()) {
		subscriptions.remove(it);
	}
}

int EventBus::unsubscribe_object(Object *p_object) {
	ERR_FAIL_NULL_V(p_object, 0);
	const ObjectID id = p_object->get_instance_id();
	int removed = 0;
	Vector<StringName> empty_events;
	for (KeyValue<StringName, Vector<Subscription>> &kv : subscriptions) {
		Vector<Subscription> kept;
		for (const Subscription &s : kv.value) {
			if (s.callable.get_object_id() == id) {
				removed++;
			} else {
				kept.push_back(s);
			}
		}
		kv.value = kept;
		if (kept.is_empty()) {
			empty_events.push_back(kv.key);
		}
	}
	for (const StringName &e : empty_events) {
		subscriptions.erase(e);
	}
	return removed;
}

int EventBus::publish(const StringName &p_event, const Array &p_args) {
	HashMap<StringName, Vector<Subscription>>::Iterator it = subscriptions.find(p_event);
	int called = 0;
	if (it) {
		// Work on a copy so listeners may (un)subscribe or publish from inside their callbacks.
		const Vector<Subscription> snapshot = it->value;
		for (const Subscription &s : snapshot) {
			if (!s.callable.is_valid()) {
				unsubscribe(p_event, s.callable); // Its object was freed.
				continue;
			}
			if (s.one_shot) {
				unsubscribe(p_event, s.callable);
			}
			s.callable.callv(p_args);
			called++;
		}
	}
	emit_signal(SNAME("event_published"), p_event, p_args);
	return called;
}

bool EventBus::has_subscribers(const StringName &p_event) const {
	return get_subscriber_count(p_event) > 0;
}

int EventBus::get_subscriber_count(const StringName &p_event) const {
	HashMap<StringName, Vector<Subscription>>::ConstIterator it = subscriptions.find(p_event);
	return it ? it->value.size() : 0;
}

TypedArray<StringName> EventBus::get_events() const {
	TypedArray<StringName> out;
	for (const KeyValue<StringName, Vector<Subscription>> &kv : subscriptions) {
		out.push_back(kv.key);
	}
	out.sort();
	return out;
}

void EventBus::clear(const StringName &p_event) {
	if (p_event == StringName()) {
		subscriptions.clear();
	} else {
		subscriptions.erase(p_event);
	}
}

void EventBus::_bind_methods() {
	ClassDB::bind_method(D_METHOD("subscribe", "event", "callable", "one_shot"), &EventBus::subscribe, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("unsubscribe", "event", "callable"), &EventBus::unsubscribe);
	ClassDB::bind_method(D_METHOD("unsubscribe_object", "object"), &EventBus::unsubscribe_object);
	ClassDB::bind_method(D_METHOD("publish", "event", "args"), &EventBus::publish, DEFVAL(Array()));
	ClassDB::bind_method(D_METHOD("has_subscribers", "event"), &EventBus::has_subscribers);
	ClassDB::bind_method(D_METHOD("get_subscriber_count", "event"), &EventBus::get_subscriber_count);
	ClassDB::bind_method(D_METHOD("get_events"), &EventBus::get_events);
	ClassDB::bind_method(D_METHOD("clear", "event"), &EventBus::clear, DEFVAL(StringName()));

	ADD_SIGNAL(MethodInfo("event_published", PropertyInfo(Variant::STRING_NAME, "event"), PropertyInfo(Variant::ARRAY, "args")));
}

EventBus::EventBus() {
	singleton = this;
}

EventBus::~EventBus() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
