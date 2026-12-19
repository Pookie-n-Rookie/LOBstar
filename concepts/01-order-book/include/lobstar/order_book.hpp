#pragma once
// Limit order book with price-time priority.
//
// Layout (see ARCHITECTURE.md):
//   price ladder  : one array of levels per side, index = price - min_price
//   level         : intrusive FIFO list of orders plus the level's total quantity
//   bitmap        : one bit per level so the best price is found in a few instructions
//   order pool    : all orders live in one preallocated array
//   id index      : order id -> pool slot, for O(1) cancel and modify
//
// No heap allocation happens after construction (the trade log is reserved up front;
// call clear_trades() regularly so it never has to grow).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "lobstar/id_index.hpp"
#include "lobstar/level_bitmap.hpp"
#include "lobstar/order_pool.hpp"
#include "lobstar/types.hpp"

namespace lobstar {

class OrderBook {
 public:
  struct OrderView {
    OrderId id;
    Qty qty;
    bool operator==(const OrderView&) const = default;
  };
  struct LevelView {
    Side side;
    Price price;
    std::uint64_t total;
    std::vector<OrderView> orders;  // oldest first
    bool operator==(const LevelView&) const = default;
  };

  explicit OrderBook(const BookConfig& cfg);

  // Rest or match a limit order. Any unfilled remainder rests in the book.
  Status add_limit(OrderId id, Side side, Price price, Qty qty);

  // Match against the book at any price. Any unfilled remainder is discarded.
  Status add_market(OrderId id, Side side, Qty qty);

  Status cancel(OrderId id);

  // new_qty == 0 cancels. Same price and a smaller or equal quantity keeps the queue
  // position. Anything else loses priority: the order is removed and re-added
  // (and may match immediately).
  Status modify(OrderId id, Qty new_qty, Price new_price);

  std::optional<Price> best_bid() const noexcept;
  std::optional<Price> best_ask() const noexcept;
  std::uint64_t qty_at(Side side, Price price) const noexcept;
  std::size_t order_count() const noexcept { return pool_.used(); }
  bool contains(OrderId id) const noexcept { return index_.find(id) != kNil; }
  bool price_in_window(Price p) const noexcept { return in_range(p); }

  // Trades produced since the last clear_trades(), in execution order.
  const std::vector<Trade>& trades() const noexcept { return trades_; }
  void clear_trades() noexcept { trades_.clear(); }

  // For tests: full state in a canonical order (bids high to low, then asks low to high).
  std::vector<LevelView> dump() const;

  // For tests: checks every internal invariant. On failure writes the reason to *why.
  bool validate(std::string* why = nullptr) const;

 private:
  struct Level {
    std::uint32_t head{kNil};
    std::uint32_t tail{kNil};
    std::uint64_t total{0};
  };
  struct BookSide {
    std::vector<Level> levels;
    LevelBitmap bm;
    explicit BookSide(std::uint32_t n) : levels(n), bm(n) {}
  };

  BookSide& book_side(Side s) noexcept { return s == Side::Buy ? bids_ : asks_; }
  const BookSide& book_side(Side s) const noexcept { return s == Side::Buy ? bids_ : asks_; }

  bool in_range(Price p) const noexcept;
  std::uint32_t level_index(Price p) const noexcept {
    return static_cast<std::uint32_t>(p - cfg_.min_price);
  }

  void link_back(Level& lv, std::uint32_t slot) noexcept;
  void unlink(Level& lv, std::uint32_t slot) noexcept;
  void rest(OrderId id, Side side, Price price, Qty qty) noexcept;
  void remove(std::uint32_t slot) noexcept;
  Qty match(OrderId id, Side side, Price limit, Qty qty, bool market) noexcept;

  BookConfig cfg_;
  OrderPool pool_;
  IdIndex index_;
  BookSide bids_;
  BookSide asks_;
  std::vector<Trade> trades_;
};

}  // namespace lobstar
