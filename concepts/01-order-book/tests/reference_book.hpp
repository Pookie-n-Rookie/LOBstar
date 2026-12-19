#pragma once
// A deliberately simple order book used only as a test oracle.
// It follows the same rules as lobstar::OrderBook but uses std::map and std::list,
// so it is easy to read and easy to trust. The fast book is checked against it.

#include <iterator>
#include <list>
#include <map>
#include <unordered_map>
#include <vector>

#include "lobstar/order_book.hpp"

namespace lobstar::test {

class ReferenceBook {
 public:
  explicit ReferenceBook(const BookConfig& cfg) : cfg_(cfg) {}

  Status add_limit(OrderId id, Side side, Price price, Qty qty) {
    if (qty == 0) return Status::ZeroQty;
    if (id == kInvalidOrderId) return Status::InvalidId;
    if (!in_range(price)) return Status::PriceOutOfRange;
    if (idx_.count(id) != 0) return Status::DuplicateId;
    if (idx_.size() == cfg_.max_orders) return Status::PoolFull;
    const Qty left = match(id, side, price, qty, false);
    if (left > 0) rest(id, side, price, left);
    return Status::Ok;
  }

  Status add_market(OrderId id, Side side, Qty qty) {
    if (qty == 0) return Status::ZeroQty;
    if (id == kInvalidOrderId) return Status::InvalidId;
    match(id, side, 0, qty, true);
    return Status::Ok;
  }

  Status cancel(OrderId id) {
    auto it = idx_.find(id);
    if (it == idx_.end()) return Status::NotFound;
    erase_loc(it->second);
    idx_.erase(it);
    return Status::Ok;
  }

  Status modify(OrderId id, Qty new_qty, Price new_price) {
    auto it = idx_.find(id);
    if (it == idx_.end()) return Status::NotFound;
    if (new_qty == 0) {
      erase_loc(it->second);
      idx_.erase(it);
      return Status::Ok;
    }
    if (!in_range(new_price)) return Status::PriceOutOfRange;
    Loc& loc = it->second;
    if (new_price == loc.price && new_qty <= loc.it->qty) {
      loc.it->qty = new_qty;
      return Status::Ok;
    }
    const Side side = loc.side;
    erase_loc(loc);
    idx_.erase(it);
    const Qty left = match(id, side, new_price, new_qty, false);
    if (left > 0) rest(id, side, new_price, left);
    return Status::Ok;
  }

  // For the fuzzer: where is this order right now?
  bool lookup(OrderId id, Price* price, Qty* qty) const {
    auto it = idx_.find(id);
    if (it == idx_.end()) return false;
    *price = it->second.price;
    *qty = it->second.it->qty;
    return true;
  }

  std::optional<Price> best_bid() const {
    if (bids_.empty()) return std::nullopt;
    return std::prev(bids_.end())->first;
  }
  std::optional<Price> best_ask() const {
    if (asks_.empty()) return std::nullopt;
    return asks_.begin()->first;
  }
  std::size_t order_count() const { return idx_.size(); }

  const std::vector<Trade>& trades() const { return trades_; }
  void clear_trades() { trades_.clear(); }

  std::vector<OrderBook::LevelView> dump() const {
    std::vector<OrderBook::LevelView> out;
    for (auto it = bids_.rbegin(); it != bids_.rend(); ++it) out.push_back(view(Side::Buy, it->first, it->second));
    for (auto it = asks_.begin(); it != asks_.end(); ++it) out.push_back(view(Side::Sell, it->first, it->second));
    return out;
  }

 private:
  struct Ord {
    OrderId id;
    Qty qty;
  };
  using Fifo = std::list<Ord>;
  struct Loc {
    Side side;
    Price price;
    Fifo::iterator it;
  };

  bool in_range(Price p) const {
    const long long off = static_cast<long long>(p) - static_cast<long long>(cfg_.min_price);
    return off >= 0 && off < static_cast<long long>(cfg_.num_levels);
  }

  static OrderBook::LevelView view(Side s, Price p, const Fifo& f) {
    OrderBook::LevelView v{s, p, 0, {}};
    for (const Ord& o : f) {
      v.orders.push_back({o.id, o.qty});
      v.total += o.qty;
    }
    return v;
  }

  void rest(OrderId id, Side side, Price price, Qty qty) {
    auto& book = (side == Side::Buy) ? bids_ : asks_;
    Fifo& f = book[price];
    f.push_back(Ord{id, qty});
    idx_[id] = Loc{side, price, std::prev(f.end())};
  }

  void erase_loc(Loc& loc) {
    auto& book = (loc.side == Side::Buy) ? bids_ : asks_;
    auto lit = book.find(loc.price);
    lit->second.erase(loc.it);
    if (lit->second.empty()) book.erase(lit);
  }

  Qty match(OrderId id, Side side, Price limit, Qty qty, bool market) {
    auto& opp = (side == Side::Buy) ? asks_ : bids_;
    while (qty > 0 && !opp.empty()) {
      auto lit = (side == Side::Buy) ? opp.begin() : std::prev(opp.end());
      const Price p = lit->first;
      if (!market) {
        const bool crosses = (side == Side::Buy) ? (p <= limit) : (p >= limit);
        if (!crosses) break;
      }
      Fifo& f = lit->second;
      while (qty > 0 && !f.empty()) {
        Ord& r = f.front();
        const Qty fill = std::min(qty, r.qty);
        trades_.push_back(Trade{r.id, id, p, fill, side});
        qty -= fill;
        r.qty -= fill;
        if (r.qty == 0) {
          idx_.erase(r.id);
          f.pop_front();
        }
      }
      if (f.empty()) opp.erase(lit);
    }
    return qty;
  }

  BookConfig cfg_;
  std::map<Price, Fifo> bids_;
  std::map<Price, Fifo> asks_;
  std::unordered_map<OrderId, Loc> idx_;
  std::vector<Trade> trades_;
};

}  // namespace lobstar::test
