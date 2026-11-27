/**************************************************************************/
/*  node_pool.h                                                           */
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
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"
#include "scene/resources/packed_scene.h"

class NodePool : public Node {
	GDCLASS(NodePool, Node);

	Ref<PackedScene> scene;
	int initial_size = 0;
	int max_idle = 64;
	NodePath spawn_parent_path;

	LocalVector<ObjectID> idle;
	HashSet<ObjectID> idle_set;
	HashSet<ObjectID> active;

	Node *_instantiate();
	void _park(Node *p_node);
	Node *_resolve_parent(Node *p_requested) const;
	void _release_by_id(ObjectID p_id);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_scene(const Ref<PackedScene> &p_scene);
	Ref<PackedScene> get_scene() const { return scene; }
	void set_initial_size(int p_size);
	int get_initial_size() const { return initial_size; }
	void set_max_idle(int p_max);
	int get_max_idle() const { return max_idle; }
	void set_spawn_parent_path(const NodePath &p_path) { spawn_parent_path = p_path; }
	NodePath get_spawn_parent_path() const { return spawn_parent_path; }

	void prewarm(int p_count);
	Node *acquire(Node *p_parent = nullptr);
	void release(Node *p_node);
	void release_after(Node *p_node, double p_seconds);
	void release_all();
	int get_idle_count() const { return (int)idle.size(); }
	int get_active_count();
};
