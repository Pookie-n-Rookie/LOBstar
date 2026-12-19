// End to end: a hand-built event stream goes through the replay engine, the simulator, the signal,
// the strategy and the accounting. The expected numbers are worked out by hand.
//
// Setup: 1 tick = $1 and 1 lot = 1 BTC so the arithmetic is readable. Order size 5 lots, half spread 0.5,
// beta 0 (the signal is switched off), zero latency, no fees.
//
// Stream (times in seconds):
//   0.0  bid 100 x10, ask 101 x10                  first quote; the strategy waits for 1 s of history
//   1.0  the same quote again                      history is complete: we quote bid 100 and ask 101, queue 10 each
//   1.1  trade, seller aggressor, 100 x 10         eats the 10 ahead of our bid
//   1.2  trade, seller aggressor, 100 x 4          4 reach us: partial fill, bought 4 at 100 with mid 100.5
//   3.0  the same quote again
//
//   spread captured = 4 lots * (100.5 - 100) = 2.0       inventory = 0 (mid never moved)      equity = 2.0

#include <vector>

#include "check.hpp"
#include "lobstar/backtest.hpp"

using namespace lobstar;
using namespace lobstar::mm;

static constexpr std::uint64_t sec = 1'000'000'000;

static Event level(std::uint64_t ts, int side, Price price, Qty qty, OrderId mark = 0) {
  Event e{};
  e.ts_ns = ts;
  e.id = mark;
  e.price = price;
  e.qty = qty;
  e.type = static_cast<std::uint8_t>(EventType::LevelSet);
  e.side = static_cast<std::uint8_t>(side);
  return e;
}

static Event trade(std::uint64_t ts, int aggressor_side, Price price, Qty qty) {
  Event e{};
  e.ts_ns = ts;
  e.price = price;
  e.qty = qty;
  e.type = static_cast<std::uint8_t>(EventType::Trade);
  e.side = static_cast<std::uint8_t>(aggressor_side);
  return e;
}

static void quote(std::vector<Event>& v, std::uint64_t ts, Price bid, Qty bq, Price ask, Qty aq, OrderId mark) {
  v.push_back(level(ts, 0, bid, bq));
  v.push_back(level(ts, 1, ask, aq, mark));
}

static std::vector<Event> scenario() {
  std::vector<Event> v;
  quote(v, 0, 100, 10, 101, 10, 1);
  quote(v, 1 * sec, 100, 10, 101, 10, 2);
  v.push_back(trade(1 * sec + 100'000'000, 1, 100, 10));
  v.push_back(trade(1 * sec + 200'000'000, 1, 100, 4));
  quote(v, 3 * sec, 100, 10, 101, 10, 3);
  return v;
}

static BookConfig book() { return BookConfig{90, 40, 80}; }

static BacktestConfig config() {
  BacktestConfig c;
  c.strategy.beta = 0.0;
  c.strategy.half_spread_ticks = 0.5;
  c.strategy.order_qty = 5;
  c.strategy.max_position_lots = 100;
  c.pnl.tick_usd = 1.0;
  c.pnl.lot_btc = 1.0;
  c.equity_sample_ns = 0;
  c.keep_fills = true;
  return c;
}

static SignalModel signal() {
  SignalModel m;
  m.short_window_ns = 100'000'000;
  m.long_window_ns = 1'000'000'000;
  return m;
}

static void test_partial_fill_scenario() {
  const auto ev = scenario();
  const DayResult r = run_events(ev, book(), signal(), config());
  CHECK(r.error.empty());
  CHECK(r.quote_updates == 3 && r.trade_events == 2);
  CHECK(r.strategy.orders_sent == 2 && r.strategy.cancels_sent == 0);
  CHECK(r.sim.fills == 1 && r.bought_lots == 4 && r.sold_lots == 0);
  CHECK(r.fills.size() == 1 && r.fills[0].price == 100 && r.fills[0].qty == 4 && r.fills[0].side == Side::Buy);
  CHECK(r.final_position_lots == 4 && r.max_abs_position_lots == 4);
  CHECK_NEAR(r.spread_usd, 2.0, 1e-9);
  CHECK_NEAR(r.inventory_usd, 0.0, 1e-9);
  CHECK_NEAR(r.fees_usd, 0.0, 1e-9);
  CHECK_NEAR(r.equity_usd, 2.0, 1e-9);
  // Liquidating 4 lots at the bid 100 with mid 100.5 costs 4 * 0.5 = 2: the captured spread is given back.
  CHECK_NEAR(r.liquidation_cost_usd, 2.0, 1e-9);
  CHECK_NEAR(r.equity_after_liquidation_usd, 0.0, 1e-9);
}

static void test_nothing_is_quoted_before_the_signal_has_history() {
  std::vector<Event> v;
  quote(v, 0, 100, 10, 101, 10, 1);
  quote(v, 500'000'000, 100, 10, 101, 10, 2);       // only 0.5 s of history
  v.push_back(trade(600'000'000, 1, 99, 100));      // would fill a bid if we had one
  const DayResult r = run_events(v, book(), signal(), config());
  CHECK(r.strategy.orders_sent == 0 && r.sim.fills == 0);
}

static void test_stale_data_pulls_the_quotes_once() {
  std::vector<Event> v;
  quote(v, 0, 100, 10, 101, 10, 1);
  quote(v, 1 * sec, 100, 10, 101, 10, 2);           // we quote
  v.push_back(trade(4 * sec, 0, 101, 1));           // 3 s with no quote update: stale (limit 2 s)
  v.push_back(trade(4 * sec + 100'000'000, 0, 101, 1));
  const DayResult r = run_events(v, book(), signal(), config());
  CHECK(r.stale_pulls == 1);
  CHECK(r.strategy.cancels_sent == 2);
}

static void test_kill_switch_stops_all_quoting() {
  BacktestConfig c = config();
  c.risk.max_loss_usd = -1.0;                       // trips immediately: equity 0 <= +1
  const DayResult r = run_events(scenario(), book(), signal(), c);
  CHECK(r.kill_switch && r.strategy.orders_sent == 0 && r.sim.fills == 0);
}

static void test_position_limit_stops_the_buying_side() {
  BacktestConfig c = config();
  c.strategy.max_position_lots = 4;
  c.risk.max_position_lots = 4;
  std::vector<Event> v = scenario();
  v.pop_back();
  quote(v, 3 * sec, 100, 10, 101, 10, 3);           // after the 4-lot fill we are at the limit
  quote(v, 5 * sec, 100, 10, 101, 10, 4);
  v.push_back(trade(5 * sec + 1'000'000, 1, 99, 100));   // a trade through our price: would fill a resting bid
  const DayResult r = run_events(v, book(), signal(), c);
  CHECK(r.final_position_lots == 4);                // the bid was pulled at the limit, so no more buying
  CHECK(r.bought_lots == 4);
}

static void test_the_run_is_deterministic() {
  const auto ev = scenario();
  const DayResult a = run_events(ev, book(), signal(), config());
  const DayResult b = run_events(ev, book(), signal(), config());
  CHECK(a.equity_usd == b.equity_usd && a.sim.fills == b.sim.fills && a.events == b.events);
  CHECK(a.strategy.orders_sent == b.strategy.orders_sent);
}

static void test_markout_of_the_fill() {
  BacktestConfig c = config();
  c.markout_horizons_ns = {1 * sec};
  std::vector<Event> v = scenario();
  v.pop_back();
  quote(v, 2 * sec, 100, 10, 101, 10, 3);            // 0.8 s after the fill: not matured yet; mid 100.5
  quote(v, 3 * sec, 102, 10, 103, 10, 4);            // the fill matures at 2.2 s. The mid IN FORCE then is still 100.5
                                                     // (this later quote has not happened yet): markout 100.5 - 100.
                                                     // Using the new mid 102.5 would wrongly give 2.5.
  const DayResult r = run_events(v, book(), signal(), c);
  CHECK(r.markouts.size() == 1);
  CHECK(r.markouts[0].fills == 1);
  CHECK_NEAR(r.markouts[0].mean_ticks, 0.5, 1e-9);
}

static void test_latency_an_order_arriving_at_the_same_instant_as_a_trade_does_not_catch_it() {
  BacktestConfig c = config();
  c.sim.latency_ns = 50'000'000;                      // orders sent at 1.00 s arrive at 1.05 s
  std::vector<Event> v;
  quote(v, 0, 100, 10, 101, 10, 1);
  quote(v, 1 * sec, 100, 10, 101, 10, 2);             // we send bid 100 and ask 101
  v.push_back(trade(1 * sec + 50'000'000, 1, 99, 1)); // exactly at arrival: the order is not on the book yet
  v.push_back(trade(1 * sec + 60'000'000, 1, 99, 1)); // 10 ms later it is: trade through our bid, filled
  const DayResult r = run_events(v, book(), signal(), c);
  CHECK(r.sim.fills == 1);
  CHECK(r.fills.size() == 1 && r.fills[0].ts == 1 * sec + 60'000'000);
}

int main() {
  RUN(test_latency_an_order_arriving_at_the_same_instant_as_a_trade_does_not_catch_it);
  RUN(test_partial_fill_scenario);
  RUN(test_nothing_is_quoted_before_the_signal_has_history);
  RUN(test_stale_data_pulls_the_quotes_once);
  RUN(test_kill_switch_stops_all_quoting);
  RUN(test_position_limit_stops_the_buying_side);
  RUN(test_the_run_is_deterministic);
  RUN(test_markout_of_the_fill);
  return finish();
}
