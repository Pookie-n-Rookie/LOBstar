// First latency benchmark for the order book.
//
//   bench_book [num_ops]
//
// Replays a pre-generated stream of operations, times each call in CPU cycles, and
// reports percentiles per operation type. The full timing and histogram machinery
// arrives in concept 02; this is a deliberately small version of it.
//
// What the numbers are: time inside one call on this machine, in a warm cache, with
// the timing overhead subtracted. They are not exchange tick-to-trade numbers.

#include <x86intrin.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "lobstar/order_book.hpp"

using namespace lobstar;

namespace {

inline std::uint64_t cycles() {
  _mm_lfence();
  const std::uint64_t t = __rdtsc();
  _mm_lfence();
  return t;
}

double cycles_per_ns() {
  using clock = std::chrono::steady_clock;
  const auto t0 = clock::now();
  const std::uint64_t c0 = cycles();
  while (std::chrono::duration<double>(clock::now() - t0).count() < 0.25) {
  }
  const std::uint64_t c1 = cycles();
  const double ns = std::chrono::duration<double, std::nano>(clock::now() - t0).count();
  return static_cast<double>(c1 - c0) / ns;
}

std::string cpu_model() {
  std::ifstream f("/proc/cpuinfo");
  std::string line;
  while (std::getline(f, line)) {
    if (line.rfind("model name", 0) == 0) {
      const auto p = line.find(':');
      if (p != std::string::npos) return line.substr(p + 2);
    }
  }
  return "unknown";
}

enum class Kind : std::uint8_t { AddRest, AddCross, Cancel, Market };

struct Op {
  Kind kind;
  Side side;
  OrderId id;
  Price price;
  Qty qty;
};

inline Status apply(OrderBook& b, const Op& op) {
  switch (op.kind) {
    case Kind::AddRest:
    case Kind::AddCross: return b.add_limit(op.id, op.side, op.price, op.qty);
    case Kind::Cancel: return b.cancel(op.id);
    case Kind::Market: return b.add_market(op.id, op.side, op.qty);
  }
  return Status::Ok;
}

// Builds the operation stream by running a scratch book alongside the generator, so
// every cancel targets an order that is really resting at that moment. The stream is
// fixed before timing starts, so the timed loop does no random-number work.
std::vector<Op> make_ops(std::size_t n, std::uint64_t seed, const BookConfig& cfg) {
  std::mt19937_64 rng(seed);
  auto rnd = [&](std::uint64_t k) { return rng() % k; };
  OrderBook scratch(cfg);
  std::vector<Op> ops;
  ops.reserve(n);
  std::vector<OrderId> live;  // candidates for cancel; stale entries are dropped lazily
  OrderId next_id = 1;
  Price mid = 5000;
  while (ops.size() < n) {
    mid = std::clamp<Price>(mid + static_cast<Price>(rnd(3)) - 1, 4800, 5200);
    const std::uint64_t r = rnd(100);
    Op op{};
    if (r < 45) {  // passive limit order that rests
      const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
      const Price off = 1 + static_cast<Price>(rnd(30));
      const Price price = side == Side::Buy ? mid - off : mid + off;
      op = {Kind::AddRest, side, next_id++, price, static_cast<Qty>(1 + rnd(100))};
    } else if (r < 75) {  // cancel a random order that is still resting
      OrderId victim = kInvalidOrderId;
      while (!live.empty()) {
        const std::size_t k = rnd(live.size());
        const OrderId cand = live[k];
        live[k] = live.back();
        live.pop_back();
        if (scratch.contains(cand)) {
          victim = cand;
          break;
        }
      }
      if (victim == kInvalidOrderId) continue;  // nothing to cancel yet; draw again
      op = {Kind::Cancel, Side::Buy, victim, 0, 0};
    } else if (r < 90) {  // aggressive limit order that crosses
      const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
      const Price price = side == Side::Buy ? mid + 3 : mid - 3;
      op = {Kind::AddCross, side, next_id++, price, static_cast<Qty>(1 + rnd(150))};
    } else {  // market order
      op = {Kind::Market, rnd(2) == 0 ? Side::Buy : Side::Sell, next_id++, 0, static_cast<Qty>(1 + rnd(200))};
    }
    scratch.clear_trades();
    apply(scratch, op);
    if (op.kind == Kind::AddRest && scratch.contains(op.id)) live.push_back(op.id);
    ops.push_back(op);
  }
  return ops;
}

struct Stats {
  std::vector<std::uint64_t> samples;
  void print(const char* name, double cpn, std::uint64_t overhead) {
    if (samples.empty()) {
      std::printf("%-22s no samples\n", name);
      return;
    }
    std::sort(samples.begin(), samples.end());
    auto pct = [&](double p) {
      const std::size_t i = std::min(samples.size() - 1, static_cast<std::size_t>(p * static_cast<double>(samples.size())));
      const std::uint64_t c = samples[i] > overhead ? samples[i] - overhead : 0;
      return static_cast<double>(c) / cpn;
    };
    std::printf("%-22s %9zu  %7.0f %7.0f %7.0f %8.0f %9.0f\n", name, samples.size(), pct(0.50), pct(0.90), pct(0.99),
                pct(0.999), pct(1.0));
  }
};

}  // namespace

int main(int argc, char** argv) {
  const std::size_t n = argc > 1 ? static_cast<std::size_t>(std::strtoull(argv[1], nullptr, 10)) : 2000000;
  const std::size_t warmup = n / 10;
  const BookConfig cfg{4000, 2048, 1u << 17};  // 131072 orders: 4 MB of orders, 4 MB of id table

  const double cpn = cycles_per_ns();

  // Cost of the timing itself: two back-to-back reads with nothing in between.
  std::vector<std::uint64_t> ov(100000);
  for (auto& v : ov) {
    const std::uint64_t a = cycles();
    const std::uint64_t b = cycles();
    v = b - a;
  }
  std::sort(ov.begin(), ov.end());
  const std::uint64_t overhead = ov[ov.size() / 2];

  const std::vector<Op> ops = make_ops(n, 42, cfg);

  // Pass 1: per-operation timing.
  OrderBook book(cfg);
  Stats s_rest, s_cross, s_cancel, s_market;
  std::uint64_t trades = 0;
  for (std::size_t i = 0; i < ops.size(); ++i) {
    const Op& op = ops[i];
    book.clear_trades();
    const std::uint64_t t0 = cycles();
    const Status st = apply(book, op);
    const std::uint64_t t1 = cycles();
    trades += book.trades().size();
    if (i < warmup || st != Status::Ok) continue;
    const std::uint64_t d = t1 - t0;
    switch (op.kind) {
      case Kind::AddRest:
      case Kind::AddCross: (book.trades().empty() ? s_rest : s_cross).samples.push_back(d); break;
      case Kind::Cancel: s_cancel.samples.push_back(d); break;
      case Kind::Market: s_market.samples.push_back(d); break;
    }
  }

  // Pass 2: throughput with no per-operation timing.
  OrderBook book2(cfg);
  const auto w0 = std::chrono::steady_clock::now();
  for (const Op& op : ops) {
    book2.clear_trades();
    apply(book2, op);
  }
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - w0).count();

  std::printf("cpu        : %s\n", cpu_model().c_str());
#if defined(__clang__)
  std::printf("compiler   : clang %d.%d.%d\n", __clang_major__, __clang_minor__, __clang_patchlevel__);
#else
  std::printf("compiler   : gcc %d.%d.%d\n", __GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__);
#endif
#ifdef NDEBUG
  std::printf("build      : optimized\n");
#else
  std::printf("build      : NOT optimized (numbers are meaningless)\n");
#endif
  std::printf("tsc        : %.3f cycles/ns   timing overhead: %llu cycles (%.1f ns, subtracted)\n", cpn,
              static_cast<unsigned long long>(overhead), static_cast<double>(overhead) / cpn);
  std::printf("operations : %zu (first %zu are warm-up)   trades produced: %llu\n", n, warmup,
              static_cast<unsigned long long>(trades));
  std::printf("\nlatency in nanoseconds per call (warm cache, timing overhead removed)\n");
  std::printf("%-22s %9s  %7s %7s %7s %8s %9s\n", "operation", "count", "p50", "p90", "p99", "p99.9", "max");
  s_rest.print("add (rests)", cpn, overhead);
  s_cross.print("add (matches)", cpn, overhead);
  s_cancel.print("cancel", cpn, overhead);
  s_market.print("market", cpn, overhead);
  std::printf("\nthroughput : %.2f million ops/s  (%zu ops in %.3f s, no per-op timing)\n",
              static_cast<double>(ops.size()) / secs / 1e6, ops.size(), secs);
  std::printf("final book : %zu resting orders\n", book.order_count());
  return 0;
}
