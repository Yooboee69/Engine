/**************************************************************************/
/*  debug_console.h                                                       */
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

class DebugConsole : public Object {
	GDCLASS(DebugConsole, Object);

	struct Command {
		Callable callable;
		String help;
		bool pad_missing = false;
	};

	HashMap<String, Command> commands;
	Vector<String> history;
	static DebugConsole *singleton;

	static Variant _parse_argument(const String &p_token);
	String _cmd_help(const Variant &p_name);
	String _cmd_echo(const Variant &p_text);
	String _cmd_fps();
	String _cmd_time_scale(const Variant &p_scale);
	String _cmd_clear();
	String _cmd_quit();

protected:
	static void _bind_methods();

public:
	static DebugConsole *get_singleton() { return singleton; }

	void register_command(const String &p_name, const Callable &p_callable, const String &p_help = String(), bool p_pad_missing_arguments = false);
	void unregister_command(const String &p_name);
	bool has_command(const String &p_name) const { return commands.has(p_name); }
	PackedStringArray get_command_names() const;
	String execute(const String &p_line);
	PackedStringArray autocomplete(const String &p_prefix) const;
	PackedStringArray get_history() const;
	void clear_history() { history.clear(); }
	void print_line(const String &p_text);

	DebugConsole();
	~DebugConsole();
};
