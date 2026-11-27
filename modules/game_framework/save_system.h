/**************************************************************************/
/*  save_system.h                                                         */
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

class SaveSystem : public Object {
	GDCLASS(SaveSystem, Object);

	static SaveSystem *singleton;

	String save_directory = "user://saves";
	bool backups_enabled = true;
	Error last_error = OK;
	String last_error_message;

	static constexpr const char *EXTENSION = "vxsave";

	String _slot_path(const String &p_slot) const;
	Error _write_atomic(const String &p_path, const Vector<uint8_t> &p_bytes) const;
	Error _read_file(const String &p_path, Variant &r_meta, Variant &r_payload, bool p_want_payload, String &r_message) const;
	void _set_error(Error p_error, const String &p_message);

protected:
	static void _bind_methods();

public:
	static SaveSystem *get_singleton() { return singleton; }

	void set_save_directory(const String &p_dir);
	String get_save_directory() const { return save_directory; }
	void set_backups_enabled(bool p_enabled) { backups_enabled = p_enabled; }
	bool is_backups_enabled() const { return backups_enabled; }

	String get_slot_path(const String &p_slot) const;
	bool has_slot(const String &p_slot) const;
	Error save_slot(const String &p_slot, const Dictionary &p_data, const Dictionary &p_meta = Dictionary());
	Dictionary load_slot(const String &p_slot);
	Dictionary get_slot_info(const String &p_slot);
	PackedStringArray list_slots() const;
	Error delete_slot(const String &p_slot);
	Error get_last_error() const { return last_error; }
	String get_last_error_message() const { return last_error_message; }

	SaveSystem();
	~SaveSystem();
};
