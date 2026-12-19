// PnL accounting and markouts. Expected numbers are computed by hand.

#include <random>

#include "check.hpp"
#include "lobstar/pnl.hpp"

using namespace lobstar;
using namespace lobstar::mm;

static constexpr Ns sec = 1'000'000'000;

static Fill fill(Ns ts, Side s, Price p, Qty q) { return Fill{ts, 1, s, p, q}; }

// 1 tick = $1 and 1 lot = 1 BTC keeps the arithmetic readable.
static PnlConfig unit_cfg() {
  PnlConfig c;
  c.tick_usd = 1.0;
  c.lot_btc = 1.0;
  return c;
}

static void test_buy_below_mid_earns_the_gap_immediately() {
  PnlTracker p(unit_cfg());
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Buy, 99, 2));          // bought 2 at 99 with mid 100: spread part = 2 * 1 = 2
  CHECK_NEAR(p.spread_usd(), 2.0, 1e-12);
  CHECK_NEAR(p.equity_usd(), 2.0, 1e-12);
  CHECK(p.position_lots() == 2);
  CHECK_NEAR(p.cash_usd(), -198.0, 1e-12);
}

static void test_sell_above_mid_earns_the_gap() {
  PnlTracker p(unit_cfg());
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Sell, 101, 3));        // sold 3 at 101, mid 100: 3 * 1
  CHECK_NEAR(p.spread_usd(), 3.0, 1e-12);
  CHECK(p.position_lots() == -3);
}

static void test_inventory_pnl_is_position_times_mid_change() {
  PnlTracker p(unit_cfg());
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Buy, 99, 2));          // long 2
  p.on_mid(103.0);                               // +3 ticks * 2 = +6
  p.on_mid(102.0);                               // -1 * 2 = -2
  CHECK_NEAR(p.inventory_usd(), 4.0, 1e-12);
  CHECK_NEAR(p.equity_usd(), 2.0 + 4.0, 1e-12);
}

static void test_fees_and_rebates() {
  PnlConfig c = unit_cfg();
  c.maker_fee_bps = 2.0;                          // 2 bps of notional 99 * 2 = 198 -> 0.0396
  PnlTracker p(c);
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Buy, 99, 2));
  CHECK_NEAR(p.fees_usd(), 198.0 * 2.0 / 1e4, 1e-12);
  CHECK_NEAR(p.equity_usd(), 2.0 - 0.0396, 1e-12);
  c.maker_fee_bps = -1.0;                         // rebate
  PnlTracker q(c);
  q.on_mid(100.0);
  q.on_fill(fill(1, Side::Buy, 99, 2));
  CHECK_NEAR(q.fees_usd(), -0.0198, 1e-12);
  CHECK_NEAR(q.equity_usd(), 2.0 + 0.0198, 1e-12);
}

static void test_round_trip_at_unchanged_mid_earns_the_captured_spread() {
  PnlTracker p(unit_cfg());
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Buy, 99, 1));           // +1
  p.on_fill(fill(2, Side::Sell, 101, 1));         // +1
  CHECK(p.position_lots() == 0);
  CHECK_NEAR(p.equity_usd(), 2.0, 1e-12);
  CHECK_NEAR(p.cash_usd(), 2.0, 1e-12);           // flat: all equity is cash
}

static void test_adverse_selection_example() {
  // Buy at 99 (mid 100), then the price falls to 96: we earned +1 on the fill and lost 4 holding.
  PnlTracker p(unit_cfg());
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Buy, 99, 1));
  p.on_mid(96.0);
  CHECK_NEAR(p.spread_usd(), 1.0, 1e-12);
  CHECK_NEAR(p.inventory_usd(), -4.0, 1e-12);
  CHECK_NEAR(p.equity_usd(), -3.0, 1e-12);
}

static void test_identity_cash_plus_position_times_mid_minus_fees_on_random_paths() {
  std::mt19937_64 rng(7);
  for (int trial = 0; trial < 20; ++trial) {
    PnlConfig c;
    c.tick_usd = 0.1;
    c.lot_btc = 0.001;
    c.maker_fee_bps = static_cast<double>(trial % 5) - 1.0;
    PnlTracker p(c);
    double mid = 270000.0;
    p.on_mid(mid);
    for (int i = 0; i < 400; ++i) {
      mid += static_cast<double>(static_cast<int>(rng() % 5) - 2) * 0.5;
      p.on_mid(mid);
      if (rng() % 3 == 0) {
        const Side s = rng() % 2 ? Side::Buy : Side::Sell;
        const Price px = static_cast<Price>(mid) + (s == Side::Buy ? -1 : 1);
        p.on_fill(fill(static_cast<Ns>(i), s, px, static_cast<Qty>(1 + rng() % 20)));
      }
    }
    const double direct = p.cash_usd() + p.position_btc() * mid * c.tick_usd - p.fees_usd();
    CHECK_NEAR(p.equity_usd(), direct, 1e-6);   // the split is an exact identity
  }
}

static void test_max_drawdown_and_position_extremes() {
  PnlTracker p(unit_cfg());
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Buy, 100, 5));          // spread part 0
  p.on_mid(103.0);                                // equity +15 (peak)
  p.on_mid(99.0);                                 // equity -5: drawdown 20
  p.on_mid(101.0);                                // equity +5
  CHECK_NEAR(p.max_drawdown_usd(), 20.0, 1e-12);
  p.on_fill(fill(2, Side::Sell, 101, 9));         // now short 4
  CHECK(p.max_abs_position_lots() == 5);
  CHECK(p.position_lots() == -4);
}

static void test_liquidation_cost_crosses_half_the_spread_plus_fee() {
  PnlConfig c = unit_cfg();
  c.taker_fee_bps = 5.0;
  PnlTracker p(c);
  p.on_mid(100.0);
  p.on_fill(fill(1, Side::Buy, 99, 4));           // long 4; selling at the bid 99.5? use bid 99, ask 101
  // exit at the bid 99: slip = (100 - 99) * 4 = 4 ; fee = 99 * 4 * 5e-4 = 0.198
  CHECK_NEAR(p.liquidation_cost_usd(99, 101), 4.0 + 0.198, 1e-12);
  PnlTracker s(c);
  s.on_mid(100.0);
  s.on_fill(fill(1, Side::Sell, 101, 2));         // short 2: buy back at the ask 101: slip 1*2, fee 101*2*5e-4
  CHECK_NEAR(s.liquidation_cost_usd(99, 101), 2.0 + 0.101, 1e-12);
  PnlTracker flat(c);
  flat.on_mid(100.0);
  CHECK_NEAR(flat.liquidation_cost_usd(99, 101), 0.0, 1e-12);
}

// ---- markouts --------------------------------------------------------------

static void test_markout_buy_is_mid_after_minus_price() {
  MarkoutTracker m({1 * sec, 10 * sec});
  m.on_fill(fill(0, Side::Buy, 99, 1));
  m.advance(1 * sec, 100.0);                      // the mid in force at +1 s is 100: markout +1
  CHECK(m.count(0) == 1 && m.count(1) == 0);
  CHECK_NEAR(m.mean_ticks(0), 1.0, 1e-12);
  m.advance(10 * sec, 97.0);                      // at +10 s the mid is 97: markout -2
  CHECK_NEAR(m.mean_ticks(1), -2.0, 1e-12);
}

static void test_markout_sell_has_the_opposite_sign() {
  MarkoutTracker m({1 * sec});
  m.on_fill(fill(0, Side::Sell, 101, 1));
  m.advance(1 * sec, 99.0);                       // sold at 101, mid fell to 99: +2 for us
  CHECK_NEAR(m.mean_ticks(0), 2.0, 1e-12);
  CHECK_NEAR(m.mean_ticks_side(0, Side::Sell), 2.0, 1e-12);
  CHECK(m.count_side(0, Side::Buy) == 0);
}

static void test_markout_waits_until_the_horizon_and_averages() {
  MarkoutTracker m({2 * sec});
  m.on_fill(fill(0, Side::Buy, 100, 1));
  m.on_fill(fill(1 * sec, Side::Buy, 100, 1));
  m.advance(1 * sec, 105.0);                      // neither has reached 2 s
  CHECK(m.count(0) == 0 && m.unmatured(0) == 2);
  m.advance(2 * sec, 102.0);                      // the first matures: +2
  CHECK(m.count(0) == 1 && m.unmatured(0) == 1);
  m.advance(3 * sec, 106.0);                      // the second matures: +6
  CHECK(m.count(0) == 2);
  CHECK_NEAR(m.mean_ticks(0), 4.0, 1e-12);        // (2 + 6) / 2
}

static void test_markout_buys_and_sells_are_averaged_separately() {
  MarkoutTracker m({1 * sec});
  m.on_fill(fill(0, Side::Buy, 100, 1));
  m.on_fill(fill(0, Side::Sell, 101, 1));
  m.advance(1 * sec, 100.0);                      // buy: 0 ; sell: +1
  CHECK_NEAR(m.mean_ticks_side(0, Side::Buy), 0.0, 1e-12);
  CHECK_NEAR(m.mean_ticks_side(0, Side::Sell), 1.0, 1e-12);
  CHECK_NEAR(m.mean_ticks(0), 0.5, 1e-12);
}

static void test_markout_weighted_by_size() {
  MarkoutTracker m({1 * sec});
  m.on_fill(fill(0, Side::Buy, 100, 1));          // 1 lot
  m.on_fill(fill(0, Side::Buy, 100, 9));          // 9 lots
  m.advance(1 * sec, 104.0);                      // same fill price and same mid: both +4 ticks, so any weighting gives 4
  CHECK_NEAR(m.mean_ticks(0), 4.0, 1e-12);
  CHECK_NEAR(m.mean_ticks_by_lot(0), 4.0, 1e-12);
  CHECK(m.lots(0) == 10);
  MarkoutTracker n({1 * sec, 2 * sec});
  n.on_fill(fill(0, Side::Buy, 100, 1));
  n.on_fill(fill(1 * sec, Side::Sell, 100, 9));
  n.advance(1 * sec, 104.0);                      // buy at 100, mid 104: +4 for 1 lot. (the sell has not matured)
  n.advance(2 * sec, 98.0);                       // sell at 100 (h = 1 s matures at 2 s), mid 98: +2 for 9 lots
  CHECK_NEAR(n.mean_ticks(0), (4.0 + 2.0) / 2.0, 1e-12);                 // plain average of two fills
  CHECK_NEAR(n.mean_ticks_by_lot(0), (4.0 * 1 + 2.0 * 9) / 10.0, 1e-12);  // weighted by size: 2.2
}

int main() {
  RUN(test_markout_weighted_by_size);
  RUN(test_buy_below_mid_earns_the_gap_immediately);
  RUN(test_sell_above_mid_earns_the_gap);
  RUN(test_inventory_pnl_is_position_times_mid_change);
  RUN(test_fees_and_rebates);
  RUN(test_round_trip_at_unchanged_mid_earns_the_captured_spread);
  RUN(test_adverse_selection_example);
  RUN(test_identity_cash_plus_position_times_mid_minus_fees_on_random_paths);
  RUN(test_max_drawdown_and_position_extremes);
  RUN(test_liquidation_cost_crosses_half_the_spread_plus_fee);
  RUN(test_markout_buy_is_mid_after_minus_price);
  RUN(test_markout_sell_has_the_opposite_sign);
  RUN(test_markout_waits_until_the_horizon_and_averages);
  RUN(test_markout_buys_and_sells_are_averaged_separately);
  return finish();
}
