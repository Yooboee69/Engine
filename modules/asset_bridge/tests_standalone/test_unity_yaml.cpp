/**************************************************************************/
/*  test_unity_yaml.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Standalone test (no engine needed):
//   g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -I.. test_unity_yaml.cpp -o t && ./t

#include "test_util.h"
#include "unity_yaml.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace UnityYaml;

static const char *SCENE =
		"%YAML 1.1\n"
		"%TAG !u! tag:unity3d.com,2011:\n"
		"--- !u!1 &1234567\n"
		"GameObject:\n"
		"  m_ObjectHideFlags: 0\n"
		"  m_CorrespondingSourceObject: {fileID: 0}\n"
		"  serializedVersion: 6\n"
		"  m_Component:\n"
		"  - component: {fileID: 1234568}\n"
		"  - component: {fileID: 1234569}\n"
		"  m_Layer: 0\n"
		"  m_Name: Cube\n"
		"  m_TagString: Untagged\n"
		"  m_IsActive: 1\n"
		"--- !u!4 &1234568\n"
		"Transform:\n"
		"  m_GameObject: {fileID: 1234567}\n"
		"  m_LocalRotation: {x: 0, y: 0.7071068, z: 0, w: 0.7071068}\n"
		"  m_LocalPosition: {x: 1.5, y: 2, z: -3}\n"
		"  m_LocalScale: {x: 1, y: 1, z: 1}\n"
		"  m_Children: []\n"
		"  m_Father: {fileID: 0}\n"
		"  m_RootOrder: 0\n"
		"--- !u!33 &1234569\n"
		"MeshFilter:\n"
		"  m_GameObject: {fileID: 1234567}\n"
		"  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n";

static const char *MATERIAL =
		"%YAML 1.1\n"
		"%TAG !u! tag:unity3d.com,2011:\n"
		"--- !u!21 &2100000\n"
		"Material:\n"
		"  serializedVersion: 6\n"
		"  m_Name: Stone\n"
		"  m_Shader: {fileID: 46, guid: 0000000000000000f000000000000000, type: 0}\n"
		"  m_ShaderKeywords: _NORMALMAP\n"
		"  m_SavedProperties:\n"
		"    serializedVersion: 3\n"
		"    m_TexEnvs:\n"
		"    - _BumpMap:\n"
		"        m_Texture: {fileID: 2800000, guid: aabbccddeeff00112233445566778899, type: 3}\n"
		"        m_Scale: {x: 1, y: 1}\n"
		"        m_Offset: {x: 0, y: 0}\n"
		"    - _MainTex:\n"
		"        m_Texture: {fileID: 2800000, guid: 11112222333344445555666677778888, type: 3}\n"
		"        m_Scale: {x: 2, y: 3}\n"
		"        m_Offset: {x: 0.25, y: 0.5}\n"
		"    m_Floats:\n"
		"    - _Glossiness: 0.5\n"
		"    - _Metallic: 0\n"
		"    m_Colors:\n"
		"    - _Color: {r: 1, g: 0.5, b: 0.25, a: 1}\n"
		"    - _EmissionColor: {r: 0, g: 0, b: 0, a: 1}\n";

static const char *META =
		"fileFormatVersion: 2\n"
		"guid: 0123456789abcdef0123456789abcdef\n"
		"timeCreated: 1500000000\n"
		"TextureImporter:\n"
		"  serializedVersion: 4\n"
		"  mipmaps:\n"
		"    enableMipMap: 1\n"
		"  spriteMode: 0\n"
		"  userData: \n"
		"  assetBundleName: \n";

static const char *PREFAB_INSTANCE =
		"--- !u!1001 &100100000\n"
		"PrefabInstance:\n"
		"  m_ObjectHideFlags: 0\n"
		"  serializedVersion: 2\n"
		"  m_Modification:\n"
		"    m_TransformParent: {fileID: 0}\n"
		"    m_Modifications:\n"
		"    - target: {fileID: 400000, guid: aabbccddeeff00112233445566778899, type: 3}\n"
		"      propertyPath: m_LocalPosition.x\n"
		"      value: 4\n"
		"      objectReference: {fileID: 0}\n"
		"    - target: {fileID: 100000, guid: aabbccddeeff00112233445566778899, type: 3}\n"
		"      propertyPath: m_Name\n"
		"      value: Renamed Thing\n"
		"      objectReference: {fileID: 0}\n"
		"    m_RemovedComponents: []\n"
		"  m_SourcePrefab: {fileID: 100100000, guid: aabbccddeeff00112233445566778899, type: 3}\n"
		"--- !u!4 &55 stripped\n"
		"Transform:\n"
		"  m_CorrespondingSourceObject: {fileID: 4, guid: abc, type: 3}\n"
		"  m_PrefabInstance: {fileID: 100100000}\n";

static void test_scene() {
	const ParseResult r = parse(SCENE);
	CHECK(r.errors.empty());
	CHECK(r.docs.size() == 3);
	if (r.docs.size() != 3) {
		return;
	}
	CHECK(r.docs[0].class_id == 1 && r.docs[0].file_id == 1234567 && r.docs[0].type_name == "GameObject" && !r.docs[0].stripped);
	CHECK(r.docs[1].class_id == 4 && r.docs[1].file_id == 1234568 && r.docs[1].type_name == "Transform");
	CHECK(r.docs[2].class_id == 33 && r.docs[2].file_id == 1234569 && r.docs[2].type_name == "MeshFilter");

	const Node &go = r.docs[0].body;
	CHECK(go.is_map());
	CHECK_EQ_STR(go.at("m_Name").str(), "Cube");
	CHECK_EQ_STR(go.at("m_TagString").str(), "Untagged");
	CHECK(go.at("m_IsActive").boolean(false));
	CHECK(go.at("serializedVersion").integer() == 6);
	CHECK(go.at("m_CorrespondingSourceObject").at("fileID").integer(-1) == 0);
	// "- component: {...}" written at the SAME indent as its key.
	const Node &comps = go.at("m_Component");
	CHECK(comps.is_seq() && comps.size() == 2);
	CHECK(comps.item(0).at("component").at("fileID").integer() == 1234568);
	CHECK(comps.item(1).at("component").at("fileID").integer() == 1234569);
	CHECK(!comps.item(2).is_map()); // out of range gives an empty node, no crash

	const Node &tr = r.docs[1].body;
	CHECK_NEAR(tr.at("m_LocalRotation").at("y").num(), 0.7071068, 1e-9);
	CHECK_NEAR(tr.at("m_LocalRotation").at("w").num(), 0.7071068, 1e-9);
	CHECK_NEAR(tr.at("m_LocalPosition").at("x").num(), 1.5, 1e-12);
	CHECK_NEAR(tr.at("m_LocalPosition").at("z").num(), -3.0, 1e-12);
	CHECK(tr.at("m_Children").is_seq() && tr.at("m_Children").size() == 0);
	CHECK(tr.at("m_Father").at("fileID").integer(-1) == 0);
	CHECK(tr.at("m_GameObject").at("fileID").integer() == 1234567);

	const Node &mf = r.docs[2].body;
	CHECK_EQ_STR(mf.at("m_Mesh").at("guid").str(), "0000000000000000e000000000000000");
	CHECK(mf.at("m_Mesh").at("fileID").integer() == 10202);
	CHECK(mf.at("m_Mesh").at("type").integer() == 0);
	CHECK(!mf.has("nothing") && mf.get("nothing") == nullptr && mf.at("nothing").type == Node::NONE);
}

static void test_material() {
	const ParseResult r = parse(MATERIAL);
	CHECK(r.errors.empty());
	CHECK(r.docs.size() == 1);
	if (r.docs.empty()) {
		return;
	}
	CHECK(r.docs[0].class_id == 21 && r.docs[0].file_id == 2100000 && r.docs[0].type_name == "Material");
	const Node &m = r.docs[0].body;
	CHECK_EQ_STR(m.at("m_Name").str(), "Stone");
	CHECK_EQ_STR(m.at("m_ShaderKeywords").str(), "_NORMALMAP");
	CHECK(m.at("m_Shader").at("fileID").integer() == 46);

	const Node &sp = m.at("m_SavedProperties");
	const Node &tex = sp.at("m_TexEnvs");
	CHECK(tex.is_seq() && tex.size() == 2);
	// Each item is a one-key map whose value is a nested map.
	CHECK(tex.item(0).has("_BumpMap") && tex.item(1).has("_MainTex"));
	CHECK_EQ_STR(tex.item(0).at("_BumpMap").at("m_Texture").at("guid").str(), "aabbccddeeff00112233445566778899");
	CHECK(tex.item(0).at("_BumpMap").at("m_Texture").at("fileID").integer() == 2800000);
	CHECK_NEAR(tex.item(1).at("_MainTex").at("m_Scale").at("x").num(), 2.0, 1e-12);
	CHECK_NEAR(tex.item(1).at("_MainTex").at("m_Scale").at("y").num(), 3.0, 1e-12);
	CHECK_NEAR(tex.item(1).at("_MainTex").at("m_Offset").at("x").num(), 0.25, 1e-12);
	CHECK_NEAR(tex.item(1).at("_MainTex").at("m_Offset").at("y").num(), 0.5, 1e-12);

	const Node &fl = sp.at("m_Floats");
	CHECK(fl.size() == 2);
	CHECK_NEAR(fl.item(0).at("_Glossiness").num(), 0.5, 1e-12);
	CHECK_NEAR(fl.item(1).at("_Metallic").num(-1), 0.0, 1e-12);
	const Node &col = sp.at("m_Colors");
	CHECK(col.size() == 2);
	CHECK_NEAR(col.item(0).at("_Color").at("g").num(), 0.5, 1e-12);
	CHECK_NEAR(col.item(0).at("_Color").at("b").num(), 0.25, 1e-12);
	CHECK_NEAR(col.item(1).at("_EmissionColor").at("a").num(), 1.0, 1e-12);
	CHECK(sp.at("serializedVersion").integer() == 3); // sibling of the sequences keeps its place
}

static void test_meta_and_implicit_document() {
	const ParseResult r = parse(META);
	CHECK(r.errors.empty());
	CHECK(r.docs.size() == 1);
	if (r.docs.empty()) {
		return;
	}
	CHECK(r.docs[0].class_id == -1 && r.docs[0].type_name.empty());
	const Node &b = r.docs[0].body;
	CHECK(b.is_map());
	CHECK(b.at("fileFormatVersion").integer() == 2);
	CHECK_EQ_STR(b.at("guid").str(), "0123456789abcdef0123456789abcdef");
	CHECK(b.at("timeCreated").integer() == 1500000000);
	CHECK(b.at("TextureImporter").at("serializedVersion").integer() == 4);
	CHECK(b.at("TextureImporter").at("mipmaps").at("enableMipMap").boolean(false));
	CHECK_EQ_STR(b.at("TextureImporter").at("userData").str("x"), ""); // empty value, not missing
	CHECK(b.at("TextureImporter").has("assetBundleName"));
}

static void test_prefab_instance_and_stripped() {
	const ParseResult r = parse(PREFAB_INSTANCE);
	CHECK(r.errors.empty());
	CHECK(r.docs.size() == 2);
	if (r.docs.size() != 2) {
		return;
	}
	CHECK(r.docs[0].class_id == 1001 && !r.docs[0].stripped);
	CHECK(r.docs[1].class_id == 4 && r.docs[1].file_id == 55 && r.docs[1].stripped);
	const Node &mods = r.docs[0].body.at("m_Modification").at("m_Modifications");
	CHECK(mods.is_seq() && mods.size() == 2);
	CHECK_EQ_STR(mods.item(0).at("propertyPath").str(), "m_LocalPosition.x");
	CHECK(mods.item(0).at("value").integer() == 4);
	CHECK(mods.item(0).at("target").at("fileID").integer() == 400000);
	CHECK_EQ_STR(mods.item(1).at("propertyPath").str(), "m_Name");
	CHECK_EQ_STR(mods.item(1).at("value").str(), "Renamed Thing"); // value with a space
	CHECK(mods.item(1).at("objectReference").at("fileID").integer(-1) == 0);
	CHECK(r.docs[0].body.at("m_Modification").at("m_RemovedComponents").size() == 0);
	CHECK(r.docs[0].body.at("m_SourcePrefab").at("fileID").integer() == 100100000);
	CHECK(r.docs[1].body.at("m_PrefabInstance").at("fileID").integer() == 100100000);
}

static void test_scalars() {
	const std::string text =
			"--- !u!114 &1\n"
			"MonoBehaviour:\n"
			"  quoted: \"a: b # not a comment\"\n"
			"  single: 'it''s fine'\n"
			"  escapes: \"tab\\there\\nnew \\u00e9 \\x41 \\\\ \\\"q\\\"\"\n"
			"  commented: 42 # trailing comment\n"
			"  # a full-line comment\n"
			"  folded: first line\n"
			"    second line\n"
			"    third line\n"
			"  after: ok\n"
			"  literal: |\n"
			"    line one\n"
			"    line two\n"
			"  next: 1\n"
			"  neg: -12.5e1\n"
			"  yes: true\n"
			"  no: False\n"
			"  weird: maybe\n"
			"  empty:\n"
			"  seq_of_scalars:\n"
			"  - 1\n"
			"  - two\n"
			"  - 'three'\n"
			"  flow: [1, 2, {a: b}, [x, y]]\n"
			"  url: http://example.com/a:b\n"
			"  hashurl: http://example.com/page#frag\n"
			"  urls:\n"
			"  - http://a.com/b\n"
			"  - c:d\n"
			"  \"a: b\": 5\n"
			"  multiflow: {x: 1,\n"
			"    y: 2}\n"
			"  multiseq: [1,\n"
			"    2, 3]\n"
			"  multiquote: \"first\n"
			"    second\"\n"
			"  negseq:\n"
			"  - -5\n"
			"  - -7\n"
			"  \"quoted key\": value\n";
	const ParseResult r = parse(text);
	CHECK(r.errors.empty());
	CHECK(r.docs.size() == 1);
	if (r.docs.empty()) {
		return;
	}
	const Node &b = r.docs[0].body;
	CHECK_EQ_STR(b.at("quoted").str(), "a: b # not a comment");
	CHECK_EQ_STR(b.at("single").str(), "it's fine");
	CHECK_EQ_STR(b.at("escapes").str(), std::string("tab\there\nnew \xC3\xA9 A \\ \"q\""));
	CHECK(b.at("commented").integer() == 42);
	CHECK_EQ_STR(b.at("folded").str(), "first line second line third line");
	CHECK_EQ_STR(b.at("after").str(), "ok");
	CHECK_EQ_STR(b.at("literal").str(), "line one\nline two");
	CHECK(b.at("next").integer() == 1);
	CHECK_NEAR(b.at("neg").num(), -125.0, 1e-9);
	CHECK(b.at("yes").boolean(false) == true);
	CHECK(b.at("no").boolean(true) == false);
	CHECK(b.at("weird").boolean(true) == true && b.at("weird").boolean(false) == false); // default passes through
	CHECK(b.at("weird").integer(77) == 77 && b.at("weird").num(1.25) == 1.25);
	CHECK(b.has("empty") && b.at("empty").str("x").empty());
	const Node &sq = b.at("seq_of_scalars");
	CHECK(sq.size() == 3 && sq.item(0).integer() == 1 && sq.item(1).str() == "two" && sq.item(2).str() == "three");
	const Node &fl = b.at("flow");
	CHECK(fl.is_seq() && fl.size() == 4 && fl.item(2).at("a").str() == "b" && fl.item(3).item(1).str() == "y");
	CHECK_EQ_STR(b.at("url").str(), "http://example.com/a:b");
	CHECK(b.at("multiflow").at("x").integer() == 1 && b.at("multiflow").at("y").integer() == 2);
	CHECK(b.at("multiseq").size() == 3 && b.at("multiseq").item(2).integer() == 3);
	CHECK_EQ_STR(b.at("multiquote").str(), "first second");
	CHECK(b.at("urls").size() == 2 && b.at("urls").item(0).is_scalar() && b.at("urls").item(1).is_scalar());
	CHECK_EQ_STR(b.at("urls").item(0).str(), "http://a.com/b");
	CHECK_EQ_STR(b.at("urls").item(1).str(), "c:d");
	CHECK(b.at("a: b").integer() == 5); // a quoted key may contain ': '
	CHECK_EQ_STR(b.at("hashurl").str(), "http://example.com/page#frag"); // '#' without a space is not a comment
	CHECK(b.at("negseq").size() == 2 && b.at("negseq").item(0).integer() == -5 && b.at("negseq").item(1).integer() == -7);
	CHECK_EQ_STR(b.at("quoted key").str(), "value");
}

static void test_line_endings_and_odd_input() {
	// CRLF files parse identically.
	std::string crlf;
	for (const char *p = SCENE; *p; p++) {
		if (*p == '\n') {
			crlf += "\r\n";
		} else {
			crlf += *p;
		}
	}
	const ParseResult a = parse(SCENE), b = parse(crlf);
	CHECK(b.errors.empty() && b.docs.size() == a.docs.size());
	if (a.docs.size() == b.docs.size() && b.docs.size() == 3) {
		CHECK_EQ_STR(b.docs[0].body.at("m_Name").str(), "Cube");
		CHECK_NEAR(b.docs[1].body.at("m_LocalPosition").at("z").num(), -3.0, 1e-12);
	}
	// No trailing newline.
	const ParseResult c = parse("--- !u!1 &9\nGameObject:\n  m_Name: X");
	CHECK(c.docs.size() == 1 && c.docs[0].body.at("m_Name").str() == "X");
	// Empty, comments only, directives only, empty document.
	CHECK(parse("").docs.empty() && parse("").errors.empty());
	CHECK(parse("# nothing\n\n   \n").docs.empty());
	CHECK(parse("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n").docs.empty());
	CHECK(parse("--- !u!1 &1\n--- !u!1 &2\nGameObject:\n  m_Name: B\n").docs.size() == 1);
	// A document whose top level is not a map is reported, not silently accepted.
	const ParseResult d = parse("--- !u!1 &1\n- a\n- b\n");
	CHECK(d.docs.empty() && !d.errors.empty());
	// Large ids.
	const ParseResult e = parse("--- !u!1 &8640345783019429781\nGameObject:\n  m_Name: Big\n");
	CHECK(e.docs.size() == 1 && e.docs[0].file_id == 8640345783019429781LL);
	// Negative file ids exist in the wild (-1 style hash ids).
	const ParseResult f = parse("--- !u!1 &-4521345\nGameObject:\n  m_Name: Neg\n");
	CHECK(f.docs.size() == 1 && f.docs[0].file_id == -4521345);
}

static std::string nested(int p_levels, const char *p_open, const char *p_close, const char *p_leaf) {
	std::string s;
	for (int i = 0; i < p_levels; i++) {
		s += p_open;
	}
	s += p_leaf;
	for (int i = 0; i < p_levels; i++) {
		s += p_close;
	}
	return s;
}

static void test_hostile_input() {
	// Very deep flow nesting: must stop with an error, not overflow the stack.
	ParseResult r = parse("--- !u!1 &1\nGameObject:\n  x: " + nested(20000, "[", "]", "1") + "\n");
	CHECK(!r.errors.empty());
	r = parse("--- !u!1 &1\nGameObject:\n  x: " + nested(20000, "{a: ", "}", "1") + "\n");
	CHECK(!r.errors.empty());
	// Very deep block nesting.
	std::string deep = "--- !u!1 &1\nGameObject:\n";
	for (int i = 1; i < 3000; i++) {
		deep += std::string((size_t)i * 2, ' ') + "k" + std::to_string(i) + ":\n";
	}
	deep += std::string(3000 * 2, ' ') + "leaf: 1\n";
	r = parse(deep);
	CHECK(!r.errors.empty());
	// Deep sequence nesting ("- - - - x").
	std::string seq = "--- !u!1 &1\nGameObject:\n  x: ";
	for (int i = 0; i < 3000; i++) {
		seq += "- ";
	}
	seq += "x\n";
	r = parse(seq);
	(void)r; // only has to return
	// Unterminated things.
	CHECK(!parse("--- !u!1 &1\nGameObject:\n  a: \"never closed\n  b: 2\n").errors.empty());
	CHECK(!parse("--- !u!1 &1\nGameObject:\n  a: {x: 1, y: 2\n  b: 2\n").errors.empty());
	CHECK(!parse("--- !u!1 &1\nGameObject:\n  a: [1, 2\n").errors.empty());
	// Stray closers inside flow collections used to loop forever (found by the fuzz test below).
	r = parse("--- !u!1 &1\nGameObject:\n  a: [1}\n  b: 2\n");
	CHECK(!r.errors.empty() && r.docs.size() == 1 && r.docs[0].body.at("b").integer() == 2);
	CHECK(r.docs[0].body.at("a").is_seq() && r.docs[0].body.at("a").size() == 1);
	r = parse("--- !u!1 &1\nGameObject:\n  a: {x: 1, ]\n  b: 2\n");
	CHECK(r.docs.size() == 1 && r.docs[0].body.at("b").integer() == 2);
	r = parse("--- !u!1 &1\nGameObject:\n  a: [}}}}]\n  b: 2\n");
	CHECK(r.docs.size() == 1 && r.docs[0].body.at("b").integer() == 2);
	r = parse("--- !u!1 &1\nGameObject:\n  m_PrefabInstance: {fileID:[100100000}\n  b: 2\n");
	CHECK(r.docs.size() == 1 && r.docs[0].body.at("b").integer() == 2);
	// Garbage keeps going: a bad line is reported and later documents still parse.
	r = parse("--- !u!1 &1\nGameObject:\n  m_Name: A\n  ???\n  m_Layer: 3\n--- !u!1 &2\nGameObject:\n  m_Name: B\n");
	CHECK(r.docs.size() == 2 && r.docs[1].body.at("m_Name").str() == "B");
	// Binary junk.
	std::string junk;
	for (int i = 0; i < 4096; i++) {
		junk.push_back((char)((i * 131 + 7) & 0xFF));
	}
	r = parse(junk);
	(void)r;
	// Many documents.
	std::string many;
	for (int i = 0; i < 5000; i++) {
		many += "--- !u!1 &" + std::to_string(i + 1) + "\nGameObject:\n  m_Name: N" + std::to_string(i) + "\n";
	}
	r = parse(many);
	CHECK(r.docs.size() == 5000 && r.docs[4999].body.at("m_Name").str() == "N4999" && r.docs[4999].file_id == 5000);
	CHECK(r.errors.size() <= 200); // error list is capped
	// The error list is capped even for input made only of errors.
	std::string bad = "--- !u!1 &1\nGameObject:\n  a: 1\n";
	for (int i = 0; i < 2000; i++) {
		bad += "  ???\n";
	}
	r = parse(bad);
	CHECK(r.errors.size() <= 200);
}

static uint32_t g_seed = 12345;
static uint32_t rnd() {
	g_seed = g_seed * 1664525u + 1013904223u;
	return g_seed >> 8;
}

static void test_fuzz() {
	const std::string samples[] = { SCENE, MATERIAL, META, PREFAB_INSTANCE };
	// Every truncation of every sample.
	for (const std::string &s : samples) {
		for (size_t n = 0; n <= s.size(); n++) {
			const ParseResult r = parse(s.substr(0, n));
			(void)r;
		}
	}
	// Random byte edits.
	const char alphabet[] = " :-{}[]#'\"\n\t|>&!%,0a";
	int parsed = 0;
	for (int iter = 0; iter < 6000; iter++) {
		std::string s = samples[rnd() % 4];
		const int edits = 1 + (int)(rnd() % 6);
		for (int e = 0; e < edits && !s.empty(); e++) {
			const size_t pos = rnd() % s.size();
			switch (rnd() % 4) {
				case 0:
					s[pos] = alphabet[rnd() % (sizeof(alphabet) - 1)];
					break;
				case 1:
					s.erase(pos, 1 + rnd() % 8);
					break;
				case 2:
					s.insert(pos, 1, alphabet[rnd() % (sizeof(alphabet) - 1)]);
					break;
				default:
					s.insert(pos, s.substr(rnd() % s.size(), rnd() % 40));
					break;
			}
		}
		const ParseResult r = parse(s);
		parsed += (int)r.docs.size();
	}
	CHECK(parsed > 0);
}

int main() {
	test_scene();
	test_material();
	test_meta_and_implicit_document();
	test_prefab_instance_and_stripped();
	test_scalars();
	test_line_endings_and_odd_input();
	test_hostile_input();
	test_fuzz();
	return finish("test_unity_yaml");
}
