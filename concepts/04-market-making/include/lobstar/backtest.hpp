#pragma once
// One day of market making against recorded data, driven by the replay engine from concept 02.
//
//   event file --> replay (book) --> hook --> exchange simulator   (trades and quotes arrive in order)
//                                         --> signal engine         (features from the same stream)
//                                         --> strategy + risk       (decide, send, cancel)
//                                         --> PnL, markouts         (score)
//
// Each COMPLETE quote update is marked in the file (a non-zero id on its last event). Events in
// the middle of an update are ignored, so the strategy never sees a half-applied update.

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "lobstar/event_file.hpp"
#include "lobstar/exchange_sim.hpp"
#include "lobstar/histogram.hpp"
#include "lobstar/pnl.hpp"
#include "lobstar/replay.hpp"
#include "lobstar/risk.hpp"
#include "lobstar/signal.hpp"
#include "lobstar/strategy.hpp"

namespace lobstar::mm {

// What an observer (for example a live display) is shown. Built only when it is going to be used.
struct LiveTick {
  Ns ts;
  TopQuote top;
  double mid_ticks;
  double signal_ticks;
  bool signal_ready;
  bool killed;
  std::int64_t position_lots;
  double spread_usd, inventory_usd, fees_usd, equity_usd;
  struct Quote {
    bool open;                 // an order of ours is in the exchange (in flight or resting)
    bool live;                 // it has arrived and rests in the book
    Price price;
    std::uint64_t queue_ahead;
    Qty remaining;
  } bid, ask;
  std::uint64_t quote_updates, trade_events, fills;
  const std::vector<Fill>* fill_log;     // every fill so far (needs keep_fills)
  const Histogram* decision_cycles;      // strategy step, in cycles (needs time_decisions)
  double cycles_per_ns;
};
using TickCallback = void (*)(void* ctx, const LiveTick&);

struct BacktestConfig {
  StrategyParams strategy;
  SimConfig sim;
  PnlConfig pnl;
  RiskParams risk;
  ReplayOptions replay;                   // Fast by default; Scaled paces the events at recorded speed x factor
  // Optional observer, called after the strategy step at most once per tick_interval_ns of EVENT time
  // (event time, so no clock is read on the hot path). With no callback nothing extra runs.
  TickCallback on_tick = nullptr;
  void* tick_ctx = nullptr;
  Ns tick_interval_ns = 0;
  std::vector<Ns> markout_horizons_ns = {100'000'000, 1'000'000'000, 10'000'000'000};
  Ns equity_sample_ns = 10'000'000'000;   // 0 = do not record the equity curve
  bool time_decisions = false;            // measure the strategy step per update (cycles)
  bool keep_fills = false;
};

struct EquityPoint {
  Ns ts;
  double equity_usd;
  std::int64_t position_lots;
  double mid_ticks;
};

struct MarkoutResult {
  double horizon_s;
  std::uint64_t fills;
  double mean_ticks;
  double mean_ticks_buys;
  double mean_ticks_sells;
  double mean_ticks_by_lot;   // each fill weighted by its size: reconciles with the money
  std::uint64_t lots;
};

struct DayResult {
  // data
  std::uint64_t events = 0, quote_updates = 0, trade_events = 0;
  double first_ts_s = 0, last_ts_s = 0;
  // activity
  StrategyCounters strategy;
  SimStats sim;
  std::uint64_t bought_lots = 0, sold_lots = 0;
  // money (USD)
  double spread_usd = 0, inventory_usd = 0, fees_usd = 0, equity_usd = 0;
  double liquidation_cost_usd = 0, equity_after_liquidation_usd = 0;
  double max_drawdown_usd = 0;
  std::int64_t final_position_lots = 0, max_abs_position_lots = 0;
  double mean_abs_position_lots = 0;     // time-weighted over quote updates
  bool kill_switch = false;
  std::uint64_t stale_pulls = 0;
  std::vector<MarkoutResult> markouts;
  std::vector<EquityPoint> equity_curve;
  std::vector<Fill> fills;
  Histogram decision_cycles;             // strategy step, in CPU cycles (if time_decisions)
  double cycles_per_ns = 0;
  std::string error;                     // non-empty if the file could not be run
};

// Run an event stream (already in memory, e.g. hand-built for a test).
DayResult run_events(std::span<const Event> events, const BookConfig& book, const SignalModel& signal,
                     const BacktestConfig& cfg);
// Run one event file.
DayResult run_day(const EventFile& file, const SignalModel& signal, const BacktestConfig& cfg);

}  // namespace lobstar::mm
