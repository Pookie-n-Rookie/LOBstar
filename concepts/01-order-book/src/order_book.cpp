#include "lobstar/order_book.hpp"

#include <algorithm>
#include <cstdio>

namespace lobstar {

OrderBook::OrderBook(const BookConfig& cfg)
    : cfg_(cfg),
      pool_(cfg.max_orders),
      index_(cfg.max_orders),
      bids_(cfg.num_levels),
      asks_(cfg.num_levels) {
  trades_.reserve(4096);
}

bool OrderBook::in_range(Price p) const noexcept {
  const std::int64_t off = static_cast<std::int64_t>(p) - static_cast<std::int64_t>(cfg_.min_price);
  return off >= 0 && off < static_cast<std::int64_t>(cfg_.num_levels);
}

// ---- FIFO list helpers -----------------------------------------------------

void OrderBook::link_back(Level& lv, std::uint32_t slot) noexcept {
  Order& o = pool_[slot];
  o.prev = lv.tail;
  o.next = kNil;
  if (lv.tail != kNil) {
    pool_[lv.tail].next = slot;
  } else {
    lv.head = slot;
  }
  lv.tail = slot;
  lv.total += o.qty;
}

void OrderBook::unlink(Level& lv, std::uint32_t slot) noexcept {
  const Order& o = pool_[slot];
  if (o.prev != kNil) {
    pool_[o.prev].next = o.next;
  } else {
    lv.head = o.next;
  }
  if (o.next != kNil) {
    pool_[o.next].prev = o.prev;
  } else {
    lv.tail = o.prev;
  }
  lv.total -= o.qty;
}

// ---- resting and removing --------------------------------------------------

void OrderBook::rest(OrderId id, Side side, Price price, Qty qty) noexcept {
  const std::uint32_t slot = pool_.alloc();  // caller guarantees the pool is not full
  Order& o = pool_[slot];
  o.id = id;
  o.qty = qty;
  o.price = price;
  o.side = side;
  index_.insert(id, slot);

  BookSide& bs = book_side(side);
  const std::uint32_t li = level_index(price);
  Level& lv = bs.levels[li];
  const bool was_empty = (lv.head == kNil);
  link_back(lv, slot);
  if (was_empty) bs.bm.set(li);
}

void OrderBook::remove(std::uint32_t slot) noexcept {
  const Order& o = pool_[slot];
  BookSide& bs = book_side(o.side);
  const std::uint32_t li = level_index(o.price);
  Level& lv = bs.levels[li];
  unlink(lv, slot);
  if (lv.head == kNil) bs.bm.clear(li);
  index_.erase(o.id);
  pool_.release(slot);
}

// ---- matching --------------------------------------------------------------

// Walks the opposite side from the best price outward, filling the oldest order
// first at each level. Returns the quantity left unfilled.
Qty OrderBook::match(OrderId id, Side side, Price limit, Qty qty, bool market) noexcept {
  BookSide& opp = book_side(opposite(side));
  while (qty > 0 && !opp.bm.empty()) {
    const std::uint32_t li = (side == Side::Buy) ? opp.bm.lowest() : opp.bm.highest();
    const Price level_price = cfg_.min_price + static_cast<Price>(li);
    if (!market) {
      const bool crosses = (side == Side::Buy) ? (level_price <= limit) : (level_price >= limit);
      if (!crosses) break;
    }
    Level& lv = opp.levels[li];
    while (qty > 0 && lv.head != kNil) {
      const std::uint32_t slot = lv.head;
      Order& r = pool_[slot];
      const Qty fill = std::min(qty, r.qty);
      trades_.push_back(Trade{r.id, id, level_price, fill, side});
      qty -= fill;
      r.qty -= fill;
      lv.total -= fill;
      if (r.qty == 0) {
        index_.erase(r.id);
        unlink(lv, slot);  // r.qty is 0, so the level total is not touched twice
        pool_.release(slot);
      }
    }
    if (lv.head == kNil) opp.bm.clear(li);
  }
  return qty;
}

// ---- public operations -----------------------------------------------------

Status OrderBook::add_limit(OrderId id, Side side, Price price, Qty qty) {
  if (qty == 0) return Status::ZeroQty;
  if (id == kInvalidOrderId) return Status::InvalidId;
  if (!in_range(price)) return Status::PriceOutOfRange;
  if (index_.find(id) != kNil) return Status::DuplicateId;
  if (pool_.used() == pool_.capacity()) return Status::PoolFull;

  const Qty left = match(id, side, price, qty, /*market=*/false);
  if (left > 0) rest(id, side, price, left);
  return Status::Ok;
}

Status OrderBook::add_market(OrderId id, Side side, Qty qty) {
  if (qty == 0) return Status::ZeroQty;
  if (id == kInvalidOrderId) return Status::InvalidId;
  match(id, side, /*limit=*/0, qty, /*market=*/true);
  return Status::Ok;
}

Status OrderBook::cancel(OrderId id) {
  const std::uint32_t slot = index_.find(id);
  if (slot == kNil) return Status::NotFound;
  remove(slot);
  return Status::Ok;
}

Status OrderBook::modify(OrderId id, Qty new_qty, Price new_price) {
  const std::uint32_t slot = index_.find(id);
  if (slot == kNil) return Status::NotFound;

  if (new_qty == 0) {
    remove(slot);
    return Status::Ok;
  }
  if (!in_range(new_price)) return Status::PriceOutOfRange;

  Order& o = pool_[slot];
  if (new_price == o.price && new_qty <= o.qty) {
    // Pure reduction: keep the queue position.
    Level& lv = book_side(o.side).levels[level_index(o.price)];
    lv.total -= (o.qty - new_qty);
    o.qty = new_qty;
    return Status::Ok;
  }

  // Price change or size increase: loses priority. Remove and re-add.
  const Side side = o.side;
  remove(slot);
  const Qty left = match(id, side, new_price, new_qty, /*market=*/false);
  if (left > 0) rest(id, side, new_price, left);
  return Status::Ok;
}

// ---- queries ---------------------------------------------------------------

std::optional<Price> OrderBook::best_bid() const noexcept {
  if (bids_.bm.empty()) return std::nullopt;
  return cfg_.min_price + static_cast<Price>(bids_.bm.highest());
}

std::optional<Price> OrderBook::best_ask() const noexcept {
  if (asks_.bm.empty()) return std::nullopt;
  return cfg_.min_price + static_cast<Price>(asks_.bm.lowest());
}

std::uint64_t OrderBook::qty_at(Side side, Price price) const noexcept {
  if (!in_range(price)) return 0;
  return book_side(side).levels[level_index(price)].total;
}

// ---- test support ----------------------------------------------------------

std::vector<OrderBook::LevelView> OrderBook::dump() const {
  std::vector<LevelView> out;
  auto collect = [&](Side s, bool descending) {
    const BookSide& bs = book_side(s);
    std::vector<LevelView> tmp;
    for (std::uint32_t i = 0; i < cfg_.num_levels; ++i) {
      const Level& lv = bs.levels[i];
      if (lv.head == kNil) continue;
      LevelView v{s, cfg_.min_price + static_cast<Price>(i), lv.total, {}};
      for (std::uint32_t k = lv.head; k != kNil; k = pool_[k].next) {
        v.orders.push_back(OrderView{pool_[k].id, pool_[k].qty});
      }
      tmp.push_back(std::move(v));
    }
    if (descending) std::reverse(tmp.begin(), tmp.end());
    out.insert(out.end(), tmp.begin(), tmp.end());
  };
  collect(Side::Buy, true);
  collect(Side::Sell, false);
  return out;
}

bool OrderBook::validate(std::string* why) const {
  auto fail = [&](const char* msg, std::uint64_t a = 0, std::uint64_t b = 0) {
    if (why != nullptr) {
      char buf[160];
      std::snprintf(buf, sizeof buf, "%s (%llu, %llu)", msg, static_cast<unsigned long long>(a),
                    static_cast<unsigned long long>(b));
      *why = buf;
    }
    return false;
  };

  std::uint32_t counted = 0;
  for (const Side s : {Side::Buy, Side::Sell}) {
    const BookSide& bs = book_side(s);
    for (std::uint32_t li = 0; li < cfg_.num_levels; ++li) {
      const Level& lv = bs.levels[li];
      const bool occupied = (lv.head != kNil);
      if (occupied != bs.bm.test(li)) return fail("bitmap bit disagrees with level", li);
      if ((lv.head == kNil) != (lv.tail == kNil)) return fail("head/tail mismatch", li);
      if (!occupied) {
        if (lv.total != 0) return fail("empty level has non-zero total", li);
        continue;
      }
      std::uint64_t sum = 0;
      std::uint32_t prev = kNil;
      std::uint32_t last = kNil;
      for (std::uint32_t k = lv.head; k != kNil; k = pool_[k].next) {
        const Order& o = pool_[k];
        if (o.prev != prev) return fail("prev link broken", li, k);
        if (o.side != s) return fail("order on wrong side", li, k);
        if (o.price != cfg_.min_price + static_cast<Price>(li)) return fail("order at wrong price", li, k);
        if (o.qty == 0) return fail("resting order with zero qty", li, k);
        if (index_.find(o.id) != k) return fail("id index does not point at order", o.id, k);
        sum += o.qty;
        prev = k;
        last = k;
        if (++counted > pool_.capacity()) return fail("cycle or overflow in lists", li);
      }
      if (last != lv.tail) return fail("tail does not match last order", li);
      if (sum != lv.total) return fail("level total does not match sum", sum, lv.total);
    }
  }
  if (counted != pool_.used()) return fail("resting orders != pool used", counted, pool_.used());
  if (index_.size() != pool_.used()) return fail("index size != pool used", index_.size(), pool_.used());
  if (pool_.free_list_length() != pool_.capacity() - pool_.used()) return fail("free list length wrong");

  const auto bid = best_bid();
  const auto ask = best_ask();
  if (bid && ask && *bid >= *ask) {
    return fail("book is crossed", static_cast<std::uint64_t>(*bid), static_cast<std::uint64_t>(*ask));
  }
  return true;
}

}  // namespace lobstar
