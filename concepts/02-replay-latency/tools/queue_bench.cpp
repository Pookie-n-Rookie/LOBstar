// queue_bench: lock-free SPSC queue versus a mutex queue, and a two-thread replay pipeline.
//
//   queue_bench micro [--items N] [--capacity C] [--cpus P,C]
//       Moves N small items between two pinned threads, for each queue type, in two regimes:
//         flood   the producer pushes as fast as it can  -> throughput, and queueing delay under load
//         paced   the producer pushes one item every ~2 us so the queue stays nearly empty
//                 -> the cost of the handoff itself (push to pop) in nanoseconds
//   queue_bench pipeline <events.lobev> [--capacity C] [--cpus P,C]
//       Thread 1 reads the event file and pushes events; thread 2 pops them and applies them to the book.
//       The trade checksum and the final best bid/ask are compared with a single-thread replay of the same
//       file: they must be identical (the queue must not lose, duplicate or reorder anything).
//
// Timestamps are TSC cycles. The TSC is shared by all cores and runs at a fixed rate on this CPU, so a
// timestamp taken by one thread can be compared with one taken by another.

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "lobstar/event_file.hpp"
#include "lobstar/histogram.hpp"
#include "lobstar/level_adapter.hpp"
#include "lobstar/mutex_queue.hpp"
#include "lobstar/replay.hpp"
#include "lobstar/spsc_queue.hpp"
#include "lobstar/timing.hpp"

using namespace lobstar;

namespace {

struct Item {
  std::uint64_t push_cycles;
  std::uint64_t seq;
};

struct Cli {
  std::string mode;
  std::string file;
  std::size_t items = 5'000'000;
  std::size_t capacity = 1024;
  int cpu_p = 2, cpu_c = 3;
};

Cli parse(int argc, char** argv) {
  Cli c;
  if (argc < 2) {
    std::fprintf(stderr, "usage: queue_bench micro|pipeline [file] [--items N] [--capacity C] [--cpus P,C]\n");
    std::exit(2);
  }
  c.mode = argv[1];
  for (int i = 2; i < argc; ++i) {
    const std::string a = argv[i];
    auto val = [&]() -> const char* {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "missing value for %s\n", a.c_str());
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "--items") c.items = static_cast<std::size_t>(std::strtoull(val(), nullptr, 10));
    else if (a == "--capacity") c.capacity = static_cast<std::size_t>(std::strtoull(val(), nullptr, 10));
    else if (a == "--cpus") {
      if (std::sscanf(val(), "%d,%d", &c.cpu_p, &c.cpu_c) != 2) {
        std::fprintf(stderr, "--cpus wants P,C\n");
        std::exit(2);
      }
    } else if (!a.empty() && a[0] != '-') c.file = a;
    else {
      std::fprintf(stderr, "unknown option %s\n", a.c_str());
      std::exit(2);
    }
  }
  return c;
}

struct MicroResult {
  double mops;
  Histogram latency;  // cycles
  std::uint64_t bad;
};

template <class Q>
MicroResult micro(std::size_t capacity, std::size_t n, bool paced, double cycles_per_ns, int cpu_p, int cpu_c) {
  Q q(capacity);
  MicroResult r{};
  std::atomic<bool> go{false};
  const std::uint64_t gap = static_cast<std::uint64_t>(2000.0 * cycles_per_ns);  // ~2 us between items when paced
  std::thread consumer([&] {
    timing::pin_to_cpu(cpu_c);
    while (!go.load(std::memory_order_acquire)) {
    }
    Item it{};
    std::uint64_t expect = 0;
    while (expect < n) {
      if (q.try_pop(it)) {
        const std::uint64_t now = timing::cycles();
        if (it.seq != expect) ++r.bad;
        ++expect;
        if (expect > 1000) r.latency.record(timing::sub_sat(now, it.push_cycles));  // skip warm-up
      }
    }
  });
  timing::pin_to_cpu(cpu_p);
  const auto t0 = std::chrono::steady_clock::now();
  go.store(true, std::memory_order_release);
  std::uint64_t next = timing::cycles();
  for (std::size_t i = 0; i < n; ++i) {
    if (paced) {
      while (timing::cycles() < next) {
      }
      next += gap;
    }
    Item it{timing::cycles(), i};
    while (!q.try_push(it)) {
      it.push_cycles = timing::cycles();  // time spent waiting for space is queueing, not handoff
    }
  }
  consumer.join();
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  r.mops = static_cast<double>(n) / secs / 1e6;
  return r;
}

void print_micro(const char* name, const char* regime, const MicroResult& r, double cpn) {
  auto ns = [&](double p) { return static_cast<double>(r.latency.percentile(p)) / cpn; };
  std::printf("%-10s %-6s %8.2f Mitems/s   push->pop  p50 %7.0f ns  p99 %7.0f ns  p99.9 %8.0f ns   %s\n", name, regime,
              r.mops, ns(50), ns(99), ns(99.9), r.bad ? "ORDER ERRORS" : "order ok");
}

int run_micro(const Cli& c) {
  const double cpn = timing::calibrate_cycles_per_ns();
  std::printf("cpu: %s   tsc invariant: %s   items %zu   capacity %zu   threads pinned to cpus %d and %d\n",
              timing::cpu_model().c_str(), timing::tsc_invariant() ? "yes" : "NO", c.items, c.capacity, c.cpu_p,
              c.cpu_c);
  for (int paced = 0; paced < 2; ++paced) {
    const char* regime = paced ? "paced" : "flood";
    const std::size_t n = paced ? std::min<std::size_t>(c.items, 500'000) : c.items;
    print_micro("spsc", regime, micro<SpscQueue<Item>>(c.capacity, n, paced != 0, cpn, c.cpu_p, c.cpu_c), cpn);
    print_micro("mutex", regime, micro<MutexQueue<Item>>(c.capacity, n, paced != 0, cpn, c.cpu_p, c.cpu_c), cpn);
  }
  return 0;
}

// The consumer side of the pipeline: the same decode/apply/hash steps as replay(), event by event.
struct PipelineResult {
  std::uint64_t events = 0, trade_hash = 0, trades = 0;
  bool has_bid = false, has_ask = false;
  Price bid = 0, ask = 0;
  double seconds = 0;
};

PipelineResult run_pipeline_threads(const EventFile& file, std::size_t capacity, int cpu_p, int cpu_c) {
  const BookConfig cfg = book_config_of(file.header());
  OrderBook book(cfg);
  LevelAdapter adapter(book, cfg.min_price);
  SpscQueue<Event> q(capacity);
  const auto events = file.events();
  PipelineResult r;
  std::atomic<bool> go{false};

  std::thread consumer([&] {
    timing::pin_to_cpu(cpu_c);
    while (!go.load(std::memory_order_acquire)) {
    }
    Event ev{};
    while (r.events < events.size()) {
      if (!q.try_pop(ev)) continue;
      ++r.events;
      book.clear_trades();
      const detail::Decoded d = detail::decode(ev);
      if (d.op == detail::Op::Bad) continue;
      (void)detail::apply(book, adapter, d);
      for (const Trade& t : book.trades()) {
        r.trade_hash = detail::mix(r.trade_hash, t.resting_id);
        r.trade_hash = detail::mix(r.trade_hash, t.aggressor_id);
        r.trade_hash = detail::mix(r.trade_hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(t.price)));
        r.trade_hash = detail::mix(r.trade_hash, t.qty);
      }
      r.trades += book.trades().size();
    }
  });
  timing::pin_to_cpu(cpu_p);
  const auto t0 = std::chrono::steady_clock::now();
  go.store(true, std::memory_order_release);
  for (const Event& ev : events) {
    while (!q.try_push(ev)) {
    }
  }
  consumer.join();
  r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  const TopOfBook top = read_top(book);
  r.has_bid = top.has_bid;
  r.has_ask = top.has_ask;
  r.bid = top.bid;
  r.ask = top.ask;
  return r;
}

int run_pipeline(const Cli& c) {
  if (c.file.empty()) {
    std::fprintf(stderr, "pipeline needs an event file\n");
    return 2;
  }
  std::string err;
  const auto file = EventFile::open(c.file, &err);
  if (!file) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }
  // Touch every page first, so neither timed run pays for reading the file from disk (the first one would).
  {
    std::uint64_t sink = 0;
    for (const Event& ev : file->events()) sink += ev.ts_ns;
    asm volatile("" : : "r"(sink) : "memory");
  }
  // Single-thread reference.
  const BookConfig cfg = book_config_of(file->header());
  OrderBook ref_book(cfg);
  const ReplayStats ref = replay<false>(file->events(), ref_book, cfg.min_price, ReplayOptions{}, NoHook{});
  const TopOfBook rt = read_top(ref_book);

  const PipelineResult p = run_pipeline_threads(*file, c.capacity, c.cpu_p, c.cpu_c);
  const double n = static_cast<double>(file->events().size());
  std::printf("events %zu   queue capacity %zu   threads pinned to cpus %d and %d\n", file->events().size(), c.capacity,
              c.cpu_p, c.cpu_c);
  std::printf("single thread : %8.2f Mevents/s   trade checksum %016llx   trades %llu\n", n / ref.wall_seconds / 1e6,
              static_cast<unsigned long long>(ref.trade_hash), static_cast<unsigned long long>(ref.trades));
  std::printf("two threads   : %8.2f Mevents/s   trade checksum %016llx   trades %llu\n", n / p.seconds / 1e6,
              static_cast<unsigned long long>(p.trade_hash), static_cast<unsigned long long>(p.trades));
  const bool same = p.events == file->events().size() && p.trade_hash == ref.trade_hash && p.trades == ref.trades &&
                    p.has_bid == rt.has_bid && p.has_ask == rt.has_ask && (!rt.has_bid || p.bid == rt.bid) &&
                    (!rt.has_ask || p.ask == rt.ask);
  std::printf("pipeline result %s the single-thread replay (checksum, trade count, final best bid and ask)\n",
              same ? "IDENTICAL to" : "DIFFERS FROM");
  return same ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  const Cli c = parse(argc, argv);
  if (c.mode == "micro") return run_micro(c);
  if (c.mode == "pipeline") return run_pipeline(c);
  std::fprintf(stderr, "mode must be micro or pipeline\n");
  return 2;
}
