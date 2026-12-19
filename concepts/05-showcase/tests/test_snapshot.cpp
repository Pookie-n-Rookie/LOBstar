// The snapshot encoder: the display depends on this exact JSON shape.

#include <cstdio>
#include <cstring>
#include <string>

#include "lobstar/snapshot.hpp"

using namespace lobstar::show;

static int g_fail = 0;
#define CHECK(c)                                                 \
  do {                                                           \
    if (!(c)) {                                                  \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); \
      ++g_fail;                                                  \
    }                                                            \
  } while (0)

static bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

static Snapshot sample() {
  Snapshot s{};
  s.kind = 0;
  s.seq = 7;
  s.ts_ns = 1500000000;
  s.wall_ns = 80000000;
  s.quote_updates = 100;
  s.trade_events = 20;
  s.fills_total = 3;
  s.dropped = 2;
  s.valid = 1;
  s.bid = 267000;
  s.ask = 267001;
  s.bid_qty = 120;
  s.ask_qty = 80;
  s.mid = 267000.5;
  s.signal = -1.25;
  s.signal_ready = 1;
  s.position_lots = -30;
  s.equity_usd = 1.5;
  s.bq = {1, 1, 267000, 10, 55};
  s.aq = {0, 0, 0, 0, 0};
  s.lat_ns[0] = 30.5;
  s.lat_ns[4] = 4000;
  s.lat_samples = 99;
  s.n_fills = 2;
  s.fills[0] = {1000000000, 267000, 4, 0, 0};
  s.fills[1] = {1200000000, 267001, 10, 1, 0};
  return s;
}

static void test_one_line_of_balanced_json() {
  char buf[4096];
  const std::size_t n = to_json(sample(), buf, sizeof buf);
  CHECK(n > 0 && buf[n - 1] == '\n');
  const std::string j(buf, n);
  CHECK(j.find('\n') == j.size() - 1);          // exactly one newline, at the end
  int depth_curly = 0, depth_square = 0;
  for (char c : j) {
    depth_curly += (c == '{') - (c == '}');
    depth_square += (c == '[') - (c == ']');
    CHECK(depth_curly >= 0 && depth_square >= 0);
  }
  CHECK(depth_curly == 0 && depth_square == 0);
  CHECK(j.front() == '{');
}

static void test_fields_and_values() {
  char buf[4096];
  const std::string j(buf, to_json(sample(), buf, sizeof buf));
  CHECK(has(j, "\"t\":\"tick\""));
  CHECK(has(j, "\"seq\":7"));
  CHECK(has(j, "\"bid\":267000,\"ask\":267001"));
  CHECK(has(j, "\"bq\":120,\"aq\":80"));
  CHECK(has(j, "\"sig\":-1.2500"));
  CHECK(has(j, "\"pos\":-30"));
  CHECK(has(j, "\"drop\":2"));
  CHECK(has(j, "\"b\":[1,1,267000,10,55]"));
  CHECK(has(j, "\"a\":[0,0,0,0,0]"));
  CHECK(has(j, "\"fills\":[[1000000000,0,267000,4],[1200000000,1,267001,10]]"));
}

static void test_kinds() {
  char buf[4096];
  Snapshot s = sample();
  s.kind = 1;
  CHECK(has(std::string(buf, to_json(s, buf, sizeof buf)), "\"t\":\"end\""));
  s.kind = 2;
  CHECK(has(std::string(buf, to_json(s, buf, sizeof buf)), "\"t\":\"start\""));
}

static void test_no_fills_gives_empty_list() {
  char buf[4096];
  Snapshot s = sample();
  s.n_fills = 0;
  CHECK(has(std::string(buf, to_json(s, buf, sizeof buf)), "\"fills\":[]}"));
}

static void test_buffer_too_small_returns_zero_instead_of_overflowing() {
  char small[64];
  CHECK(to_json(sample(), small, sizeof small) == 0);
  char exact[4096];
  const std::size_t n = to_json(sample(), exact, sizeof exact);
  char tight[4096];
  CHECK(to_json(sample(), tight, n) == 0);      // needs room for the terminating NUL
  CHECK(to_json(sample(), tight, n + 1) == n);
}

static void test_more_fills_than_capacity_are_clipped() {
  char buf[4096];
  Snapshot s = sample();
  s.n_fills = 100;                               // a corrupt count must not read past the array
  const std::string j(buf, to_json(s, buf, sizeof buf));
  int commas_between = 0;
  const auto pos = j.find("\"fills\":[");
  for (std::size_t i = pos; i < j.size(); ++i) commas_between += j.compare(i, 2, "],") == 0;
  CHECK(commas_between == kMaxFillsPerSnap - 1);
}

#define RUN(fn)                                                         \
  do {                                                                  \
    const int b = g_fail;                                               \
    fn();                                                               \
    std::printf("%-58s %s\n", #fn, g_fail == b ? "ok" : "FAILED");      \
  } while (0)

int main() {
  RUN(test_one_line_of_balanced_json);
  RUN(test_fields_and_values);
  RUN(test_kinds);
  RUN(test_no_fills_gives_empty_list);
  RUN(test_buffer_too_small_returns_zero_instead_of_overflowing);
  RUN(test_more_fills_than_capacity_are_clipped);
  std::printf(g_fail == 0 ? "all passed\n" : "%d check(s) failed\n", g_fail);
  return g_fail == 0 ? 0 : 1;
}
