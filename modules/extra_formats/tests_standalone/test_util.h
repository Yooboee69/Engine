#pragma once

// Tiny assertion harness for the standalone (engine-free) tests. Not part of the engine build.

#include <cmath>
#include <cstdio>
#include <string>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond)                                                            \
	do {                                                                       \
		g_checks++;                                                            \
		if (!(cond)) {                                                         \
			g_failures++;                                                      \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
		}                                                                      \
	} while (0)

#define CHECK_EQ_STR(a, b)                                                                           \
	do {                                                                                             \
		g_checks++;                                                                                  \
		const std::string _a = (a), _b = (b);                                                        \
		if (_a != _b) {                                                                              \
			g_failures++;                                                                            \
			std::printf("FAIL %s:%d: %s == %s\n  got:  [%s]\n  want: [%s]\n", __FILE__, __LINE__, #a, #b, _a.c_str(), _b.c_str()); \
		}                                                                                            \
	} while (0)

#define CHECK_NEAR(a, b, eps)                                                                        \
	do {                                                                                             \
		g_checks++;                                                                                  \
		const double _x = (a), _y = (b);                                                             \
		if (!(std::fabs(_x - _y) <= (eps))) {                                                        \
			g_failures++;                                                                            \
			std::printf("FAIL %s:%d: %s ~ %s (%g vs %g)\n", __FILE__, __LINE__, #a, #b, _x, _y);     \
		}                                                                                            \
	} while (0)

static int finish(const char *p_name) {
	std::printf("%s: %d checks, %d failures\n", p_name, g_checks, g_failures);
	return g_failures == 0 ? 0 : 1;
}
