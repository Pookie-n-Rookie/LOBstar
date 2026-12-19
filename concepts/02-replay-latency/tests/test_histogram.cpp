// Histogram: exact for small values, within 1/128 for large ones, correct percentiles.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#include "lobstar/histogram.hpp"

using namespace lobstar;

static int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

static void test_empty() {
  Histogram h;
  CHECK(h.count() == 0);
  CHECK(h.percentile(50) == 0);
  CHECK(h.min() == 0);
  CHECK(h.max() == 0);
  CHECK(h.mean() == 0.0);
}

static void test_small_values_are_exact() {
  Histogram h;
  for (std::uint64_t v = 1; v <= 100; ++v) h.record(v);
  CHECK(h.count() == 100);
  CHECK(h.min() == 1);
  CHECK(h.max() == 100);
  CHECK(h.percentile(50) == 50);
  CHECK(h.percentile(90) == 90);
  CHECK(h.percentile(99) == 99);
  CHECK(h.percentile(100) == 100);
  CHECK(h.percentile(0) == 1);
  CHECK(h.mean() == 50.5);
}

static void test_single_value() {
  Histogram h;
  h.record(12345);
  for (double p : {0.0, 1.0, 50.0, 99.9, 100.0}) CHECK(h.percentile(p) == 12345);
}

static void test_bucket_arithmetic() {
  // Every value maps into a bucket whose bounds contain it, and bucket width <= value/128.
  std::mt19937_64 rng(5);
  for (int i = 0; i < 200000; ++i) {
    const unsigned bits = 1 + static_cast<unsigned>(rng() % 63);
    const std::uint64_t v = rng() >> (64 - bits);
    const std::size_t idx = Histogram::index_of(v);
    CHECK(idx < Histogram::kBuckets);
    const std::uint64_t lo = Histogram::lowest_equivalent(idx);
    const std::uint64_t hi = Histogram::highest_equivalent(idx);
    CHECK(lo <= v && v <= hi);
    if (v >= 256) CHECK((hi - lo + 1) * Histogram::kSub <= v + (hi - lo + 1));  // width <= v / 128 (roughly)
    if (g_failures > 20) return;
  }
  // Buckets tile the number line with no gaps and no overlaps.
  for (std::size_t i = 0; i + 1 < Histogram::kBuckets; ++i) {
    CHECK(Histogram::highest_equivalent(i) + 1 == Histogram::lowest_equivalent(i + 1));
    if (g_failures > 20) return;
  }
  CHECK(Histogram::index_of(~std::uint64_t{0}) == Histogram::kBuckets - 1);
}

static void test_percentiles_match_sorted_reference() {
  std::mt19937_64 rng(9);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<std::uint64_t> data;
  Histogram h;
  for (int i = 0; i < 300000; ++i) {
    // Log-uniform from 1 to about 1e9: a stress test across many magnitudes.
    const auto v = static_cast<std::uint64_t>(std::exp(u(rng) * 20.7));
    data.push_back(v);
    h.record(v);
  }
  std::sort(data.begin(), data.end());
  for (double p : {1.0, 10.0, 50.0, 90.0, 99.0, 99.9, 99.99}) {
    auto rank = static_cast<std::size_t>(std::ceil(p / 100.0 * static_cast<double>(data.size())));
    if (rank < 1) rank = 1;
    const std::uint64_t exact = data[rank - 1];
    const std::uint64_t got = h.percentile(p);
    const double tol = static_cast<double>(exact) / 128.0 + 1.0;
    const bool ok = got >= exact && static_cast<double>(got - exact) <= tol;  // never under, over by < 0.8%
    if (!ok) std::printf("  p%.2f exact=%llu got=%llu\n", p, static_cast<unsigned long long>(exact), static_cast<unsigned long long>(got));
    CHECK(ok);
  }
  CHECK(h.percentile(100) == data.back());
  CHECK(h.min() == data.front());
  CHECK(h.max() == data.back());
}

static void test_merge() {
  std::mt19937_64 rng(3);
  Histogram a, b, both;
  for (int i = 0; i < 50000; ++i) {
    const std::uint64_t v = rng() % 1000000;
    (i % 2 ? a : b).record(v);
    both.record(v);
  }
  a.merge(b);
  CHECK(a.count() == both.count());
  CHECK(a.min() == both.min());
  CHECK(a.max() == both.max());
  for (double p : {50.0, 99.0, 99.9, 100.0}) CHECK(a.percentile(p) == both.percentile(p));
  CHECK(std::fabs(a.mean() - both.mean()) < 1e-6);
}

static void test_tail_is_visible() {
  // 999 fast samples and 1 slow one: the mean hides it, p99.9 and max show it.
  Histogram h;
  for (int i = 0; i < 9990; ++i) h.record(30);
  for (int i = 0; i < 10; ++i) h.record(50000);
  CHECK(h.percentile(50) == 30);
  CHECK(h.percentile(99) == 30);
  CHECK(h.percentile(99.95) >= 50000 * 127 / 128);
  CHECK(h.max() == 50000);
  CHECK(h.mean() < 100.0);  // the average looks harmless
}

int main() {
  struct T {
    const char* name;
    void (*fn)();
  };
  const T tests[] = {
      {"empty", test_empty},
      {"small_values_are_exact", test_small_values_are_exact},
      {"single_value", test_single_value},
      {"bucket_arithmetic", test_bucket_arithmetic},
      {"percentiles_match_sorted_reference", test_percentiles_match_sorted_reference},
      {"merge", test_merge},
      {"tail_is_visible", test_tail_is_visible},
  };
  for (const T& t : tests) {
    const int before = g_failures;
    t.fn();
    std::printf("%-38s %s\n", t.name, g_failures == before ? "ok" : "FAILED");
  }
  std::printf("\n%s (%d failed checks)\n", g_failures == 0 ? "ALL PASSED" : "FAILURES", g_failures);
  return g_failures == 0 ? 0 : 1;
}
