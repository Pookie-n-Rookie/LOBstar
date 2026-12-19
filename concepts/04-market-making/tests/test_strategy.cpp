// Quote decisions, order management and risk guards. Prices worked out by hand.
//
// Reference book for most cases: bid 100, ask 101 (one tick spread), so the mid is 100.5.
// Default parameters: half spread 0.5, skew 2, pull tolerance 1, beta 1, max position 100.

#include "check.hpp"
#include "lobstar/exchange_sim.hpp"
#include "lobstar/risk.hpp"
#include "lobstar/strategy.hpp"

using namespace lobstar;
using namespace lobstar::mm;

static constexpr Ns ms = 1'000'000;

static TopQuote top(Price bid, Price ask, std::uint64_t bq = 10, std::uint64_t aq = 10) {
  TopQuote t;
  t.valid = true;
  t.bid = bid;
  t.ask = ask;
  t.bid_qty = bq;
  t.ask_qty = aq;
  return t;
}

static StrategyParams defaults() { return StrategyParams{}; }

static QuoteDecision decide(const TopQuote& t, double sig, std::int64_t pos = 0, StrategyParams p = defaults()) {
  return decide_quotes(t, sig, pos, true, true, p);
}

// ---- decide_quotes ---------------------------------------------------------

static void test_neutral_joins_both_sides_at_the_touch() {
  // reservation 100.5: want bid floor(100.0) = 100, want ask ceil(101.0) = 101
  const auto d = decide(top(100, 101), 0.0);
  CHECK(d.bid.active && d.bid.price == 100);
  CHECK(d.ask.active && d.ask.price == 101);
}

static void test_strongly_negative_signal_pulls_the_bid_and_keeps_the_ask_at_the_touch() {
  // signal -3: reservation 97.5; want bid floor(97.0) = 97 < 100 - 1: pull. want ask ceil(98.0) = 98 -> clamp up to 101
  const auto d = decide(top(100, 101), -3.0);
  CHECK(!d.bid.active && d.bid_pulled_by_signal);
  CHECK(d.ask.active && d.ask.price == 101 && !d.ask_pulled_by_signal);
}

static void test_strongly_positive_signal_pulls_the_ask() {
  // signal +3: reservation 103.5; want ask ceil(104.0) = 104 > 101 + 1: pull. want bid 103 -> clamp down to 100
  const auto d = decide(top(100, 101), 3.0);
  CHECK(!d.ask.active && d.ask_pulled_by_signal);
  CHECK(d.bid.active && d.bid.price == 100);
}

static void test_mild_signal_is_within_the_tolerance() {
  // signal -1: reservation 99.5; want bid floor(99.0) = 99, exactly 1 below the touch: not beyond tolerance, still quoted
  const auto d = decide(top(100, 101), -1.0);
  CHECK(d.bid.active && d.bid.price == 100);
  // signal -1.2: reservation 99.3; want bid floor(98.8) = 98, 2 below: pulled
  CHECK(!decide(top(100, 101), -1.2).bid.active);
}

static void test_beta_zero_ignores_the_signal() {
  StrategyParams p = defaults();
  p.beta = 0.0;
  const auto d = decide(top(100, 101), -10.0, 0, p);
  CHECK(d.bid.active && d.ask.active && d.bid.price == 100 && d.ask.price == 101);
}

static void test_inventory_skew_leans_against_the_position() {
  // long the maximum: reservation 100.5 - 2 = 98.5. Buying is switched off by the caller;
  // want ask ceil(99.0) = 99 -> clamp up to bid + 1 = 101: we join the ask, eager to sell
  const auto d = decide_quotes(top(100, 101), 0.0, 100, /*may_buy=*/false, /*may_sell=*/true, defaults());
  CHECK(!d.bid.active && !d.bid_pulled_by_signal);   // inactive because of risk, not the signal
  CHECK(d.ask.active && d.ask.price == 101);
  // skew alone, half long (50/100): reservation 100.5 - 1 = 99.5; want bid floor(99.0) = 99 -> clamp to 100 (inside tolerance)
  CHECK(decide(top(100, 101), 0.0, 50).bid.active);
  // very strong skew pulls the bid on its own: skew 6 at full inventory: reservation 94.5, want bid 94 < 99: pulled
  StrategyParams p = defaults();
  p.skew_ticks = 6.0;
  CHECK(decide(top(100, 101), 0.0, 100, p).bid_pulled_by_signal);
}

static void test_wide_spread_improves_by_one_tick_and_stays_inside() {
  // bid 100, ask 104, mid 102, reservation 102: want bid floor(101.5) = 101, want ask ceil(102.5) = 103
  const auto d = decide(top(100, 104), 0.0);
  CHECK(d.bid.active && d.bid.price == 101);
  CHECK(d.ask.active && d.ask.price == 103);
  // signal +2 asks for a bid at 103 (floor(103.5)); the ceiling is ask - 1 = 103: never crosses
  CHECK(decide(top(100, 104), 2.0).bid.price == 103);
  // and never below the touch: a bid wanted at 99 is raised to 100
  StrategyParams p = defaults();
  p.half_spread_ticks = 1.5;
  CHECK(decide(top(100, 101), 0.0, 0, p).bid.price == 100);
}

static void test_never_crosses_and_never_quotes_inside_a_one_tick_spread() {
  for (double sig = -6.0; sig <= 6.0; sig += 0.25) {
    for (std::int64_t pos : {-100, -30, 0, 30, 100}) {
      const auto d = decide(top(100, 101), sig, pos);
      if (d.bid.active) CHECK(d.bid.price >= 100 && d.bid.price <= 100);
      if (d.ask.active) CHECK(d.ask.price >= 101 && d.ask.price <= 101);
    }
  }
  for (double sig = -6.0; sig <= 6.0; sig += 0.25) {
    const auto d = decide(top(100, 105), sig);
    if (d.bid.active && d.ask.active) CHECK(d.bid.price < d.ask.price);
    if (d.bid.active) CHECK(d.bid.price >= 100 && d.bid.price <= 104);
    if (d.ask.active) CHECK(d.ask.price >= 101 && d.ask.price <= 105);
  }
}

static void test_prices_snap_to_whole_ticks() {
  // signal +0.4: reservation 100.9: want bid floor(100.4) = 100, want ask ceil(101.4) = 102 -> clamp to 101
  const auto d = decide(top(100, 101), 0.4);
  CHECK(d.bid.price == 100 && d.ask.price == 101);
}

static void test_invalid_or_crossed_market_gives_no_quotes() {
  TopQuote none;
  CHECK(!decide(none, 0.0).bid.active && !decide(none, 0.0).ask.active);
  CHECK(!decide(top(101, 101), 0.0).bid.active);
  CHECK(!decide(top(102, 101), 0.0).ask.active);
}

// ---- order management ------------------------------------------------------

struct Rig {
  SimExchange sim;
  Strategy st;
  explicit Rig(StrategyParams p = defaults(), SimConfig c = {}) : sim(c), st(p) {}
  void quote(Ns t, const TopQuote& q) { sim.on_quote(t, q); }
  void step(Ns t, const TopQuote& q, double sig = 0.0, std::int64_t pos = 0, bool buy = true, bool sell = true) {
    sim.deliver(t, true);
    st.on_update(t, q, sig, pos, buy, sell, sim);
    sim.deliver(t, true);
  }
};

static void test_first_update_places_one_order_per_side() {
  Rig r;
  r.quote(0, top(100, 101));
  r.step(0, top(100, 101));
  CHECK(r.st.counters().orders_sent == 2 && r.st.has_bid() && r.st.has_ask());
  CHECK(r.sim.open_orders() == 2);
}

static void test_unchanged_decision_sends_nothing() {
  Rig r;
  r.quote(0, top(100, 101));
  r.step(0, top(100, 101));
  for (Ns t = 10 * ms; t < 1000 * ms; t += 10 * ms) r.step(t, top(100, 101));
  CHECK(r.st.counters().orders_sent == 2 && r.st.counters().cancels_sent == 0);
}

static void test_price_change_replaces_but_is_throttled() {
  Rig r;
  r.quote(0, top(100, 104));
  r.step(0, top(100, 104));                 // bid 101, ask 103
  CHECK(r.st.bid_price() == 101);
  r.quote(10 * ms, top(101, 104));
  r.step(10 * ms, top(101, 104));           // wants bid 102: within the 100 ms interval -> kept as it is
  CHECK(r.st.bid_price() == 101 && r.st.counters().cancels_sent == 0);
  r.step(150 * ms, top(101, 104));          // interval has passed: replace (cancel + new)
  CHECK(r.st.bid_price() == 102 && r.st.counters().cancels_sent >= 1);
}

static void test_pulling_is_never_throttled() {
  Rig r;
  r.quote(0, top(100, 101));
  r.step(0, top(100, 101));
  r.step(1 * ms, top(100, 101), -3.0);      // 1 ms later: the signal says get out
  CHECK(!r.st.has_bid() && r.st.has_ask());
  CHECK(r.st.counters().cancels_sent == 1 && r.st.counters().bid_pulled_by_signal == 1);
  CHECK(r.sim.open_orders() == 1);          // the bid really left the exchange (zero latency)
}

static void test_pull_all_cancels_everything() {
  Rig r;
  r.quote(0, top(100, 101));
  r.step(0, top(100, 101));
  r.st.pull_all(5 * ms, r.sim);
  r.sim.deliver(5 * ms, true);
  CHECK(!r.st.has_bid() && !r.st.has_ask() && r.sim.open_orders() == 0);
}

static void test_a_filled_order_is_replaced_on_a_later_update() {
  Rig r;
  r.quote(0, top(100, 101, 10, 10));
  r.step(0, top(100, 101, 10, 10));
  r.sim.on_trade(1 * ms, Side::Sell, 99, 1);          // trade through our bid: filled
  CHECK(r.sim.fills().size() == 1);
  r.step(2 * ms, top(100, 101, 10, 10));              // throttled: no new bid yet
  CHECK(!r.st.has_bid());
  r.step(200 * ms, top(100, 101, 10, 10));            // interval passed: quote again
  CHECK(r.st.has_bid() && r.st.counters().orders_sent == 3);
}

static void test_risk_switches_off_the_side_that_adds_to_the_position() {
  Rig r;
  r.quote(0, top(100, 101));
  r.step(0, top(100, 101), 0.0, 100, /*buy=*/false, /*sell=*/true);
  CHECK(!r.st.has_bid() && r.st.has_ask());
}

static void test_zero_latency_and_latency_differ_in_when_orders_appear() {
  SimConfig c;
  c.latency_ns = 20 * ms;
  Rig r(defaults(), c);
  r.quote(0, top(100, 101));
  r.step(0, top(100, 101));
  CHECK(r.sim.open_orders() == 2 && !r.sim.view(1).live);   // sent, still in flight
  r.sim.deliver(25 * ms, true);
  CHECK(r.sim.view(1).live && r.sim.view(2).live);
}

// ---- risk manager ----------------------------------------------------------

static void test_position_limits() {
  RiskParams p;
  p.max_position_lots = 10;
  RiskManager r(p);
  CHECK(r.may_buy(9) && !r.may_buy(10) && !r.may_buy(11));
  CHECK(r.may_sell(-9) && !r.may_sell(-10));
  CHECK(r.may_buy(-10) && r.may_sell(10));      // the other direction is always allowed
}

static void test_kill_switch_latches() {
  RiskParams p;
  p.max_loss_usd = 50.0;
  RiskManager r(p);
  r.on_equity(-49.9);
  CHECK(!r.killed() && r.may_buy(0));
  r.on_equity(-50.0);                            // trips at exactly the limit
  CHECK(r.killed() && !r.may_buy(0) && !r.may_sell(0));
  r.on_equity(+500.0);                           // never recovers within the run
  CHECK(r.killed());
}

static void test_stale_data_guard() {
  RiskParams p;
  p.stale_after_ns = 2000 * ms;
  RiskManager r(p);
  CHECK(!r.stale(1000 * ms, 0, true));
  CHECK(!r.stale(2000 * ms, 0, true));           // exactly at the limit is still fresh
  CHECK(r.stale(2001 * ms, 0, true));
  CHECK(r.stale(1 * ms, 0, false));              // no data yet at all
}

int main() {
  RUN(test_neutral_joins_both_sides_at_the_touch);
  RUN(test_strongly_negative_signal_pulls_the_bid_and_keeps_the_ask_at_the_touch);
  RUN(test_strongly_positive_signal_pulls_the_ask);
  RUN(test_mild_signal_is_within_the_tolerance);
  RUN(test_beta_zero_ignores_the_signal);
  RUN(test_inventory_skew_leans_against_the_position);
  RUN(test_wide_spread_improves_by_one_tick_and_stays_inside);
  RUN(test_never_crosses_and_never_quotes_inside_a_one_tick_spread);
  RUN(test_prices_snap_to_whole_ticks);
  RUN(test_invalid_or_crossed_market_gives_no_quotes);
  RUN(test_first_update_places_one_order_per_side);
  RUN(test_unchanged_decision_sends_nothing);
  RUN(test_price_change_replaces_but_is_throttled);
  RUN(test_pulling_is_never_throttled);
  RUN(test_pull_all_cancels_everything);
  RUN(test_a_filled_order_is_replaced_on_a_later_update);
  RUN(test_risk_switches_off_the_side_that_adds_to_the_position);
  RUN(test_zero_latency_and_latency_differ_in_when_orders_appear);
  RUN(test_position_limits);
  RUN(test_kill_switch_latches);
  RUN(test_stale_data_guard);
  return finish();
}
