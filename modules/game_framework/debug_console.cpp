/**************************************************************************/
/*  debug_console.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "debug_console.h"

#include "framework_core.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "scene/main/scene_tree.h"

DebugConsole *DebugConsole::singleton = nullptr;

static const int MAX_HISTORY = 100;

Variant DebugConsole::_parse_argument(const String &p_token) {
	if (p_token == "true") {
		return true;
	}
	if (p_token == "false") {
		return false;
	}
	if (p_token.is_valid_int()) {
		return p_token.to_int();
	}
	if (p_token.is_valid_float()) {
		return p_token.to_float();
	}
	return p_token;
}

void DebugConsole::register_command(const String &p_name, const Callable &p_callable, const String &p_help, bool p_pad_missing_arguments) {
	ERR_FAIL_COND_MSG(p_name.is_empty() || p_name.contains_char(' '), "DebugConsole: command names must be non-empty and contain no spaces.");
	ERR_FAIL_COND_MSG(p_callable.is_null(), "DebugConsole: command callable must not be null.");
	Command c;
	c.callable = p_callable;
	c.help = p_help;
	c.pad_missing = p_pad_missing_arguments;
	commands[p_name] = c;
}

void DebugConsole::unregister_command(const String &p_name) {
	commands.erase(p_name);
}

PackedStringArray DebugConsole::get_command_names() const {
	PackedStringArray out;
	for (const KeyValue<String, Command> &kv : commands) {
		out.push_back(kv.key);
	}
	out.sort();
	return out;
}

PackedStringArray DebugConsole::autocomplete(const String &p_prefix) const {
	PackedStringArray out;
	for (const KeyValue<String, Command> &kv : commands) {
		if (kv.key.begins_with(p_prefix)) {
			out.push_back(kv.key);
		}
	}
	out.sort();
	return out;
}

PackedStringArray DebugConsole::get_history() const {
	PackedStringArray out;
	for (const String &s : history) {
		out.push_back(s);
	}
	return out;
}

void DebugConsole::print_line(const String &p_text) {
	emit_signal(SNAME("output"), p_text);
}

String DebugConsole::execute(const String &p_line) {
	const String line = p_line.strip_edges();
	if (line.is_empty()) {
		return String();
	}
	if (history.is_empty() || history[history.size() - 1] != line) {
		history.push_back(line);
		if (history.size() > MAX_HISTORY) {
			history.remove_at(0);
		}
	}
	std::vector<std::string> raw;
	if (!FrameworkCore::tokenize_command(line.utf8().get_data(), raw) || raw.empty()) {
		const String err = "Error: unbalanced quote or trailing backslash.";
		print_line(err);
		return err;
	}
	const String name = String::utf8(raw[0].c_str());
	HashMap<String, Command>::Iterator it = commands.find(name);
	if (!it) {
		const String err = vformat("Unknown command '%s'. Type 'help' to list commands.", name);
		print_line(err);
		return err;
	}
	Vector<Variant> args;
	for (size_t i = 1; i < raw.size(); i++) {
		args.push_back(_parse_argument(String::utf8(raw[i].c_str())));
	}
	if (it->value.pad_missing) {
		// Native handlers cannot declare default arguments, so missing ones arrive as null.
		bool valid = false;
		const int expected = it->value.callable.get_argument_count(&valid);
		while (valid && args.size() < expected) {
			args.push_back(Variant());
		}
	}
	LocalVector<const Variant *> argp;
	for (int i = 0; i < args.size(); i++) {
		argp.push_back(&args[i]);
	}
	Variant ret;
	Callable::CallError ce;
	it->value.callable.callp(argp.ptr(), (int)argp.size(), ret, ce);
	String result;
	if (ce.error != Callable::CallError::CALL_OK) {
		result = vformat("Error: wrong arguments for '%s'.", name);
		if (!it->value.help.is_empty()) {
			result += " Usage: " + it->value.help;
		}
	} else if (ret.get_type() != Variant::NIL) {
		result = String(ret);
	}
	if (!result.is_empty()) {
		print_line(result);
	}
	return result;
}

String DebugConsole::_cmd_help(const Variant &p_name) {
	const String name = p_name.get_type() == Variant::NIL ? String() : String(p_name);
	if (!name.is_empty()) {
		HashMap<String, Command>::Iterator it = commands.find(name);
		if (!it) {
			return vformat("Unknown command '%s'.", name);
		}
		return name + " - " + (it->value.help.is_empty() ? String("(no description)") : it->value.help);
	}
	String out = "Commands:";
	for (const String &n : get_command_names()) {
		out += "\n  " + n;
		const String &h = commands[n].help;
		if (!h.is_empty()) {
			out += " - " + h;
		}
	}
	return out;
}

String DebugConsole::_cmd_echo(const Variant &p_text) {
	return p_text.get_type() == Variant::NIL ? String() : String(p_text);
}

String DebugConsole::_cmd_fps() {
	return vformat("%d FPS", (int)Engine::get_singleton()->get_frames_per_second());
}

String DebugConsole::_cmd_time_scale(const Variant &p_scale) {
	if (p_scale.get_type() == Variant::INT || p_scale.get_type() == Variant::FLOAT) {
		const double s = p_scale;
		if (s >= 0.0) {
			Engine::get_singleton()->set_time_scale(s);
		}
	}
	return vformat("time scale = %s", String::num(Engine::get_singleton()->get_time_scale()));
}

String DebugConsole::_cmd_clear() {
	emit_signal(SNAME("cleared"));
	return String();
}

String DebugConsole::_cmd_quit() {
	if (SceneTree *tree = SceneTree::get_singleton()) {
		tree->quit();
	}
	return "Quitting...";
}

void DebugConsole::_bind_methods() {
	ClassDB::bind_method(D_METHOD("register_command", "name", "callable", "help", "pad_missing_arguments"), &DebugConsole::register_command, DEFVAL(String()), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("unregister_command", "name"), &DebugConsole::unregister_command);
	ClassDB::bind_method(D_METHOD("has_command", "name"), &DebugConsole::has_command);
	ClassDB::bind_method(D_METHOD("get_command_names"), &DebugConsole::get_command_names);
	ClassDB::bind_method(D_METHOD("execute", "line"), &DebugConsole::execute);
	ClassDB::bind_method(D_METHOD("autocomplete", "prefix"), &DebugConsole::autocomplete);
	ClassDB::bind_method(D_METHOD("get_history"), &DebugConsole::get_history);
	ClassDB::bind_method(D_METHOD("clear_history"), &DebugConsole::clear_history);
	ClassDB::bind_method(D_METHOD("print_line", "text"), &DebugConsole::print_line);

	ADD_SIGNAL(MethodInfo("output", PropertyInfo(Variant::STRING, "text")));
	ADD_SIGNAL(MethodInfo("cleared"));
}

DebugConsole::DebugConsole() {
	singleton = this;
	register_command("help", callable_mp(this, &DebugConsole::_cmd_help), "help [command] - list commands", true);
	register_command("echo", callable_mp(this, &DebugConsole::_cmd_echo), "echo <text> - print text", true);
	register_command("fps", callable_mp(this, &DebugConsole::_cmd_fps), "fps - show frames per second");
	register_command("time_scale", callable_mp(this, &DebugConsole::_cmd_time_scale), "time_scale [value] - show or set the engine time scale", true);
	register_command("clear", callable_mp(this, &DebugConsole::_cmd_clear), "clear - clear the console output");
	register_command("quit", callable_mp(this, &DebugConsole::_cmd_quit), "quit - exit the game");
}

DebugConsole::~DebugConsole() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
