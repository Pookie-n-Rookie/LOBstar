// SPSC queue tests: single-thread semantics, then two-thread stress with integrity checks.
// Run under ThreadSanitizer (-DLOBSTAR_TSAN=ON) too: a missing acquire/release would be reported as a race.

#include <cstdint>
#include <cstdio>
#include <thread>

#include "lobstar/mutex_queue.hpp"
#include "lobstar/spsc_queue.hpp"

using lobstar::MutexQueue;
using lobstar::SpscQueue;

static int g_fail = 0;
#define CHECK(c)                                                  \
  do {                                                            \
    if (!(c)) {                                                   \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);  \
      ++g_fail;                                                   \
    }                                                             \
  } while (0)

// 32 bytes with redundant fields: a torn or stale read shows up as a mismatch.
struct Item {
  std::uint64_t seq;
  std::uint64_t a, b, c;
  static Item make(std::uint64_t s) { return {s, s * 3 + 1, ~s, s ^ 0x9e3779b97f4a7c15ULL}; }
  bool valid(std::uint64_t expect_seq) const {
    return seq == expect_seq && a == seq * 3 + 1 && b == ~seq && c == (seq ^ 0x9e3779b97f4a7c15ULL);
  }
};

static void test_capacity_rounds_up_to_power_of_two() {
  CHECK(SpscQueue<int>(1).capacity() == 2);
  CHECK(SpscQueue<int>(3).capacity() == 4);
  CHECK(SpscQueue<int>(8).capacity() == 8);
  CHECK(SpscQueue<int>(1000).capacity() == 1024);
}

static void test_empty_full_and_fifo_order() {
  SpscQueue<int> q(4);
  int v = -1;
  CHECK(!q.try_pop(v));                       // empty
  for (int i = 0; i < 4; ++i) CHECK(q.try_push(i));
  CHECK(!q.try_push(99));                     // full: all 4 slots usable, none wasted
  CHECK(q.size_approx() == 4);
  for (int i = 0; i < 4; ++i) {
    CHECK(q.try_pop(v) && v == i);            // first in, first out
  }
  CHECK(!q.try_pop(v));
}

static void test_wrap_around_many_times() {
  SpscQueue<std::uint64_t> q(8);
  std::uint64_t next_in = 0, next_out = 0, v = 0;
  for (int round = 0; round < 1000; ++round) {
    const int burst = 1 + round % 8;          // varying fill levels, crossing the wrap point
    for (int i = 0; i < burst; ++i) CHECK(q.try_push(next_in++));
    for (int i = 0; i < burst; ++i) {
      CHECK(q.try_pop(v) && v == next_out);
      ++next_out;
    }
  }
}

static void test_full_then_free_one_slot_allows_one_push() {
  SpscQueue<int> q(2);
  int v = 0;
  CHECK(q.try_push(1) && q.try_push(2) && !q.try_push(3));
  CHECK(q.try_pop(v) && v == 1);
  CHECK(q.try_push(3) && !q.try_push(4));     // the producer's cached head must refresh to see the free slot
  CHECK(q.try_pop(v) && v == 2);
  CHECK(q.try_pop(v) && v == 3);
}

template <class Q>
static void stress(std::size_t capacity, std::uint64_t n) {
  Q q(capacity);
  std::uint64_t bad = 0, received = 0;
  std::thread consumer([&] {
    Item it{};
    std::uint64_t expect = 0;
    while (expect < n) {
      if (q.try_pop(it)) {
        if (!it.valid(expect)) ++bad;         // wrong order, lost, duplicated or torn
        ++expect;
        ++received;
      }
    }
  });
  std::thread producer([&] {
    for (std::uint64_t i = 0; i < n; ++i) {
      const Item it = Item::make(i);
      while (!q.try_push(it)) {
      }
    }
  });
  producer.join();
  consumer.join();
  CHECK(bad == 0);
  CHECK(received == n);
}

static void test_two_threads_spsc_tiny_ring() { stress<SpscQueue<Item>>(2, 300000); }
static void test_two_threads_spsc_small_ring() { stress<SpscQueue<Item>>(64, 1000000); }
static void test_two_threads_spsc_large_ring() { stress<SpscQueue<Item>>(1 << 16, 1000000); }
static void test_two_threads_mutex_baseline() { stress<MutexQueue<Item>>(64, 300000); }

#define RUN(fn)                                                       \
  do {                                                                \
    const int before = g_fail;                                        \
    fn();                                                             \
    std::printf("%-44s %s\n", #fn, g_fail == before ? "ok" : "FAILED"); \
  } while (0)

int main() {
  RUN(test_capacity_rounds_up_to_power_of_two);
  RUN(test_empty_full_and_fifo_order);
  RUN(test_wrap_around_many_times);
  RUN(test_full_then_free_one_slot_allows_one_push);
  RUN(test_two_threads_spsc_tiny_ring);
  RUN(test_two_threads_spsc_small_ring);
  RUN(test_two_threads_spsc_large_ring);
  RUN(test_two_threads_mutex_baseline);
  std::printf(g_fail == 0 ? "all passed\n" : "%d check(s) failed\n", g_fail);
  return g_fail == 0 ? 0 : 1;
}
