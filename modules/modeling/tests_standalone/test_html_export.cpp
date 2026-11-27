/**************************************************************************/
/*  test_html_export.cpp                                                  */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

// Builds a sample viewer page: a subdivided ("curved") cube painted through the paint core.
// Usage: test_html_export <output.html>
#include "../html_export.h"
#include "../mesh_core.h"
#include "../paint_core.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>

static uint32_t crc32(const uint8_t *d, size_t n, uint32_t c = 0) {
	c = ~c;
	for (size_t i = 0; i < n; i++) {
		c ^= d[i];
		for (int k = 0; k < 8; k++) {
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
		}
	}
	return ~c;
}

// Minimal PNG writer (stored deflate blocks) so the test needs no external library.
static std::vector<uint8_t> png(const PaintCore::Canvas &cv) {
	std::vector<uint8_t> raw;
	for (int y = 0; y < cv.height; y++) {
		raw.push_back(0);
		raw.insert(raw.end(), cv.px(0, y), cv.px(0, y) + cv.width * 4);
	}
	std::vector<uint8_t> z = { 0x78, 0x01 };
	for (size_t i = 0; i < raw.size(); i += 65535) {
		const size_t n = std::min<size_t>(65535, raw.size() - i);
		z.push_back(i + n >= raw.size() ? 1 : 0);
		z.push_back(n & 255);
		z.push_back(n >> 8);
		z.push_back(~n & 255);
		z.push_back((~n >> 8) & 255);
		z.insert(z.end(), raw.begin() + i, raw.begin() + i + n);
	}
	uint32_t a = 1, b = 0;
	for (uint8_t v : raw) {
		a = (a + v) % 65521;
		b = (b + a) % 65521;
	}
	const uint32_t ad = (b << 16) | a;
	for (int s = 24; s >= 0; s -= 8) {
		z.push_back((ad >> s) & 255);
	}
	std::vector<uint8_t> out = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
	auto chunk = [&](const char *type, const std::vector<uint8_t> &data) {
		for (int s = 24; s >= 0; s -= 8) {
			out.push_back((data.size() >> s) & 255);
		}
		std::vector<uint8_t> body(type, type + 4);
		body.insert(body.end(), data.begin(), data.end());
		out.insert(out.end(), body.begin(), body.end());
		const uint32_t c = crc32(body.data(), body.size());
		for (int s = 24; s >= 0; s -= 8) {
			out.push_back((c >> s) & 255);
		}
	};
	std::vector<uint8_t> ihdr;
	for (int v : { cv.width, cv.height }) {
		for (int s = 24; s >= 0; s -= 8) {
			ihdr.push_back((v >> s) & 255);
		}
	}
	ihdr.insert(ihdr.end(), { 8, 6, 0, 0, 0 });
	chunk("IHDR", ihdr);
	chunk("IDAT", z);
	chunk("IEND", {});
	return out;
}

int main(int argc, char **argv) {
	assert(HtmlExport::base64_encode((const uint8_t *)"", 0) == "");
	assert(HtmlExport::base64_encode((const uint8_t *)"f", 1) == "Zg==");
	assert(HtmlExport::base64_encode((const uint8_t *)"fo", 2) == "Zm8=");
	assert(HtmlExport::base64_encode((const uint8_t *)"foo", 3) == "Zm9v");
	assert(HtmlExport::base64_encode((const uint8_t *)"foobar", 6) == "Zm9vYmFy");
	assert(HtmlExport::escape_html("<a href=\"x\">&'") == "&lt;a href=&quot;x&quot;&gt;&amp;&#39;");

	// Curved cube: 3x subdivided cube, scaled up, bent a little.
	ModelCore::Mesh m = ModelCore::make_cube(ModelCore::V3(2, 2, 2));
	for (int i = 0; i < 3; i++) {
		m = ModelCore::subdivide_catmull_clark(m);
	}
	ModelCore::inflate(m, 0.0);
	ModelCore::Buffers b = ModelCore::to_buffers(m, 180.0);

	PaintCore::Canvas tex;
	tex.resize(384, 256);
	PaintCore::fill(tex, 230, 226, 214, 255);
	PaintCore::Brush br;
	br.radius = 14;
	br.hardness = 0.6f;
	br.r = 200;
	br.g = 40;
	br.b = 50;
	for (int cell = 0; cell < 6; cell++) {
		const float cx = ((cell % 3) + 0.5f) * 128.0f, cy = ((cell / 3) + 0.5f) * 128.0f;
		br.r = (uint8_t)(60 + 30 * cell);
		br.g = (uint8_t)(200 - 25 * cell);
		br.b = (uint8_t)(90 + 20 * cell);
		PaintCore::stroke(tex, cx - 40, cy - 30, cx + 40, cy + 30, br);
		PaintCore::stroke(tex, cx - 40, cy + 30, cx + 40, cy - 30, br);
	}
	std::vector<uint8_t> file = png(tex);
	HtmlExport::Options opt;
	opt.title = "Curved cube <test & \"demo\">";
	std::string html = HtmlExport::build_html(b.positions, b.normals, b.uvs, b.indices, file.data(), file.size(), opt);
	assert(html.find("<!doctype html>") == 0);
	assert(html.find("Curved cube &lt;test &amp; &quot;demo&quot;&gt;") != std::string::npos);
	assert(html.find("</script>") == html.rfind("</script>")); // data can never close the script tag
	assert(html.find("<script src") == std::string::npos && html.find("http://") == std::string::npos && html.find("https://") == std::string::npos); // fully offline
	if (argc > 1) {
		FILE *f = fopen(argv[1], "wb");
		assert(f);
		fwrite(html.data(), 1, html.size(), f);
		fclose(f);
		printf("wrote %s (%zu bytes, %zu vertices, %zu triangles)\n", argv[1], html.size(), b.positions.size() / 3, b.indices.size() / 3);
	}
	// Without texture and without UVs / normals still produces a page.
	std::string bare = HtmlExport::build_html(b.positions, {}, {}, b.indices, nullptr, 0, HtmlExport::Options());
	assert(bare.find("t:null") != std::string::npos);
	printf("all html_export tests passed\n");
	return 0;
}
