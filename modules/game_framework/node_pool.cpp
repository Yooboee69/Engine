/**************************************************************************/
/*  node_pool.cpp                                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "node_pool.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "scene/3d/node_3d.h"
#include "scene/main/canvas_item.h"
#include "scene/main/scene_tree.h"

static const char *META_PROCESS_MODE = "_vx_pool_process_mode";

static void _set_node_visible(Node *p_node, bool p_visible) {
	if (CanvasItem *ci = Object::cast_to<CanvasItem>(p_node)) {
		ci->set_visible(p_visible);
	} else if (Node3D *n3 = Object::cast_to<Node3D>(p_node)) {
		n3->set_visible(p_visible);
	}
}

void NodePool::set_scene(const Ref<PackedScene> &p_scene) {
	scene = p_scene;
}

void NodePool::set_initial_size(int p_size) {
	initial_size = MAX(0, p_size);
}

void NodePool::set_max_idle(int p_max) {
	max_idle = MAX(0, p_max);
}

Node *NodePool::_instantiate() {
	ERR_FAIL_COND_V_MSG(scene.is_null(), nullptr, "NodePool: 'scene' is not set.");
	Node *n = scene->instantiate();
	ERR_FAIL_NULL_V_MSG(n, nullptr, "NodePool: failed to instantiate the scene.");
	n->set_meta(META_PROCESS_MODE, (int)n->get_process_mode());
	return n;
}

void NodePool::_park(Node *p_node) {
	if (p_node->get_parent()) {
		p_node->get_parent()->remove_child(p_node);
	}
	p_node->set_process_mode(PROCESS_MODE_DISABLED);
	_set_node_visible(p_node, false);
	add_child(p_node);
	idle.push_back(p_node->get_instance_id());
	idle_set.insert(p_node->get_instance_id());
}

void NodePool::prewarm(int p_count) {
	ERR_FAIL_COND_MSG(!is_inside_tree(), "NodePool: prewarm() requires the pool to be inside the scene tree.");
	for (int i = 0; i < p_count; i++) {
		Node *n = _instantiate();
		if (!n) {
			return;
		}
		_park(n);
	}
}

Node *NodePool::_resolve_parent(Node *p_requested) const {
	if (p_requested) {
		return p_requested;
	}
	if (!spawn_parent_path.is_empty()) {
		if (Node *n = get_node_or_null(spawn_parent_path)) {
			return n;
		}
	}
	return get_parent() ? get_parent() : const_cast<NodePool *>(this);
}

Node *NodePool::acquire(Node *p_parent) {
	ERR_FAIL_COND_V_MSG(!is_inside_tree(), nullptr, "NodePool: acquire() requires the pool to be inside the scene tree.");
	Node *node = nullptr;
	while (!idle.is_empty() && !node) {
		const ObjectID id = idle[idle.size() - 1];
		idle.resize(idle.size() - 1);
		idle_set.erase(id);
		node = Object::cast_to<Node>(ObjectDB::get_instance(id)); // Null if somebody freed it meanwhile.
	}
	if (!node) {
		node = _instantiate();
		ERR_FAIL_NULL_V(node, nullptr);
	} else if (node->get_parent()) {
		node->get_parent()->remove_child(node);
	}
	Node *parent = _resolve_parent(p_parent);
	parent->add_child(node);
	if (node->has_meta(META_PROCESS_MODE)) {
		node->set_process_mode((ProcessMode)(int)node->get_meta(META_PROCESS_MODE));
	}
	_set_node_visible(node, true);
	active.insert(node->get_instance_id());
	if (node->has_method("on_pool_acquired")) {
		node->call("on_pool_acquired");
	}
	emit_signal(SNAME("node_acquired"), node);
	return node;
}

void NodePool::release(Node *p_node) {
	ERR_FAIL_NULL(p_node);
	const ObjectID id = p_node->get_instance_id();
	ERR_FAIL_COND_MSG(idle_set.has(id), "NodePool: node was already released.");
	ERR_FAIL_COND_MSG(!active.has(id), "NodePool: node was not acquired from this pool.");
	active.erase(id);
	if (p_node->has_method("on_pool_released")) {
		p_node->call("on_pool_released");
	}
	emit_signal(SNAME("node_released"), p_node);
	if (max_idle > 0 && (int)idle.size() >= max_idle) {
		p_node->queue_free();
		return;
	}
	_park(p_node);
}

void NodePool::_release_by_id(ObjectID p_id) {
	Node *n = Object::cast_to<Node>(ObjectDB::get_instance(p_id));
	if (n && active.has(p_id)) {
		release(n);
	}
}

void NodePool::release_after(Node *p_node, double p_seconds) {
	ERR_FAIL_NULL(p_node);
	ERR_FAIL_COND_MSG(!is_inside_tree(), "NodePool: release_after() requires the pool to be inside the scene tree.");
	const ObjectID id = p_node->get_instance_id();
	Ref<SceneTreeTimer> timer = get_tree()->create_timer(MAX(0.0, p_seconds));
	timer->connect("timeout", callable_mp(this, &NodePool::_release_by_id).bind(id));
}

void NodePool::release_all() {
	LocalVector<ObjectID> ids;
	for (const ObjectID &id : active) {
		ids.push_back(id);
	}
	for (const ObjectID &id : ids) {
		_release_by_id(id);
	}
}

int NodePool::get_active_count() {
	LocalVector<ObjectID> dead;
	for (const ObjectID &id : active) {
		if (!ObjectDB::get_instance(id)) {
			dead.push_back(id);
		}
	}
	for (const ObjectID &id : dead) {
		active.erase(id);
	}
	return (int)active.size();
}

void NodePool::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY) {
		if (!Engine::get_singleton()->is_editor_hint() && initial_size > 0 && scene.is_valid()) {
			prewarm(initial_size);
		}
	}
}

void NodePool::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_scene", "scene"), &NodePool::set_scene);
	ClassDB::bind_method(D_METHOD("get_scene"), &NodePool::get_scene);
	ClassDB::bind_method(D_METHOD("set_initial_size", "size"), &NodePool::set_initial_size);
	ClassDB::bind_method(D_METHOD("get_initial_size"), &NodePool::get_initial_size);
	ClassDB::bind_method(D_METHOD("set_max_idle", "max_idle"), &NodePool::set_max_idle);
	ClassDB::bind_method(D_METHOD("get_max_idle"), &NodePool::get_max_idle);
	ClassDB::bind_method(D_METHOD("set_spawn_parent_path", "path"), &NodePool::set_spawn_parent_path);
	ClassDB::bind_method(D_METHOD("get_spawn_parent_path"), &NodePool::get_spawn_parent_path);

	ClassDB::bind_method(D_METHOD("prewarm", "count"), &NodePool::prewarm);
	ClassDB::bind_method(D_METHOD("acquire", "parent"), &NodePool::acquire, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("release", "node"), &NodePool::release);
	ClassDB::bind_method(D_METHOD("release_after", "node", "seconds"), &NodePool::release_after);
	ClassDB::bind_method(D_METHOD("release_all"), &NodePool::release_all);
	ClassDB::bind_method(D_METHOD("get_idle_count"), &NodePool::get_idle_count);
	ClassDB::bind_method(D_METHOD("get_active_count"), &NodePool::get_active_count);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "scene", PROPERTY_HINT_RESOURCE_TYPE, "PackedScene"), "set_scene", "get_scene");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "initial_size", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_initial_size", "get_initial_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_idle", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_max_idle", "get_max_idle");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "spawn_parent_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_spawn_parent_path", "get_spawn_parent_path");

	ADD_SIGNAL(MethodInfo("node_acquired", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, "Node")));
	ADD_SIGNAL(MethodInfo("node_released", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, "Node")));
}
