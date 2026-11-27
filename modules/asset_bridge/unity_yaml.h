/**************************************************************************/
/*  unity_yaml.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent, tolerant parser for the YAML subset Unity writes in text-serialized assets
// (.unity, .prefab, .mat, .anim, .meta ...). It is NOT a general YAML parser: it understands
//   - the "%YAML 1.1" / "%TAG !u! tag:unity3d.com,2011:" directives (skipped),
//   - multi-document files with "--- !u!<classID> &<fileID> [stripped]" headers,
//   - block maps, block sequences (also when the "- " sits at the same indent as its key, which
//     is how Unity writes them), maps inside sequences ("- key: value" + aligned continuation),
//   - flow maps/sequences ({fileID: 1, guid: abc, type: 2}, [], {}),
//   - plain, 'single' and "double quoted" scalars (escapes included) and folded continuation lines,
//   - comments.
// Anything it cannot read is reported in ParseResult::errors and skipped; it never crashes or
// recurses without bound on hostile input.

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace UnityYaml {

static const int MAX_DEPTH = 96;

struct Node {
	enum Type { NONE,
		SCALAR,
		MAP,
		SEQ };

	Type type = NONE;
	std::string scalar; // SCALAR
	std::vector<std::string> keys; // MAP: keys[i] belongs to values[i]
	std::vector<Node> values; // MAP values, or SEQ items

	bool is_scalar() const { return type == SCALAR; }
	bool is_map() const { return type == MAP; }
	bool is_seq() const { return type == SEQ; }
	size_t size() const { return values.size(); }

	// First value for p_key, or nullptr.
	const Node *get(const std::string &p_key) const {
		if (type != MAP) {
			return nullptr;
		}
		for (size_t i = 0; i < keys.size(); i++) {
			if (keys[i] == p_key) {
				return &values[i];
			}
		}
		return nullptr;
	}

	// Like get() but returns a shared empty node when missing, so lookups can be chained.
	const Node &at(const std::string &p_key) const {
		static const Node empty;
		const Node *n = get(p_key);
		return n ? *n : empty;
	}

	const Node &item(size_t p_index) const {
		static const Node empty;
		return (type == SEQ && p_index < values.size()) ? values[p_index] : empty;
	}

	bool has(const std::string &p_key) const { return get(p_key) != nullptr; }

	std::string str(const std::string &p_default = std::string()) const { return type == SCALAR ? scalar : p_default; }

	double num(double p_default = 0.0) const {
		if (type != SCALAR || scalar.empty()) {
			return p_default;
		}
		char *end = nullptr;
		const double v = std::strtod(scalar.c_str(), &end);
		return (end == scalar.c_str()) ? p_default : v;
	}

	int64_t integer(int64_t p_default = 0) const {
		if (type != SCALAR || scalar.empty()) {
			return p_default;
		}
		char *end = nullptr;
		const long long v = std::strtoll(scalar.c_str(), &end, 10);
		return (end == scalar.c_str()) ? p_default : (int64_t)v;
	}

	bool boolean(bool p_default = false) const {
		if (type != SCALAR) {
			return p_default;
		}
		if (scalar == "1" || scalar == "true" || scalar == "True") {
			return true;
		}
		if (scalar == "0" || scalar == "false" || scalar == "False") {
			return false;
		}
		return p_default;
	}
};

struct Document {
	int class_id = -1; // from "!u!<id>"; -1 for an implicit document (e.g. a .meta file)
	int64_t file_id = 0; // from "&<id>"
	bool stripped = false;
	std::string type_name; // the single top-level key ("GameObject", "Transform", ...)
	Node body; // the value under type_name; for implicit documents the whole root map
};

struct ParseResult {
	std::vector<Document> docs;
	std::vector<std::string> errors; // "line N: message"
};

namespace Detail {

struct Line {
	int indent = 0;
	std::string text; // comment-stripped, right-trimmed, indentation removed
	int number = 0;
};

inline bool is_space(char c) {
	return c == ' ' || c == '\t';
}

inline std::string rtrim(std::string s) {
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
		s.pop_back();
	}
	return s;
}

inline std::string trim(const std::string &s) {
	size_t a = 0;
	while (a < s.size() && is_space(s[a])) {
		a++;
	}
	return rtrim(s.substr(a));
}

inline void append_utf8(std::string &r_out, uint32_t p_cp) {
	if (p_cp < 0x80) {
		r_out.push_back((char)p_cp);
	} else if (p_cp < 0x800) {
		r_out.push_back((char)(0xC0 | (p_cp >> 6)));
		r_out.push_back((char)(0x80 | (p_cp & 0x3F)));
	} else if (p_cp < 0x10000) {
		r_out.push_back((char)(0xE0 | (p_cp >> 12)));
		r_out.push_back((char)(0x80 | ((p_cp >> 6) & 0x3F)));
		r_out.push_back((char)(0x80 | (p_cp & 0x3F)));
	} else if (p_cp < 0x110000) {
		r_out.push_back((char)(0xF0 | (p_cp >> 18)));
		r_out.push_back((char)(0x80 | ((p_cp >> 12) & 0x3F)));
		r_out.push_back((char)(0x80 | ((p_cp >> 6) & 0x3F)));
		r_out.push_back((char)(0x80 | (p_cp & 0x3F)));
	}
}

inline int hex_val(char c) {
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

// Removes a trailing "# comment" (a '#' at the start or after whitespace, outside quotes).
inline std::string strip_comment(const std::string &s) {
	bool in_single = false, in_double = false;
	for (size_t i = 0; i < s.size(); i++) {
		const char c = s[i];
		if (in_double) {
			if (c == '\\') {
				i++;
			} else if (c == '"') {
				in_double = false;
			}
		} else if (in_single) {
			if (c == '\'') {
				in_single = false;
			}
		} else if (c == '"' && (i == 0 || is_space(s[i - 1]) || s[i - 1] == '[' || s[i - 1] == '{' || s[i - 1] == ',' || s[i - 1] == ':' || s[i - 1] == '-')) {
			in_double = true;
		} else if (c == '\'' && (i == 0 || is_space(s[i - 1]) || s[i - 1] == '[' || s[i - 1] == '{' || s[i - 1] == ',' || s[i - 1] == ':' || s[i - 1] == '-')) {
			in_single = true;
		} else if (c == '#' && (i == 0 || is_space(s[i - 1]))) {
			return rtrim(s.substr(0, i));
		}
	}
	return rtrim(s);
}

// Reads one quoted scalar starting at s[p] (a quote char). On success p is after the closing quote.
// Returns false when the closing quote is missing.
inline bool read_quoted(const std::string &s, size_t &p, std::string &r_out) {
	const char q = s[p];
	p++;
	r_out.clear();
	while (p < s.size()) {
		const char c = s[p];
		if (q == '\'') {
			if (c == '\'') {
				if (p + 1 < s.size() && s[p + 1] == '\'') {
					r_out.push_back('\'');
					p += 2;
					continue;
				}
				p++;
				return true;
			}
			r_out.push_back(c);
			p++;
		} else {
			if (c == '"') {
				p++;
				return true;
			}
			if (c == '\\' && p + 1 < s.size()) {
				const char e = s[p + 1];
				p += 2;
				switch (e) {
					case 'n':
						r_out.push_back('\n');
						break;
					case 't':
						r_out.push_back('\t');
						break;
					case 'r':
						r_out.push_back('\r');
						break;
					case '0':
						r_out.push_back('\0');
						break;
					case '\\':
						r_out.push_back('\\');
						break;
					case '"':
						r_out.push_back('"');
						break;
					case '/':
						r_out.push_back('/');
						break;
					case 'x':
					case 'u':
					case 'U': {
						const int digits = e == 'x' ? 2 : (e == 'u' ? 4 : 8);
						uint32_t cp = 0;
						int got = 0;
						while (got < digits && p < s.size() && hex_val(s[p]) >= 0) {
							cp = (cp << 4) | (uint32_t)hex_val(s[p]);
							p++;
							got++;
						}
						append_utf8(r_out, cp);
					} break;
					default:
						r_out.push_back(e);
						break;
				}
				continue;
			}
			r_out.push_back(c);
			p++;
		}
	}
	return false;
}

// Position of the ':' that ends a mapping key, or npos when the text is not "key: ...".
inline size_t find_key(const std::string &s) {
	if (s.empty() || s[0] == '{' || s[0] == '[' || s[0] == '#') {
		return std::string::npos;
	}
	size_t start = 0;
	if (s[0] == '"' || s[0] == '\'') {
		size_t p = 0;
		std::string tmp;
		if (!read_quoted(s, p, tmp)) {
			return std::string::npos;
		}
		start = p;
	}
	for (size_t i = start; i < s.size(); i++) {
		if (s[i] == ':' && (i + 1 == s.size() || is_space(s[i + 1])) && i > 0) {
			return i;
		}
	}
	return std::string::npos;
}

inline bool is_seq_item(const std::string &s) {
	return !s.empty() && s[0] == '-' && (s.size() == 1 || is_space(s[1]));
}

class Parser {
	std::vector<Line> lines;
	std::vector<std::string> *errors = nullptr;
	bool failed = false;

	void error(int p_line, const std::string &p_msg) {
		if (errors && errors->size() < 200) {
			errors->push_back("line " + std::to_string(p_line) + ": " + p_msg);
		}
	}

	static Node make_scalar(const std::string &p_text) {
		Node n;
		n.type = Node::SCALAR;
		n.scalar = p_text;
		return n;
	}

	// ---- flow collections ----
	void skip_ws(const std::string &s, size_t &p) {
		while (p < s.size() && is_space(s[p])) {
			p++;
		}
	}

	Node parse_flow(const std::string &s, size_t &p, int p_line, int p_depth) {
		skip_ws(s, p);
		if (p_depth > MAX_DEPTH) {
			error(p_line, "flow nesting too deep");
			failed = true;
			return Node();
		}
		if (p >= s.size()) {
			return make_scalar("");
		}
		if (s[p] == '{') {
			p++;
			Node m;
			m.type = Node::MAP;
			while (true) {
				skip_ws(s, p);
				if (p >= s.size()) {
					error(p_line, "unterminated '{'");
					break;
				}
				if (s[p] == '}') {
					p++;
					break;
				}
				if (s[p] == ',') {
					p++;
					continue;
				}
				const size_t loop_start = p;
				std::string key;
				if (s[p] == '"' || s[p] == '\'') {
					if (!read_quoted(s, p, key)) {
						error(p_line, "unterminated quoted key");
						break;
					}
				} else {
					const size_t b = p;
					while (p < s.size() && s[p] != ':' && s[p] != ',' && s[p] != '}') {
						p++;
					}
					key = trim(s.substr(b, p - b));
				}
				skip_ws(s, p);
				Node v;
				if (p < s.size() && s[p] == ':') {
					p++;
					v = parse_flow(s, p, p_line, p_depth + 1);
				} else {
					v = make_scalar("");
				}
				m.keys.push_back(key);
				m.values.push_back(v);
				if (failed) {
					break;
				}
				if (p == loop_start) {
					error(p_line, "unexpected character in flow map");
					m.keys.pop_back();
					m.values.pop_back();
					p++;
				}
			}
			return m;
		}
		if (s[p] == '[') {
			p++;
			Node a;
			a.type = Node::SEQ;
			while (true) {
				skip_ws(s, p);
				if (p >= s.size()) {
					error(p_line, "unterminated '['");
					break;
				}
				if (s[p] == ']') {
					p++;
					break;
				}
				if (s[p] == ',') {
					p++;
					continue;
				}
				const size_t before = p;
				a.values.push_back(parse_flow(s, p, p_line, p_depth + 1));
				if (failed) {
					break;
				}
				if (p == before) {
					// A stray '}' (or anything else the scalar reader refuses to consume): skip it,
					// otherwise this loop would never end.
					error(p_line, "unexpected character in flow sequence");
					a.values.pop_back();
					p++;
				}
			}
			return a;
		}
		if (s[p] == '"' || s[p] == '\'') {
			std::string v;
			if (!read_quoted(s, p, v)) {
				error(p_line, "unterminated quoted string");
			}
			return make_scalar(v);
		}
		const size_t b = p;
		while (p < s.size() && s[p] != ',' && s[p] != '}' && s[p] != ']') {
			p++;
		}
		return make_scalar(trim(s.substr(b, p - b)));
	}

	static bool flow_balanced(const std::string &s) {
		int depth = 0;
		bool in_single = false, in_double = false;
		for (size_t i = 0; i < s.size(); i++) {
			const char c = s[i];
			if (in_double) {
				if (c == '\\') {
					i++;
				} else if (c == '"') {
					in_double = false;
				}
			} else if (in_single) {
				if (c == '\'') {
					in_single = false;
				}
			} else if (c == '"') {
				in_double = true;
			} else if (c == '\'') {
				in_single = true;
			} else if (c == '{' || c == '[') {
				depth++;
			} else if (c == '}' || c == ']') {
				depth--;
			}
		}
		return depth <= 0 && !in_single && !in_double;
	}

	// Value text on the same line as its key (or "- "). May swallow following lines: unterminated
	// quotes/flow collections are completed from the next lines, plain scalars get folded
	// continuation lines (anything indented deeper than p_parent_indent), block scalars (| >) are
	// read as literal text.
	Node parse_inline(std::string s, size_t &i, int p_parent_indent, int p_line, int p_depth) {
		if (s.empty()) {
			return make_scalar("");
		}
		if (s[0] == '|' || s[0] == '>') {
			const bool literal = s[0] == '|';
			std::string text;
			bool first = true;
			while (i < lines.size() && lines[i].indent > p_parent_indent) {
				if (!first) {
					text += literal ? "\n" : " ";
				}
				text += lines[i].text;
				first = false;
				i++;
			}
			return make_scalar(text);
		}
		if (s[0] == '{' || s[0] == '[') {
			while (!flow_balanced(s) && i < lines.size() && lines[i].indent > p_parent_indent) {
				s += " " + lines[i].text;
				i++;
			}
			size_t p = 0;
			return parse_flow(s, p, p_line, p_depth + 1);
		}
		if (s[0] == '"' || s[0] == '\'') {
			size_t p = 0;
			std::string v;
			std::string joined = s;
			while (!read_quoted(joined, p = 0, v) && i < lines.size() && lines[i].indent > p_parent_indent) {
				joined += " " + lines[i].text;
				i++;
			}
			p = 0;
			if (!read_quoted(joined, p, v)) {
				error(p_line, "unterminated quoted string");
			}
			return make_scalar(v);
		}
		// Plain scalar with optional folded continuation lines.
		while (i < lines.size() && lines[i].indent > p_parent_indent && !is_seq_item(lines[i].text)) {
			s += " " + lines[i].text;
			i++;
		}
		return make_scalar(s);
	}

	Node parse_node(size_t &i, int p_indent, int p_depth) {
		if (p_depth > MAX_DEPTH) {
			error(lines[i].number, "nesting too deep");
			failed = true;
			return Node();
		}
		const Line &l = lines[i];
		if (is_seq_item(l.text)) {
			return parse_seq(i, p_indent, p_depth);
		}
		if (find_key(l.text) != std::string::npos) {
			return parse_map(i, p_indent, p_depth);
		}
		const std::string text = l.text;
		const int number = l.number;
		i++;
		return parse_inline(text, i, p_indent, number, p_depth);
	}

	Node parse_map(size_t &i, int p_indent, int p_depth) {
		Node m;
		m.type = Node::MAP;
		while (i < lines.size() && !failed && lines[i].indent == p_indent && !is_seq_item(lines[i].text)) {
			const std::string text = lines[i].text;
			const int number = lines[i].number;
			const size_t colon = find_key(text);
			if (colon == std::string::npos) {
				error(number, "expected 'key: value'");
				i++;
				continue;
			}
			std::string key;
			if (text[0] == '"' || text[0] == '\'') {
				size_t p = 0;
				read_quoted(text, p, key);
			} else {
				key = trim(text.substr(0, colon));
			}
			const std::string rest = trim(text.substr(colon + 1));
			i++;
			Node value;
			if (rest.empty()) {
				if (i < lines.size() && lines[i].indent > p_indent) {
					value = parse_node(i, lines[i].indent, p_depth + 1);
				} else if (i < lines.size() && lines[i].indent == p_indent && is_seq_item(lines[i].text)) {
					value = parse_seq(i, p_indent, p_depth + 1);
				} else {
					value = make_scalar("");
				}
			} else {
				value = parse_inline(rest, i, p_indent, number, p_depth);
			}
			m.keys.push_back(key);
			m.values.push_back(value);
		}
		return m;
	}

	Node parse_seq(size_t &i, int p_indent, int p_depth) {
		Node s;
		s.type = Node::SEQ;
		while (i < lines.size() && !failed && lines[i].indent == p_indent && is_seq_item(lines[i].text)) {
			const std::string text = lines[i].text;
			const int number = lines[i].number;
			size_t d = 1;
			while (d < text.size() && is_space(text[d])) {
				d++;
			}
			const std::string rest = text.substr(d);
			Node item;
			if (rest.empty()) {
				i++;
				if (i < lines.size() && lines[i].indent > p_indent) {
					item = parse_node(i, lines[i].indent, p_depth + 1);
				} else {
					item = make_scalar("");
				}
			} else if (is_seq_item(rest) || find_key(rest) != std::string::npos) {
				// "- key: value" or "- - x": the text after the dash becomes a line of its own whose
				// indentation is where that text starts, so aligned continuation lines belong to it.
				lines[i].indent = p_indent + (int)d;
				lines[i].text = rest;
				item = parse_node(i, lines[i].indent, p_depth + 1);
			} else {
				i++;
				item = parse_inline(rest, i, p_indent, number, p_depth);
			}
			s.values.push_back(item);
		}
		return s;
	}

public:
	Parser(const std::vector<std::string> &p_raw_lines, const std::vector<int> &p_numbers, std::vector<std::string> *p_errors) {
		errors = p_errors;
		for (size_t k = 0; k < p_raw_lines.size(); k++) {
			const std::string &raw = p_raw_lines[k];
			int indent = 0;
			size_t b = 0;
			while (b < raw.size() && is_space(raw[b])) {
				indent++;
				b++;
			}
			std::string text = strip_comment(raw.substr(b));
			if (text.empty()) {
				continue;
			}
			Line l;
			l.indent = indent;
			l.text = text;
			l.number = p_numbers[k];
			lines.push_back(l);
		}
	}

	// Parses all lines as one root node. Returns a NONE node when empty.
	Node parse_root() {
		if (lines.empty()) {
			return Node();
		}
		size_t i = 0;
		Node root = parse_node(i, lines[0].indent, 0);
		if (i < lines.size() && !failed) {
			error(lines[i].number, "unexpected content after the document root");
		}
		return root;
	}
};

inline void split_lines(const std::string &p_text, std::vector<std::string> &r_lines) {
	size_t start = 0;
	for (size_t i = 0; i <= p_text.size(); i++) {
		if (i == p_text.size() || p_text[i] == '\n') {
			if (i > start || i < p_text.size()) {
				std::string l = p_text.substr(start, i - start);
				if (!l.empty() && l.back() == '\r') {
					l.pop_back();
				}
				r_lines.push_back(l);
			}
			start = i + 1;
		}
	}
}

} // namespace Detail

inline ParseResult parse(const std::string &p_text) {
	using namespace Detail;
	ParseResult result;
	std::vector<std::string> raw;
	split_lines(p_text, raw);

	struct PendingDoc {
		Document doc;
		bool implicit = false;
		std::vector<std::string> lines;
		std::vector<int> numbers;
	};
	std::vector<PendingDoc> pending;

	for (size_t n = 0; n < raw.size(); n++) {
		const std::string &line = raw[n];
		if (!line.empty() && line[0] == '%') {
			continue; // directive
		}
		if (line.compare(0, 3, "---") == 0 && (line.size() == 3 || is_space(line[3]))) {
			PendingDoc d;
			// "--- !u!1 &123 stripped"
			const std::string header = line.substr(3);
			size_t p = header.find("!u!");
			if (p != std::string::npos) {
				d.doc.class_id = (int)std::strtol(header.c_str() + p + 3, nullptr, 10);
			}
			p = header.find('&');
			if (p != std::string::npos) {
				d.doc.file_id = (int64_t)std::strtoll(header.c_str() + p + 1, nullptr, 10);
			}
			d.doc.stripped = header.find("stripped") != std::string::npos;
			pending.push_back(d);
			continue;
		}
		if (line.compare(0, 3, "...") == 0) {
			continue;
		}
		const std::string t = strip_comment(trim(line));
		if (t.empty()) {
			continue;
		}
		if (pending.empty()) {
			PendingDoc d;
			d.implicit = true;
			pending.push_back(d);
		}
		pending.back().lines.push_back(line);
		pending.back().numbers.push_back((int)n + 1);
	}

	for (PendingDoc &p : pending) {
		Parser parser(p.lines, p.numbers, &result.errors);
		Node root = parser.parse_root();
		Document doc = p.doc;
		if (p.implicit) {
			doc.body = root;
			doc.type_name.clear();
			result.docs.push_back(doc);
			continue;
		}
		if (root.type == Node::MAP && root.keys.size() >= 1) {
			doc.type_name = root.keys[0];
			doc.body = root.values[0];
			result.docs.push_back(doc);
		} else if (root.type != Node::NONE) {
			result.errors.push_back("document &" + std::to_string(doc.file_id) + ": top level is not a map");
		} else {
			// An empty document ("--- !u!... &1" with no body) is legal but useless.
		}
	}
	return result;
}

} // namespace UnityYaml
