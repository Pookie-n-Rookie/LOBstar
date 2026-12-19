// Exchange simulator: queue position, fills, latency, cancels. Every expected number below is
// worked out by hand in the comment next to it.

#include "check.hpp"
#include "lobstar/exchange_sim.hpp"

using namespace lobstar;
using namespace lobstar::mm;

static constexpr Ns ms = 1'000'000;

static TopQuote top(Price bid, std::uint64_t bq, Price ask, std::uint64_t aq) {
  TopQuote t;
  t.valid = true;
  t.bid = bid;
  t.bid_qty = bq;
  t.ask = ask;
  t.ask_qty = aq;
  return t;
}

// Set up an exchange that has seen one quote, then place an order that arrives instantly.
struct Fixture {
  SimExchange ex;
  explicit Fixture(SimConfig c = {}) : ex(c) { ex.on_quote(0, top(100, 10, 101, 8)); }
};

static void test_join_best_bid_queue_is_displayed_size() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);
  const auto v = f.ex.view(id);
  CHECK(v.live && v.queue_ahead == 10 && v.remaining == 5 && !v.behind);
}

static void test_trade_at_our_price_consumes_queue_then_fills() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);
  f.ex.on_trade(2, Side::Sell, 100, 4);              // 10 - 4 = 6 ahead
  CHECK(f.ex.view(id).queue_ahead == 6 && f.ex.fills().empty());
  f.ex.on_trade(3, Side::Sell, 100, 6);              // 6 - 6 = 0 ahead, nothing left over
  CHECK(f.ex.view(id).queue_ahead == 0 && f.ex.fills().empty());
  f.ex.on_trade(4, Side::Sell, 100, 3);              // 3 reach us: partial fill of 3, 2 remain
  CHECK(f.ex.fills().size() == 1 && f.ex.fills()[0].qty == 3 && f.ex.fills()[0].price == 100);
  CHECK(f.ex.view(id).remaining == 2);
  f.ex.on_trade(5, Side::Sell, 100, 9);              // 9 available, only 2 remain: fill 2, order gone
  CHECK(f.ex.fills().size() == 2 && f.ex.fills()[1].qty == 2);
  CHECK(!f.ex.is_open(id));
}

static void test_trade_excess_over_queue_in_one_print() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);
  f.ex.on_trade(2, Side::Sell, 100, 12);             // 10 ahead eaten, 2 reach us
  CHECK(f.ex.fills().size() == 1 && f.ex.fills()[0].qty == 2 && f.ex.view(id).remaining == 3);
}

static void test_trade_through_fills_completely() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);
  f.ex.on_trade(2, Side::Sell, 99, 1);               // traded below our bid: we were ahead, all 5 fill
  CHECK(f.ex.fills().size() == 1 && f.ex.fills()[0].qty == 5 && f.ex.fills()[0].price == 100);
  CHECK(!f.ex.is_open(id));
}

static void test_wrong_side_or_better_price_trades_do_nothing() {
  Fixture f;
  f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);
  f.ex.on_trade(2, Side::Buy, 100, 50);              // buyer aggressor does not hit a bid
  f.ex.on_trade(3, Side::Sell, 101, 50);             // seller aggressor but at a higher price than our bid
  CHECK(f.ex.fills().empty() && f.ex.view(1).queue_ahead == 10);
}

static void test_improving_the_price_puts_us_first() {
  SimExchange ex;
  ex.on_quote(0, top(100, 10, 103, 8));
  const OrderId id = ex.submit(1, Side::Buy, 101, 4);   // one tick better than the best bid
  ex.deliver(1, true);
  CHECK(ex.view(id).queue_ahead == 0);
  ex.on_trade(2, Side::Sell, 101, 3);                    // first in line: fills 3 at once
  CHECK(ex.fills().size() == 1 && ex.fills()[0].qty == 3 && ex.view(id).remaining == 1);
}

static void test_ask_side_mirrors_the_bid_side() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Sell, 101, 5);
  f.ex.deliver(1, true);
  CHECK(f.ex.view(id).queue_ahead == 8);                  // displayed ask size
  f.ex.on_trade(2, Side::Buy, 101, 8);                    // exactly the queue
  CHECK(f.ex.fills().empty());
  f.ex.on_trade(3, Side::Buy, 102, 1);                    // through our price: fill all 5
  CHECK(f.ex.fills().size() == 1 && f.ex.fills()[0].qty == 5 && f.ex.fills()[0].side == Side::Sell);
}

static void test_post_only_rejects_a_crossing_order() {
  Fixture f;
  f.ex.submit(1, Side::Buy, 101, 5);                      // 101 = the ask: would trade
  f.ex.submit(1, Side::Sell, 100, 5);                     // 100 = the bid: would trade
  f.ex.deliver(1, true);
  CHECK(f.ex.open_orders() == 0 && f.ex.stats().rejected_crossing == 2 && f.ex.fills().empty());
}

static void test_order_before_any_quote_is_rejected() {
  SimExchange ex;
  ex.submit(1, Side::Buy, 100, 5);
  ex.deliver(1, true);
  CHECK(ex.open_orders() == 0 && ex.stats().rejected_no_market == 1);
}

static void test_latency_order_arrives_late_and_sees_the_later_book() {
  SimConfig c;
  c.latency_ns = 5 * ms;
  Fixture f(c);
  const OrderId id = f.ex.submit(10 * ms, Side::Buy, 100, 5);   // arrives at 15 ms
  f.ex.deliver(12 * ms, false);
  CHECK(!f.ex.view(id).live);                                    // still in flight
  f.ex.on_trade(12 * ms, Side::Sell, 100, 50);                   // a big trade while we are in flight: no fill
  CHECK(f.ex.fills().empty());
  f.ex.on_quote(13 * ms, top(100, 4, 101, 8));                   // displayed size is now 4
  f.ex.deliver(16 * ms, false);                                  // arrival at 15 ms is before 16 ms
  CHECK(f.ex.view(id).live && f.ex.view(id).queue_ahead == 4);   // queue is what was shown AT ARRIVAL
}

static void test_arrival_exactly_at_an_event_time_is_processed_after_the_event() {
  SimConfig c;
  c.latency_ns = 5 * ms;
  Fixture f(c);
  const OrderId id = f.ex.submit(10 * ms, Side::Buy, 100, 5);   // arrives at 15 ms
  f.ex.deliver(15 * ms, false);                                  // before the event at 15 ms: not delivered
  CHECK(!f.ex.view(id).live);
  f.ex.on_quote(15 * ms, top(100, 6, 101, 8));
  f.ex.deliver(15 * ms, true);                                   // after it: delivered, sees size 6
  CHECK(f.ex.view(id).live && f.ex.view(id).queue_ahead == 6);
}

static void test_cancel_latency_fills_can_happen_while_cancel_is_in_flight() {
  SimConfig c;
  c.latency_ns = 5 * ms;
  Fixture f(c);
  const OrderId id = f.ex.submit(0, Side::Buy, 100, 5);
  f.ex.deliver(6 * ms, true);                                    // live at 5 ms, queue 10
  f.ex.cancel(10 * ms, id);                                      // takes effect at 15 ms
  f.ex.deliver(12 * ms, false);
  f.ex.on_trade(12 * ms, Side::Sell, 100, 13);                   // 10 ahead + 3 to us, before the cancel lands
  CHECK(f.ex.fills().size() == 1 && f.ex.fills()[0].qty == 3);
  f.ex.deliver(16 * ms, true);                                   // the cancel arrives: 2 remain, removed
  CHECK(!f.ex.is_open(id) && f.ex.stats().cancelled == 1);
  f.ex.on_trade(17 * ms, Side::Sell, 100, 100);                  // after the cancel: nothing more
  CHECK(f.ex.fills().size() == 1);
}

static void test_cancel_of_a_filled_order_is_counted_as_too_late() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);
  f.ex.on_trade(2, Side::Sell, 99, 1);                           // fills completely
  f.ex.cancel(3, id);
  CHECK(f.ex.stats().cancel_too_late == 1);
}

static void test_conservative_queue_clamps_but_never_assumes_cancels_help() {
  Fixture f;                                                     // displayed 10 at the bid
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);                                         // queue_ahead = 10
  f.ex.on_quote(2, top(100, 14, 101, 8));                        // more joined behind us: no change
  CHECK(f.ex.view(id).queue_ahead == 10);
  f.ex.on_quote(3, top(100, 7, 101, 8));                         // displayed 7 < 10: cancels. Clamp to 7
  CHECK(f.ex.view(id).queue_ahead == 7);
  f.ex.on_quote(4, top(100, 12, 101, 8));                        // size grows again: still 7
  CHECK(f.ex.view(id).queue_ahead == 7);
}

static void test_proportional_model_removes_a_share_of_the_queue_for_unexplained_drops() {
  SimConfig c;
  c.model = FillModel::Proportional;
  SimExchange ex(c);
  ex.on_quote(0, top(100, 20, 101, 8));
  const OrderId id = ex.submit(1, Side::Buy, 100, 5);
  ex.deliver(1, true);                                           // queue_ahead = 20 (all of the display)
  ex.on_quote(2, top(100, 30, 101, 8));                          // 10 joined behind us
  CHECK(ex.view(id).queue_ahead == 20);
  ex.on_quote(3, top(100, 15, 101, 8));                          // 15 left of 30, no trades: half the queue cancelled
  CHECK(ex.view(id).queue_ahead == 10);                          // 20 * (1 - 15/30) = 10 (and <= displayed 15)
}

static void test_proportional_model_does_not_double_count_trades() {
  SimConfig c;
  c.model = FillModel::Proportional;
  SimExchange ex(c);
  ex.on_quote(0, top(100, 20, 101, 8));
  const OrderId id = ex.submit(1, Side::Buy, 100, 5);
  ex.deliver(1, true);                                           // 20 ahead
  ex.on_trade(2, Side::Sell, 100, 8);                            // 12 ahead
  ex.on_quote(2, top(100, 12, 101, 8));                          // display fell by exactly the traded 8: explained
  CHECK(ex.view(id).queue_ahead == 12);
}

static void test_proportional_model_explained_part_of_a_drop_is_exactly_the_trades() {
  // Chosen so the clamp to the displayed size cannot hide a wrong "explained" amount.
  SimConfig c;
  c.model = FillModel::Proportional;
  SimExchange ex(c);
  ex.on_quote(0, top(100, 40, 101, 8));
  const OrderId id = ex.submit(1, Side::Buy, 100, 5);
  ex.deliver(1, true);                                           // queue_ahead = 40
  ex.on_quote(2, top(100, 60, 101, 8));                          // 20 joined behind us: queue_ahead still 40
  ex.on_trade(3, Side::Sell, 100, 10);                           // 30 ahead
  ex.on_quote(4, top(100, 40, 101, 8));                          // 60 -> 40: drop 20, trades explain 10, 10 unexplained
  // share removed = unexplained / (before - traded) = 10 / 50 = 0.2 -> 30 * 0.8 = 24 (display 40 does not clamp)
  CHECK(ex.view(id).queue_ahead == 24);
}

static void test_ask_side_new_best_price_puts_us_first() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Sell, 101, 5);
  f.ex.deliver(1, true);                                         // behind 8 at 101
  f.ex.on_quote(2, top(100, 10, 102, 30));                       // the ask level 101 is gone: we are inside the new best
  CHECK(f.ex.view(id).queue_ahead == 0);
}

static void test_best_price_moving_through_us_fills_us() {
  SimExchange ex;
  ex.on_quote(0, top(100, 10, 103, 8));
  const OrderId id = ex.submit(1, Side::Buy, 102, 4);            // improved to 102 (ask is 103)
  ex.deliver(1, true);
  ex.on_quote(2, top(100, 10, 102, 5));                          // the ask came down to our price: we trade
  CHECK(ex.fills().size() == 1 && ex.fills()[0].qty == 4 && ex.fills()[0].price == 102 && !ex.is_open(id));
}

static void test_level_consumed_makes_us_the_new_best_price() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);                                         // behind 10 at 100
  f.ex.on_quote(2, top(99, 30, 101, 8));                         // the best bid fell to 99: our level is the best
  CHECK(f.ex.view(id).queue_ahead == 0);
}

static void test_arriving_behind_the_best_price_only_fills_on_a_trade_through() {
  SimExchange ex;
  ex.on_quote(0, top(100, 10, 101, 8));
  const OrderId id = ex.submit(1, Side::Buy, 99, 5);             // worse than the best bid: depth at 99 unknown
  ex.deliver(1, true);
  CHECK(ex.view(id).behind);
  ex.on_trade(2, Side::Sell, 99, 1000);                          // trades AT our price: queue unknown, no fill
  CHECK(ex.fills().empty());
  ex.on_trade(3, Side::Sell, 98, 1);                             // through our price: fill
  CHECK(ex.fills().size() == 1 && ex.fills()[0].qty == 5);
}

static void test_behind_order_goes_to_the_back_when_the_best_price_returns() {
  SimExchange ex;
  ex.on_quote(0, top(100, 10, 101, 8));
  const OrderId id = ex.submit(1, Side::Buy, 99, 5);
  ex.deliver(1, true);
  ex.on_quote(2, top(99, 40, 101, 8));                           // best bid is now our price with 40 displayed
  CHECK(!ex.view(id).behind && ex.view(id).queue_ahead == 40);   // assume the worst: all of it is ahead
}

static void test_a_level_behind_the_best_keeps_its_queue_position() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);                                         // 10 ahead at 100
  f.ex.on_quote(2, top(101, 3, 102, 8));                         // a higher bid appeared; our 100 is now second
  CHECK(f.ex.view(id).queue_ahead == 10);                        // nobody ahead of us at 100 left
  f.ex.on_trade(3, Side::Sell, 100, 4);                          // the 101 level must have traded out first
  CHECK(f.ex.view(id).queue_ahead == 6);
}

static void test_partial_fill_then_cancel() {
  Fixture f;
  const OrderId id = f.ex.submit(1, Side::Buy, 100, 5);
  f.ex.deliver(1, true);
  f.ex.on_trade(2, Side::Sell, 100, 12);                         // fills 2
  f.ex.cancel(3, id);
  f.ex.deliver(3, true);
  CHECK(f.ex.stats().fills == 1 && f.ex.stats().filled_lots == 2 && f.ex.stats().cancelled == 1);
  CHECK(f.ex.open_orders() == 0);
}

static void test_two_orders_are_independent() {
  Fixture f;
  const OrderId a = f.ex.submit(1, Side::Buy, 100, 5);
  const OrderId b = f.ex.submit(1, Side::Sell, 101, 5);
  f.ex.deliver(1, true);
  f.ex.on_trade(2, Side::Sell, 99, 1);                           // fills only the bid
  CHECK(!f.ex.is_open(a) && f.ex.is_open(b));
}

int main() {
  RUN(test_join_best_bid_queue_is_displayed_size);
  RUN(test_trade_at_our_price_consumes_queue_then_fills);
  RUN(test_trade_excess_over_queue_in_one_print);
  RUN(test_trade_through_fills_completely);
  RUN(test_wrong_side_or_better_price_trades_do_nothing);
  RUN(test_improving_the_price_puts_us_first);
  RUN(test_ask_side_mirrors_the_bid_side);
  RUN(test_post_only_rejects_a_crossing_order);
  RUN(test_order_before_any_quote_is_rejected);
  RUN(test_latency_order_arrives_late_and_sees_the_later_book);
  RUN(test_arrival_exactly_at_an_event_time_is_processed_after_the_event);
  RUN(test_cancel_latency_fills_can_happen_while_cancel_is_in_flight);
  RUN(test_cancel_of_a_filled_order_is_counted_as_too_late);
  RUN(test_conservative_queue_clamps_but_never_assumes_cancels_help);
  RUN(test_proportional_model_removes_a_share_of_the_queue_for_unexplained_drops);
  RUN(test_proportional_model_does_not_double_count_trades);
  RUN(test_proportional_model_explained_part_of_a_drop_is_exactly_the_trades);
  RUN(test_ask_side_new_best_price_puts_us_first);
  RUN(test_best_price_moving_through_us_fills_us);
  RUN(test_level_consumed_makes_us_the_new_best_price);
  RUN(test_arriving_behind_the_best_price_only_fills_on_a_trade_through);
  RUN(test_behind_order_goes_to_the_back_when_the_best_price_returns);
  RUN(test_a_level_behind_the_best_keeps_its_queue_position);
  RUN(test_partial_fill_then_cancel);
  RUN(test_two_orders_are_independent);
  return finish();
}
