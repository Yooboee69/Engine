/**************************************************************************/
/*  save_system.cpp                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "save_system.h"

#include "framework_core.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/os/time.h"

SaveSystem *SaveSystem::singleton = nullptr;

static Error _encode_variant(const Variant &p_value, Vector<uint8_t> &r_out) {
	int len = 0;
	Error err = encode_variant(p_value, nullptr, len, false);
	if (err != OK) {
		return err;
	}
	r_out.resize(len);
	return encode_variant(p_value, r_out.ptrw(), len, false);
}

static Error _decode_variant(const uint8_t *p_data, size_t p_size, Variant &r_value) {
	int consumed = 0;
	return decode_variant(r_value, p_data, (int)p_size, &consumed, false);
}

void SaveSystem::_set_error(Error p_error, const String &p_message) {
	last_error = p_error;
	last_error_message = p_message;
}

void SaveSystem::set_save_directory(const String &p_dir) {
	ERR_FAIL_COND_MSG(p_dir.is_empty(), "SaveSystem: save directory must not be empty.");
	save_directory = p_dir.rstrip("/");
}

String SaveSystem::_slot_path(const String &p_slot) const {
	const std::string clean = FrameworkCore::sanitize_slot_name(p_slot.utf8().get_data());
	if (clean.empty()) {
		return String();
	}
	return save_directory.path_join(String::utf8(clean.c_str()) + "." + EXTENSION);
}

String SaveSystem::get_slot_path(const String &p_slot) const {
	return _slot_path(p_slot);
}

bool SaveSystem::has_slot(const String &p_slot) const {
	const String path = _slot_path(p_slot);
	return !path.is_empty() && (FileAccess::exists(path) || FileAccess::exists(path + ".bak"));
}

Error SaveSystem::_write_atomic(const String &p_path, const Vector<uint8_t> &p_bytes) const {
	Error err = DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	if (err != OK && err != ERR_ALREADY_EXISTS) {
		return err;
	}
	const String tmp = p_path + ".tmp";
	const String bak = p_path + ".bak";
	{
		Ref<FileAccess> f = FileAccess::open(tmp, FileAccess::WRITE, &err);
		if (f.is_null()) {
			return err;
		}
		f->store_buffer(p_bytes.ptr(), p_bytes.size());
		f->flush();
		err = f->get_error();
	}
	if (err != OK) {
		DirAccess::remove_absolute(tmp);
		return err;
	}
	const bool had_old = FileAccess::exists(p_path);
	if (had_old) {
		if (backups_enabled) {
			if (FileAccess::exists(bak)) {
				DirAccess::remove_absolute(bak);
			}
			err = DirAccess::rename_absolute(p_path, bak);
		} else {
			err = DirAccess::remove_absolute(p_path);
		}
		if (err != OK) {
			DirAccess::remove_absolute(tmp);
			return err;
		}
	}
	err = DirAccess::rename_absolute(tmp, p_path);
	if (err != OK) {
		// Put the previous save back so a failed write never loses data.
		if (had_old && backups_enabled) {
			DirAccess::rename_absolute(bak, p_path);
		}
		DirAccess::remove_absolute(tmp);
	}
	return err;
}

Error SaveSystem::_read_file(const String &p_path, Variant &r_meta, Variant &r_payload, bool p_want_payload, String &r_message) const {
	Error err = OK;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(p_path, &err);
	if (err != OK) {
		r_message = "cannot read file";
		return err;
	}
	FrameworkCore::Container c;
	const FrameworkCore::ContainerResult res = FrameworkCore::decode_container(bytes.ptr(), (size_t)bytes.size(), c);
	if (res != FrameworkCore::CONTAINER_OK) {
		r_message = FrameworkCore::container_error_text(res);
		return ERR_FILE_CORRUPT;
	}
	if (_decode_variant(bytes.ptr() + c.meta_offset, c.meta_len, r_meta) != OK || r_meta.get_type() != Variant::DICTIONARY) {
		r_message = "save metadata is corrupt";
		return ERR_FILE_CORRUPT;
	}
	if (p_want_payload) {
		if (_decode_variant(bytes.ptr() + c.payload_offset, c.payload_len, r_payload) != OK || r_payload.get_type() != Variant::DICTIONARY) {
			r_message = "save data is corrupt";
			return ERR_FILE_CORRUPT;
		}
	}
	return OK;
}

Error SaveSystem::save_slot(const String &p_slot, const Dictionary &p_data, const Dictionary &p_meta) {
	const String path = _slot_path(p_slot);
	if (path.is_empty()) {
		_set_error(ERR_INVALID_PARAMETER, "invalid slot name");
		ERR_FAIL_V_MSG(ERR_INVALID_PARAMETER, vformat("SaveSystem: invalid slot name '%s'.", p_slot));
	}
	Dictionary meta = p_meta.duplicate();
	meta["saved_at"] = Time::get_singleton()->get_unix_time_from_system();
	meta["format_version"] = (int)FrameworkCore::CONTAINER_VERSION;

	Vector<uint8_t> meta_bytes, data_bytes;
	Error err = _encode_variant(meta, meta_bytes);
	if (err == OK) {
		err = _encode_variant(p_data, data_bytes);
	}
	if (err != OK) {
		_set_error(err, "data could not be serialized (do not store Objects or Resources)");
		return err;
	}
	const std::vector<uint8_t> blob = FrameworkCore::encode_container(meta_bytes.ptr(), (size_t)meta_bytes.size(), data_bytes.ptr(), (size_t)data_bytes.size());
	Vector<uint8_t> out;
	out.resize((int)blob.size());
	memcpy(out.ptrw(), blob.data(), blob.size());

	err = _write_atomic(path, out);
	if (err != OK) {
		_set_error(err, "could not write the save file");
		return err;
	}
	_set_error(OK, String());
	emit_signal(SNAME("slot_saved"), p_slot);
	return OK;
}

Dictionary SaveSystem::load_slot(const String &p_slot) {
	const String path = _slot_path(p_slot);
	if (path.is_empty()) {
		_set_error(ERR_INVALID_PARAMETER, "invalid slot name");
		return Dictionary();
	}
	Variant meta, payload;
	String message;
	Error err = _read_file(path, meta, payload, true, message);
	if (err != OK && FileAccess::exists(path + ".bak")) {
		const String primary_message = message;
		err = _read_file(path + ".bak", meta, payload, true, message);
		if (err == OK) {
			WARN_PRINT(vformat("SaveSystem: slot '%s' was damaged (%s); restored from backup.", p_slot, primary_message));
		}
	}
	if (err != OK) {
		_set_error(err, message);
		return Dictionary();
	}
	_set_error(OK, String());
	emit_signal(SNAME("slot_loaded"), p_slot);
	return payload;
}

Dictionary SaveSystem::get_slot_info(const String &p_slot) {
	const String path = _slot_path(p_slot);
	if (path.is_empty()) {
		return Dictionary();
	}
	Variant meta, payload;
	String message;
	Error err = _read_file(path, meta, payload, false, message);
	if (err != OK && FileAccess::exists(path + ".bak")) {
		err = _read_file(path + ".bak", meta, payload, false, message);
	}
	if (err != OK) {
		return Dictionary();
	}
	Dictionary info = meta;
	info["slot"] = p_slot;
	return info;
}

PackedStringArray SaveSystem::list_slots() const {
	PackedStringArray out;
	Ref<DirAccess> da = DirAccess::open(save_directory);
	if (da.is_null()) {
		return out;
	}
	const String suffix = String(".") + EXTENSION;
	for (const String &f : da->get_files()) {
		if (f.ends_with(suffix)) {
			out.push_back(f.substr(0, f.length() - suffix.length()));
		}
	}
	out.sort();
	return out;
}

Error SaveSystem::delete_slot(const String &p_slot) {
	const String path = _slot_path(p_slot);
	ERR_FAIL_COND_V_MSG(path.is_empty(), ERR_INVALID_PARAMETER, vformat("SaveSystem: invalid slot name '%s'.", p_slot));
	if (!has_slot(p_slot)) {
		return ERR_DOES_NOT_EXIST;
	}
	Error result = OK;
	const char *suffixes[] = { "", ".bak", ".tmp" };
	for (const char *s : suffixes) {
		const String p = path + s;
		if (FileAccess::exists(p)) {
			const Error err = DirAccess::remove_absolute(p);
			if (err != OK) {
				result = err;
			}
		}
	}
	if (result == OK) {
		emit_signal(SNAME("slot_deleted"), p_slot);
	}
	return result;
}

void SaveSystem::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_save_directory", "directory"), &SaveSystem::set_save_directory);
	ClassDB::bind_method(D_METHOD("get_save_directory"), &SaveSystem::get_save_directory);
	ClassDB::bind_method(D_METHOD("set_backups_enabled", "enabled"), &SaveSystem::set_backups_enabled);
	ClassDB::bind_method(D_METHOD("is_backups_enabled"), &SaveSystem::is_backups_enabled);
	ClassDB::bind_method(D_METHOD("get_slot_path", "slot"), &SaveSystem::get_slot_path);
	ClassDB::bind_method(D_METHOD("has_slot", "slot"), &SaveSystem::has_slot);
	ClassDB::bind_method(D_METHOD("save_slot", "slot", "data", "meta"), &SaveSystem::save_slot, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("load_slot", "slot"), &SaveSystem::load_slot);
	ClassDB::bind_method(D_METHOD("get_slot_info", "slot"), &SaveSystem::get_slot_info);
	ClassDB::bind_method(D_METHOD("list_slots"), &SaveSystem::list_slots);
	ClassDB::bind_method(D_METHOD("delete_slot", "slot"), &SaveSystem::delete_slot);
	ClassDB::bind_method(D_METHOD("get_last_error"), &SaveSystem::get_last_error);
	ClassDB::bind_method(D_METHOD("get_last_error_message"), &SaveSystem::get_last_error_message);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "save_directory", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_save_directory", "get_save_directory");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "backups_enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_backups_enabled", "is_backups_enabled");

	ADD_SIGNAL(MethodInfo("slot_saved", PropertyInfo(Variant::STRING, "slot")));
	ADD_SIGNAL(MethodInfo("slot_loaded", PropertyInfo(Variant::STRING, "slot")));
	ADD_SIGNAL(MethodInfo("slot_deleted", PropertyInfo(Variant::STRING, "slot")));
}

SaveSystem::SaveSystem() {
	singleton = this;
}

SaveSystem::~SaveSystem() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
