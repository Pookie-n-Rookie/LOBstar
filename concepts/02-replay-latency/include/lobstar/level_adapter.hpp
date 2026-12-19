#pragma once
// Turns "level-2" updates into operations on our order-level book.
//
// Public exchange feeds usually say "the total size at price P is now Q", without
// individual orders. Our book works with orders. The adapter bridges the two by keeping
// exactly ONE synthetic order per (side, price) level:
//
//   Q == 0, level exists   -> cancel the synthetic order
//   level is empty, Q > 0  -> add a synthetic order of size Q
//   Q < current            -> modify down (keeps its queue position)
//   Q > current            -> modify up (goes to the back of the queue)
//
// Honest limitation: with only level totals we cannot know who is in the queue or where
// a real order sits, so queue-position results on level-2 data are approximations.
//
// A level-2 feed never shows a crossed book. If a new bid arrives at or above the best
// ask, the feed has implicitly deleted those asks (we just have not seen their update
// yet), so the adapter removes them first rather than letting the book generate trades.

#include <cstdint>

#include "lobstar/order_book.hpp"

namespace lobstar {

class LevelAdapter {
 public:
  LevelAdapter(OrderBook& book, Price min_price) noexcept : book_(book), min_price_(min_price) {}

  Status set_level(Side side, Price price, Qty qty) {
    if (!book_.price_in_window(price)) return Status::PriceOutOfRange;
    const std::uint64_t cur = book_.qty_at(side, price);
    const OrderId id = synthetic_id(side, price);

    if (qty == 0) return cur == 0 ? Status::Ok : book_.cancel(id);
    if (cur == qty) return Status::Ok;
    if (cur != 0) return book_.modify(id, qty, price);

    remove_crossed_levels(side, price);
    return book_.add_limit(id, side, price, qty);
  }

  OrderId synthetic_id(Side side, Price price) const noexcept {
    const auto off = static_cast<std::uint64_t>(price - min_price_);
    return ((off << 1) | (side == Side::Sell ? 1U : 0U)) + 1U;
  }

 private:
  void remove_crossed_levels(Side side, Price price) {
    if (side == Side::Buy) {
      for (;;) {
        const auto ask = book_.best_ask();
        if (!ask || *ask > price) break;
        if (book_.cancel(synthetic_id(Side::Sell, *ask)) != Status::Ok) break;
      }
    } else {
      for (;;) {
        const auto bid = book_.best_bid();
        if (!bid || *bid < price) break;
        if (book_.cancel(synthetic_id(Side::Buy, *bid)) != Status::Ok) break;
      }
    }
  }

  OrderBook& book_;
  Price min_price_;
};

}  // namespace lobstar
