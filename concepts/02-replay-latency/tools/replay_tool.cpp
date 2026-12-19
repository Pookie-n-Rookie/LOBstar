// replay_tool: replay an event file through the order book and report per-stage latency.
//
//   replay_tool <file.lobev> [--mode fast|scaled] [--speed X] [--repeat N] [--pin CPU]
//
//   --mode scaled --speed 10   replay at 10x recorded speed (sleeps between events)
//   --repeat N                 run the timed pass N times on fresh books and merge the
//                              histograms (steadier tail percentiles)
//   --pin CPU                  pin the thread to one core
//
// Latency is measured in CPU cycles per stage and shown in nanoseconds. The cost of the
// timing itself is measured first and subtracted. A second untimed pass reports the
// raw throughput.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "lobstar/event_file.hpp"
#include "lobstar/replay.hpp"
#include "lobstar/timing.hpp"

using namespace lobstar;

namespace {

void print_row(const char* name, const Histogram& h, double cpn) {
  if (h.count() == 0) {
    std::printf("%-10s no samples\n", name);
    return;
  }
  auto ns = [&](double p) { return static_cast<double>(h.percentile(p)) / cpn; };
  std::printf("%-10s %11llu  %7.1f %7.1f %7.1f %8.1f %9.1f %9.1f\n", name,
              static_cast<unsigned long long>(h.count()), h.mean() / cpn, ns(50), ns(90), ns(99), ns(99.9), ns(100));
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <file.lobev> [--mode fast|scaled] [--speed X] [--repeat N] [--pin CPU]\n", argv[0]);
    return 2;
  }
  const std::string path = argv[1];
  ReplayOptions opt;
  int repeat = 1;
  int pin = -1;
  for (int i = 2; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--mode") opt.mode = std::strcmp(next(), "scaled") == 0 ? ClockMode::Scaled : ClockMode::Fast;
    else if (a == "--speed") opt.speed = std::strtod(next(), nullptr);
    else if (a == "--repeat") repeat = std::atoi(next());
    else if (a == "--pin") pin = std::atoi(next());
    else {
      std::fprintf(stderr, "unknown option: %s\n", a.c_str());
      return 2;
    }
  }
  if (opt.speed <= 0.0) opt.speed = 1.0;
  if (repeat < 1) repeat = 1;

  std::string err;
  const auto file = EventFile::open(path, &err);
  if (!file) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }
  if (!file->timestamps_sorted()) {
    std::fprintf(stderr, "error: timestamps go backwards; replay needs ordered events\n");
    return 1;
  }
  const FileHeader& h = file->header();
  const auto events = file->events();
  const BookConfig cfg = book_config_of(h);

  if (pin >= 0 && !timing::pin_to_cpu(pin)) std::fprintf(stderr, "warning: could not pin to cpu %d\n", pin);

  const double cpn = timing::calibrate_cycles_per_ns();
  const std::uint64_t overhead = timing::overhead_cycles();
  opt.overhead_cycles = overhead;
  opt.warmup_events = events.size() / 10;

  std::printf("file        : %s\n", path.c_str());
  std::printf("events      : %llu   window: price %d..%d (%u ticks)   book capacity: %u orders\n",
              static_cast<unsigned long long>(h.event_count), h.min_price,
              h.min_price + static_cast<Price>(h.num_levels) - 1, h.num_levels, h.max_orders);
  std::printf("cpu         : %s\n", timing::cpu_model().c_str());
#if defined(__clang__)
  std::printf("compiler    : clang %d.%d.%d\n", __clang_major__, __clang_minor__, __clang_patchlevel__);
#else
  std::printf("compiler    : gcc %d.%d.%d\n", __GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__);
#endif
#ifdef NDEBUG
  std::printf("build       : optimized\n");
#else
  std::printf("build       : NOT optimized (numbers are meaningless)\n");
#endif
  std::printf("tsc         : %.3f cycles/ns, invariant: %s, read overhead %llu cycles (%.1f ns, subtracted)\n", cpn,
              timing::tsc_invariant() ? "yes" : "NO (timing may drift)", static_cast<unsigned long long>(overhead),
              static_cast<double>(overhead) / cpn);
  char speed_txt[32] = "";
  if (opt.mode == ClockMode::Scaled) std::snprintf(speed_txt, sizeof speed_txt, " x%g", opt.speed);
  char pin_txt[16] = "no";
  if (pin >= 0) std::snprintf(pin_txt, sizeof pin_txt, "cpu %d", pin);
  std::printf("mode        : %s%s   pinned: %s\n", opt.mode == ClockMode::Fast ? "fast" : "scaled", speed_txt, pin_txt);

  // Timed passes.
  ReplayStats agg;
  std::uint64_t first_hash = 0;
  bool deterministic = true;
  for (int r = 0; r < repeat; ++r) {
    OrderBook book(cfg);
    ReplayStats s = replay<true>(events, book, h.min_price, opt);
    if (r == 0) {
      first_hash = s.trade_hash;
      agg.events = s.events;
      agg.applied_ok = s.applied_ok;
      agg.rejected = s.rejected;
      agg.malformed = s.malformed;
      agg.trade_events = s.trade_events;
      agg.trades = s.trades;
      agg.trade_hash = s.trade_hash;
      agg.max_lateness_ns = s.max_lateness_ns;
      agg.wall_seconds = s.wall_seconds;
      const TopOfBook top = read_top(book);
      std::printf("final book  : %zu resting orders\n", book.order_count());
      std::printf("final touch : bid %s%d x %llu   ask %s%d x %llu   (price in ticks, size in lots)\n",
                  top.has_bid ? "" : "none ", top.has_bid ? top.bid : 0, static_cast<unsigned long long>(top.bid_qty),
                  top.has_ask ? "" : "none ", top.has_ask ? top.ask : 0, static_cast<unsigned long long>(top.ask_qty));
    } else if (s.trade_hash != first_hash) {
      deterministic = false;
    }
    agg.decode.merge(s.decode);
    agg.apply.merge(s.apply);
    agg.touch.merge(s.touch);
    agg.features.merge(s.features);
    agg.total.merge(s.total);
  }

  std::printf("\nresults     : %llu ok, %llu rejected by the book, %llu malformed, %llu trade records, %llu fills\n",
              static_cast<unsigned long long>(agg.applied_ok), static_cast<unsigned long long>(agg.rejected),
              static_cast<unsigned long long>(agg.malformed), static_cast<unsigned long long>(agg.trade_events),
              static_cast<unsigned long long>(agg.trades));
  std::printf("determinism : fill checksum %016llx%s\n", static_cast<unsigned long long>(agg.trade_hash),
              repeat > 1 ? (deterministic ? "  (identical on every repeat)" : "  MISMATCH BETWEEN REPEATS") : "");
  if (opt.mode == ClockMode::Scaled) {
    std::printf("pacing      : worst lateness behind schedule %.1f us\n", static_cast<double>(agg.max_lateness_ns) / 1e3);
  }

  std::printf("\nper-stage latency in nanoseconds (timing overhead removed; first 10%% of events are warm-up)\n");
  std::printf("%-10s %11s  %7s %7s %7s %8s %9s %9s\n", "stage", "samples", "mean", "p50", "p90", "p99", "p99.9", "max");
  print_row("decode", agg.decode, cpn);
  print_row("apply", agg.apply, cpn);
  print_row("touch", agg.touch, cpn);
  print_row("features", agg.features, cpn);
  print_row("total", agg.total, cpn);

  // Untimed pass: raw throughput.
  // Small files are replayed repeatedly (fresh book each pass) until enough events have run
  // for the rate to mean something.
  if (opt.mode == ClockMode::Fast && !events.empty()) {
    const std::uint64_t passes = std::max<std::uint64_t>(1, 5'000'000 / events.size());
    double secs = 0.0;
    std::uint64_t n = 0;
    for (std::uint64_t p = 0; p < passes; ++p) {
      OrderBook book(cfg);
      const ReplayStats s = replay<false>(events, book, h.min_price, opt);
      secs += s.wall_seconds;
      n += s.events;
    }
    std::printf("\nthroughput  : %.2f million events/s  (%llu events over %llu pass%s, %.3f s, no per-event timing)\n",
                static_cast<double>(n) / secs / 1e6, static_cast<unsigned long long>(n),
                static_cast<unsigned long long>(passes), passes == 1 ? "" : "es", secs);
  }
  return deterministic ? 0 : 1;
}
