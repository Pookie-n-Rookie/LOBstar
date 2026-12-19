// Unit tests for the order book. Each test states a market rule in plain terms and
// checks the book obeys it. No framework: CHECK prints the failing line and carries on.

#include <cstdio>
#include <string>

#include "lobstar/order_book.hpp"

using namespace lobstar;

static int g_failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);    \
      ++g_failures;                                                    \
    }                                                                  \
  } while (0)

static BookConfig cfg() { return BookConfig{100, 200, 64}; }  // prices 100..299, 64 orders

static void check_valid(const OrderBook& b) {
  std::string why;
  const bool ok = b.validate(&why);
  if (!ok) std::printf("  validate: %s\n", why.c_str());
  CHECK(ok);
}

static void test_empty_book() {
  OrderBook b(cfg());
  CHECK(!b.best_bid().has_value());
  CHECK(!b.best_ask().has_value());
  CHECK(b.order_count() == 0);
  check_valid(b);
}

static void test_resting_orders_set_best_prices() {
  OrderBook b(cfg());
  CHECK(b.add_limit(1, Side::Buy, 150, 10) == Status::Ok);
  CHECK(b.add_limit(2, Side::Buy, 152, 5) == Status::Ok);
  CHECK(b.add_limit(3, Side::Sell, 160, 7) == Status::Ok);
  CHECK(b.add_limit(4, Side::Sell, 158, 3) == Status::Ok);
  CHECK(b.best_bid() == 152);
  CHECK(b.best_ask() == 158);
  CHECK(b.qty_at(Side::Buy, 150) == 10);
  CHECK(b.trades().empty());
  check_valid(b);
}

static void test_crossing_order_fills_at_resting_price() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 150, 10);
  // Buyer is willing to pay 155 but trades at the resting price 150.
  CHECK(b.add_limit(2, Side::Buy, 155, 4) == Status::Ok);
  CHECK(b.trades().size() == 1);
  CHECK(b.trades()[0] == (Trade{1, 2, 150, 4, Side::Buy}));
  CHECK(b.qty_at(Side::Sell, 150) == 6);
  CHECK(!b.best_bid().has_value());  // fully filled, nothing rests
  check_valid(b);
}

static void test_partial_fill_rests_remainder() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 150, 4);
  b.add_limit(2, Side::Buy, 151, 10);  // 4 trade, 6 rest at 151
  CHECK(b.trades().size() == 1);
  CHECK(b.best_bid() == 151);
  CHECK(b.qty_at(Side::Buy, 151) == 6);
  CHECK(!b.best_ask().has_value());
  check_valid(b);
}

static void test_price_time_priority() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 150, 5);  // oldest
  b.add_limit(2, Side::Sell, 150, 5);
  b.add_limit(3, Side::Sell, 149, 5);  // better price, newer
  b.add_limit(9, Side::Buy, 150, 12);
  // Best price first (149), then oldest at 150 (id 1), then id 2 for the rest.
  CHECK(b.trades().size() == 3);
  CHECK(b.trades()[0].resting_id == 3 && b.trades()[0].price == 149 && b.trades()[0].qty == 5);
  CHECK(b.trades()[1].resting_id == 1 && b.trades()[1].qty == 5);
  CHECK(b.trades()[2].resting_id == 2 && b.trades()[2].qty == 2);
  CHECK(b.qty_at(Side::Sell, 150) == 3);
  check_valid(b);
}

static void test_market_order_sweeps_levels_and_discards_remainder() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 150, 3);
  b.add_limit(2, Side::Sell, 151, 3);
  CHECK(b.add_market(9, Side::Buy, 10) == Status::Ok);  // only 6 available
  CHECK(b.trades().size() == 2);
  CHECK(!b.best_ask().has_value());
  CHECK(!b.best_bid().has_value());  // the unfilled 4 did not rest
  CHECK(b.order_count() == 0);
  check_valid(b);
}

static void test_cancel() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Buy, 150, 10);
  b.add_limit(2, Side::Buy, 150, 10);
  b.add_limit(3, Side::Buy, 149, 10);
  CHECK(b.cancel(1) == Status::Ok);
  CHECK(b.qty_at(Side::Buy, 150) == 10);
  CHECK(b.cancel(2) == Status::Ok);
  CHECK(b.best_bid() == 149);  // level 150 emptied, best price moved down
  CHECK(b.cancel(2) == Status::NotFound);
  CHECK(b.cancel(777) == Status::NotFound);
  check_valid(b);
}

static void test_modify_reduce_keeps_priority() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 150, 10);
  b.add_limit(2, Side::Sell, 150, 10);
  CHECK(b.modify(1, 4, 150) == Status::Ok);  // smaller, same price: keeps first place
  b.add_market(9, Side::Buy, 5);
  CHECK(b.trades().size() == 2);
  CHECK(b.trades()[0].resting_id == 1 && b.trades()[0].qty == 4);
  CHECK(b.trades()[1].resting_id == 2 && b.trades()[1].qty == 1);
  check_valid(b);
}

static void test_modify_same_qty_keeps_priority() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 150, 5);
  b.add_limit(2, Side::Sell, 150, 5);
  CHECK(b.modify(1, 5, 150) == Status::Ok);  // nothing changes, so nothing is lost
  b.add_market(9, Side::Buy, 3);
  CHECK(b.trades().size() == 1);
  CHECK(b.trades()[0].resting_id == 1);
  check_valid(b);
}

static void test_modify_increase_loses_priority() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 150, 5);
  b.add_limit(2, Side::Sell, 150, 5);
  CHECK(b.modify(1, 8, 150) == Status::Ok);  // bigger: goes to the back of the queue
  b.add_market(9, Side::Buy, 3);
  CHECK(b.trades().size() == 1);
  CHECK(b.trades()[0].resting_id == 2);
  check_valid(b);
}

static void test_modify_price_can_match() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Sell, 155, 5);
  b.add_limit(2, Side::Buy, 150, 5);
  CHECK(b.modify(2, 5, 155) == Status::Ok);  // buyer raises price into the ask
  CHECK(b.trades().size() == 1);
  CHECK(b.trades()[0].resting_id == 1 && b.trades()[0].aggressor_id == 2);
  CHECK(b.order_count() == 0);
  check_valid(b);
}

static void test_modify_to_zero_cancels() {
  OrderBook b(cfg());
  b.add_limit(1, Side::Buy, 150, 5);
  CHECK(b.modify(1, 0, 150) == Status::Ok);
  CHECK(b.order_count() == 0);
  CHECK(b.modify(1, 5, 150) == Status::NotFound);
  check_valid(b);
}

static void test_rejections() {
  BookConfig small{100, 20, 3};
  OrderBook b(small);
  CHECK(b.add_limit(1, Side::Buy, 105, 0) == Status::ZeroQty);
  CHECK(b.add_limit(kInvalidOrderId, Side::Buy, 105, 1) == Status::InvalidId);
  CHECK(b.add_limit(1, Side::Buy, 99, 1) == Status::PriceOutOfRange);
  CHECK(b.add_limit(1, Side::Buy, 120, 1) == Status::PriceOutOfRange);
  CHECK(b.add_limit(1, Side::Buy, 105, 1) == Status::Ok);
  CHECK(b.add_limit(1, Side::Buy, 106, 1) == Status::DuplicateId);
  CHECK(b.add_limit(2, Side::Buy, 104, 1) == Status::Ok);
  CHECK(b.add_limit(3, Side::Buy, 103, 1) == Status::Ok);
  CHECK(b.add_limit(4, Side::Buy, 102, 1) == Status::PoolFull);
  CHECK(b.order_count() == 3);
  check_valid(b);
}

static void test_slots_are_reused() {
  OrderBook b(BookConfig{100, 50, 4});
  for (OrderId round = 0; round < 1000; ++round) {
    CHECK(b.add_limit(round + 1, Side::Buy, 110, 1) == Status::Ok);
    CHECK(b.cancel(round + 1) == Status::Ok);
  }
  CHECK(b.order_count() == 0);
  check_valid(b);
}

static void test_wide_book_bitmap() {
  // Enough levels that the bitmap needs three tiers (64 * 64 = 4096 per two tiers).
  OrderBook b(BookConfig{0, 10000, 100});
  b.add_limit(1, Side::Buy, 4999, 1);
  b.add_limit(2, Side::Buy, 3, 1);
  b.add_limit(3, Side::Sell, 5000, 1);
  b.add_limit(4, Side::Sell, 9998, 1);
  CHECK(b.trades().empty());  // bids are all below asks, so nothing trades
  CHECK(b.best_bid() == 4999);
  CHECK(b.best_ask() == 5000);
  b.cancel(1);
  CHECK(b.best_bid() == 3);
  b.cancel(3);
  CHECK(b.best_ask() == 9998);
  b.cancel(4);
  CHECK(!b.best_ask().has_value());
  b.cancel(2);
  CHECK(!b.best_bid().has_value());
  check_valid(b);
}

int main() {
  struct T {
    const char* name;
    void (*fn)();
  };
  const T tests[] = {
      {"empty_book", test_empty_book},
      {"resting_orders_set_best_prices", test_resting_orders_set_best_prices},
      {"crossing_order_fills_at_resting_price", test_crossing_order_fills_at_resting_price},
      {"partial_fill_rests_remainder", test_partial_fill_rests_remainder},
      {"price_time_priority", test_price_time_priority},
      {"market_order_sweeps_levels", test_market_order_sweeps_levels_and_discards_remainder},
      {"cancel", test_cancel},
      {"modify_reduce_keeps_priority", test_modify_reduce_keeps_priority},
      {"modify_same_qty_keeps_priority", test_modify_same_qty_keeps_priority},
      {"modify_increase_loses_priority", test_modify_increase_loses_priority},
      {"modify_price_can_match", test_modify_price_can_match},
      {"modify_to_zero_cancels", test_modify_to_zero_cancels},
      {"rejections", test_rejections},
      {"slots_are_reused", test_slots_are_reused},
      {"wide_book_bitmap", test_wide_book_bitmap},
  };
  for (const T& t : tests) {
    const int before = g_failures;
    t.fn();
    std::printf("%-40s %s\n", t.name, g_failures == before ? "ok" : "FAILED");
  }
  std::printf("\n%s (%d failed checks)\n", g_failures == 0 ? "ALL PASSED" : "FAILURES", g_failures);
  return g_failures == 0 ? 0 : 1;
}
