// Runs the engine-free import pipeline (modules/extra_formats) on the smoke-test files and prints what the
// engine's importer is expected to produce, as JSON. The smoke test compares the real editor against this.
// build: g++ -std=c++17 -I<engine>/modules/extra_formats expected_gen.cpp -o expected_gen
// usage: expected_gen <assets_dir>   (prints JSON to stdout)
#include "extra_import.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace ExtraFormats;

static int emit(const std::string &dir, const char *name, ImportSettings s, bool first) {
	std::ifstream f(dir + "/" + name, std::ios::binary);
	std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	FileKind k = kind_from_extension(std::string(name).substr(std::string(name).rfind('.') + 1));
	ImportedMesh m = load_mesh(k, data.data(), data.size(), s);
	if (!m.ok) {
		fprintf(stderr, "expected_gen: %s failed: %s\n", name, m.error.c_str());
		return 1;
	}
	float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
	for (size_t i = 0; i < m.mesh.vertex_count(); i++) {
		for (int a = 0; a < 3; a++) {
			float v = m.mesh.positions[i * 3 + a];
			mn[a] = v < mn[a] ? v : mn[a];
			mx[a] = v > mx[a] ? v : mx[a];
		}
	}
	printf("%s  \"%s\": {\"triangles\": %zu, \"has_colors\": %s, \"min\": [%.6f, %.6f, %.6f], \"max\": [%.6f, %.6f, %.6f]}",
			first ? "" : ",\n", name, m.mesh.triangle_count(), m.mesh.colors.empty() ? "false" : "true", mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
	return 0;
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: expected_gen <assets_dir>\n");
		return 2;
	}
	std::string dir = argv[1];
	printf("{\n");
	int bad = 0;
	// These settings are the importer's defaults (EditorSceneFormatImporterExtraMesh::get_import_options).
	ImportSettings stl;
	stl.scale = 1.0f;
	stl.z_up = true;
	ImportSettings ply;
	ply.scale = 1.0f;
	ply.z_up = false;
	ImportSettings vox;
	vox.scale = 0.1f;
	vox.ground_origin = true;
	bad += emit(dir, "box.stl", stl, true);
	bad += emit(dir, "quad.ply", ply, false);
	bad += emit(dir, "block.vox", vox, false);
	printf("\n}\n");
	return bad ? 1 : 0;
}
