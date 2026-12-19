#pragma once
// A fixed-size picture of the engine at one instant, for the live display.
//
// The engine thread fills one of these (a few hundred bytes, plain copies) about 30 times a second and pushes
// it through the lock-free queue. A side thread turns it into JSON and sends it to the display. If the queue
// is full the snapshot is dropped and counted: the engine never waits for the display.

#include <cstdint>
#include <cstdio>
#include <type_traits>

namespace lobstar::show {

struct SnapQuote {
  std::uint32_t open;     // an order of ours exists (in flight or resting)
  std::uint32_t live;     // it rests in the book
  std::int32_t price;     // ticks
  std::uint32_t remaining;
  std::uint64_t queue_ahead;
};

struct SnapFill {
  std::uint64_t ts_ns;
  std::int32_t price;
  std::uint32_t qty;
  std::uint32_t side;     // 0 = we bought, 1 = we sold
  std::uint32_t pad;
};

inline constexpr int kMaxFillsPerSnap = 8;

struct Snapshot {
  std::uint32_t kind;          // 0 = tick, 1 = end of run, 2 = a run is starting
  std::uint32_t n_fills;       // entries used in fills[]
  std::uint64_t seq;
  std::uint64_t ts_ns;         // event time of the data
  std::uint64_t wall_ns;       // wall time since the run started
  std::uint64_t quote_updates, trade_events, fills_total, dropped;
  std::int32_t bid, ask;       // ticks
  std::uint32_t valid;
  std::uint64_t bid_qty, ask_qty;
  double mid, signal;          // ticks
  std::uint32_t signal_ready, killed;
  std::int64_t position_lots;
  double spread_usd, inventory_usd, fees_usd, equity_usd;
  SnapQuote bq, aq;
  double lat_ns[5];            // decision step: p50, p90, p99, p99.9, max
  std::uint64_t lat_samples;
  SnapFill fills[kMaxFillsPerSnap];
};
static_assert(std::is_trivially_copyable_v<Snapshot>, "snapshots are copied through the queue");

// One JSON object per snapshot, on one line. Returns the length written (0 if the buffer is too small).
inline std::size_t to_json(const Snapshot& s, char* buf, std::size_t cap) {
  int n = std::snprintf(
      buf, cap,
      "{\"t\":\"%s\",\"seq\":%llu,\"ts\":%llu,\"wall\":%llu,\"qu\":%llu,\"tr\":%llu,\"nf\":%llu,\"drop\":%llu,"
      "\"valid\":%u,\"bid\":%d,\"ask\":%d,\"bq\":%llu,\"aq\":%llu,\"mid\":%.3f,\"sig\":%.4f,\"ready\":%u,\"kill\":%u,"
      "\"pos\":%lld,\"eq\":%.4f,\"sp\":%.4f,\"inv\":%.4f,\"fee\":%.4f,"
      "\"b\":[%u,%u,%d,%u,%llu],\"a\":[%u,%u,%d,%u,%llu],"
      "\"lat\":[%.1f,%.1f,%.1f,%.1f,%.1f],\"nlat\":%llu,\"fills\":[",
      s.kind == 1 ? "end" : (s.kind == 2 ? "start" : "tick"), (unsigned long long)s.seq, (unsigned long long)s.ts_ns,
      (unsigned long long)s.wall_ns, (unsigned long long)s.quote_updates, (unsigned long long)s.trade_events,
      (unsigned long long)s.fills_total, (unsigned long long)s.dropped, s.valid, s.bid, s.ask,
      (unsigned long long)s.bid_qty, (unsigned long long)s.ask_qty, s.mid, s.signal, s.signal_ready, s.killed,
      (long long)s.position_lots, s.equity_usd, s.spread_usd, s.inventory_usd, s.fees_usd, s.bq.open, s.bq.live,
      s.bq.price, s.bq.remaining, (unsigned long long)s.bq.queue_ahead, s.aq.open, s.aq.live, s.aq.price,
      s.aq.remaining, (unsigned long long)s.aq.queue_ahead, s.lat_ns[0], s.lat_ns[1], s.lat_ns[2], s.lat_ns[3],
      s.lat_ns[4], (unsigned long long)s.lat_samples);
  if (n < 0 || static_cast<std::size_t>(n) >= cap) return 0;
  std::size_t used = static_cast<std::size_t>(n);
  for (std::uint32_t i = 0; i < s.n_fills && i < kMaxFillsPerSnap; ++i) {
    const SnapFill& f = s.fills[i];
    n = std::snprintf(buf + used, cap - used, "%s[%llu,%u,%d,%u]", i ? "," : "", (unsigned long long)f.ts_ns, f.side,
                      f.price, f.qty);
    if (n < 0 || used + static_cast<std::size_t>(n) >= cap) return 0;
    used += static_cast<std::size_t>(n);
  }
  n = std::snprintf(buf + used, cap - used, "]}\n");
  if (n < 0 || used + static_cast<std::size_t>(n) >= cap) return 0;
  return used + static_cast<std::size_t>(n);
}

}  // namespace lobstar::show
