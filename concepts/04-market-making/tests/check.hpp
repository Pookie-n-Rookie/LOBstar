#pragma once
// A tiny test harness shared by the market-making tests.

#include <cmath>
#include <cstdio>

inline int g_failures = 0;

#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

// Floating point compare with an absolute tolerance, printing both values on failure.
#define CHECK_NEAR(a, b, tol)                                                                    \
  do {                                                                                           \
    const double _a = static_cast<double>(a), _b = static_cast<double>(b);                       \
    if (!(std::fabs(_a - _b) <= (tol))) {                                                        \
      std::printf("  FAIL %s:%d  %s = %.9g, expected %.9g\n", __FILE__, __LINE__, #a, _a, _b);   \
      ++g_failures;                                                                              \
    }                                                                                            \
  } while (0)

#define RUN(fn)                                          \
  do {                                                   \
    const int _before = g_failures;                      \
    fn();                                                \
    std::printf("%-44s %s\n", #fn, g_failures == _before ? "ok" : "FAILED"); \
  } while (0)

inline int finish() {
  std::printf(g_failures == 0 ? "all passed\n" : "%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
