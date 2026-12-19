#pragma once
// The replay engine: reads events in order, applies them to an order book, and (optionally)
// times each stage in CPU cycles.
//
// Per event:
//
//   t0 ──decode──> t1 ──apply to book──> t2 ──read touch──> t3 ──features──> t4
//
//   decode    validate the record and turn it into an operation
//   apply     the order book call (or the level-2 adapter)
//   touch     read best bid / ask and their sizes
//   features  mid, imbalance, microprice
//
// Determinism: time inside the replay is the event's own timestamp, never the wall clock.
// The same input and the same book configuration always produce the same trades and the
// same final book, which the tests verify with a checksum over every trade.
//
// Fast mode runs as quickly as possible. Scaled mode sleeps so events arrive at
// (recorded gap / speed), for live-looking demos.

#include <chrono>
#include <cstdint>
#include <span>
#include <thread>

#include "lobstar/events.hpp"
#include "lobstar/features.hpp"
#include "lobstar/histogram.hpp"
#include "lobstar/level_adapter.hpp"
#include "lobstar/order_book.hpp"
#include "lobstar/timing.hpp"

namespace lobstar {

enum class ClockMode { Fast, Scaled };

struct ReplayOptions {
  ClockMode mode = ClockMode::Fast;
  double speed = 1.0;                  // Scaled only: 2.0 = twice as fast as recorded
  std::uint64_t warmup_events = 0;     // not recorded in the histograms
  std::uint64_t overhead_cycles = 0;   // subtracted from every stage delta
};

struct ReplayStats {
  std::uint64_t events = 0;
  std::uint64_t applied_ok = 0;
  std::uint64_t rejected = 0;          // the book or adapter returned a non-Ok status
  std::uint64_t malformed = 0;         // unknown type or side in the record
  std::uint64_t trade_events = 0;      // information-only Trade records
  std::uint64_t trades = 0;            // fills produced by the book
  std::uint64_t trade_hash = 0;        // checksum over every fill, for determinism checks
  std::uint64_t max_lateness_ns = 0;   // Scaled only: worst delay behind schedule
  double wall_seconds = 0.0;
  Histogram decode, apply, touch, features, total;   // values in cycles
};

namespace detail {

enum class Op : std::uint8_t { Bad, Add, Cancel, Modify, Market, LevelSet, Trade };

struct Decoded {
  Op op;
  Side side;
  OrderId id;
  Price price;
  Qty qty;
};

inline Decoded decode(const Event& e) noexcept {
  if (e.side > 1) return {Op::Bad, Side::Buy, 0, 0, 0};
  const Side side = e.side == 0 ? Side::Buy : Side::Sell;
  Op op = Op::Bad;
  switch (static_cast<EventType>(e.type)) {
    case EventType::Add: op = Op::Add; break;
    case EventType::Cancel: op = Op::Cancel; break;
    case EventType::Modify: op = Op::Modify; break;
    case EventType::Market: op = Op::Market; break;
    case EventType::LevelSet: op = Op::LevelSet; break;
    case EventType::Trade: op = Op::Trade; break;
  }
  return {op, side, e.id, e.price, e.qty};
}

inline Status apply(OrderBook& book, LevelAdapter& adapter, const Decoded& d) {
  switch (d.op) {
    case Op::Add: return book.add_limit(d.id, d.side, d.price, d.qty);
    case Op::Cancel: return book.cancel(d.id);
    case Op::Modify: return book.modify(d.id, d.qty, d.price);
    case Op::Market: return book.add_market(d.id, d.side, d.qty);
    case Op::LevelSet: return adapter.set_level(d.side, d.price, d.qty);
    case Op::Trade:
    case Op::Bad: break;
  }
  return Status::Ok;
}

// Stops the compiler from deleting a computation whose result nobody reads.
template <class T>
inline void keep(const T& v) noexcept {
  asm volatile("" : : "r"(&v) : "memory");
}

inline std::uint64_t mix(std::uint64_t h, std::uint64_t v) noexcept {
  return (h ^ v) * 1099511628211ULL;  // FNV-1a step
}

inline void wait_until(std::chrono::steady_clock::time_point start, std::uint64_t target_ns,
                       std::uint64_t& max_late_ns) {
  using clock = std::chrono::steady_clock;
  using std::chrono::nanoseconds;
  const auto target = start + nanoseconds(target_ns);
  const auto now = clock::now();
  if (now >= target) {
    const auto late = static_cast<std::uint64_t>(std::chrono::duration_cast<nanoseconds>(now - target).count());
    if (late > max_late_ns) max_late_ns = late;
    return;
  }
  // Sleeping is cheap but imprecise (on WSL/Windows the timer can overshoot by milliseconds),
  // so sleep only for long waits and leave the last 2 ms to a spin loop.
  if (target - now > std::chrono::milliseconds(3)) std::this_thread::sleep_until(target - std::chrono::milliseconds(2));
  while (clock::now() < target) {
  }
}

}  // namespace detail

// Hook is called after every successfully decoded event, outside the timed region:
//   hook(const Event&, const TopOfBook&, const Features&, const OrderBook&)
// Measure = false removes all timing code, for a clean throughput run.
template <bool Measure, class Hook>
ReplayStats replay(std::span<const Event> events, OrderBook& book, Price min_price, const ReplayOptions& opt,
                   Hook&& hook) {
  using namespace detail;
  using timing::cycles;
  using timing::sub_sat;

  ReplayStats st;
  LevelAdapter adapter(book, min_price);
  const bool scaled = opt.mode == ClockMode::Scaled;
  const std::uint64_t first_ts = events.empty() ? 0 : events.front().ts_ns;
  const auto wall0 = std::chrono::steady_clock::now();
  [[maybe_unused]] std::uint64_t t0 = 0, t1 = 0, t2 = 0, t3 = 0, t4 = 0;
  std::uint64_t index = 0;

  for (const Event& ev : events) {
    ++st.events;
    if (scaled) {
      const std::uint64_t gap = ev.ts_ns >= first_ts ? ev.ts_ns - first_ts : 0;
      wait_until(wall0, static_cast<std::uint64_t>(static_cast<double>(gap) / opt.speed), st.max_lateness_ns);
    }
    book.clear_trades();

    if constexpr (Measure) t0 = cycles();
    const Decoded d = decode(ev);
    if constexpr (Measure) t1 = cycles();
    if (d.op == Op::Bad) {
      ++st.malformed;
      ++index;
      continue;
    }
    const Status status = apply(book, adapter, d);
    if constexpr (Measure) t2 = cycles();
    const TopOfBook top = read_top(book);
    keep(top);
    if constexpr (Measure) t3 = cycles();
    const Features f = compute_features(top);
    keep(f);
    if constexpr (Measure) t4 = cycles();

    if constexpr (Measure) {
      if (index >= opt.warmup_events) {
        st.decode.record(sub_sat(t1 - t0, opt.overhead_cycles));
        st.apply.record(sub_sat(t2 - t1, opt.overhead_cycles));
        st.touch.record(sub_sat(t3 - t2, opt.overhead_cycles));
        st.features.record(sub_sat(t4 - t3, opt.overhead_cycles));
        st.total.record(sub_sat(t4 - t0, 4 * opt.overhead_cycles));
      }
    }

    if (d.op == Op::Trade) ++st.trade_events;
    if (status == Status::Ok) ++st.applied_ok; else ++st.rejected;
    for (const Trade& t : book.trades()) {
      st.trade_hash = mix(st.trade_hash, t.resting_id);
      st.trade_hash = mix(st.trade_hash, t.aggressor_id);
      st.trade_hash = mix(st.trade_hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(t.price)));
      st.trade_hash = mix(st.trade_hash, t.qty);
    }
    st.trades += book.trades().size();
    hook(ev, top, f, book);
    ++index;
  }
  st.wall_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall0).count();
  return st;
}

struct NoHook {
  void operator()(const Event&, const TopOfBook&, const Features&, const OrderBook&) const noexcept {}
};

template <bool Measure>
ReplayStats replay(std::span<const Event> events, OrderBook& book, Price min_price, const ReplayOptions& opt) {
  return replay<Measure>(events, book, min_price, opt, NoHook{});
}

}  // namespace lobstar
