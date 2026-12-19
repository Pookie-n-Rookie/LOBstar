#include "lobstar/event_gen.hpp"

#include <algorithm>
#include <random>

#include "lobstar/order_book.hpp"

namespace lobstar {

namespace {

FileHeader make_header() {
  FileHeader h{};
  h.min_price = 4000;
  h.num_levels = 2048;
  h.max_orders = 1U << 17;
  h.tick_size = 0.01;
  h.qty_unit = 0.001;
  return h;
}

Event make_event(std::uint64_t ts, EventType type, OrderId id, Side side, Price price, Qty qty) {
  Event e{};
  e.ts_ns = ts;
  e.id = id;
  e.price = price;
  e.qty = qty;
  e.type = static_cast<std::uint8_t>(type);
  e.side = side == Side::Buy ? 0 : 1;
  return e;
}

}  // namespace

GeneratedStream generate_l3(std::size_t n, std::uint64_t seed) {
  GeneratedStream out;
  out.header = make_header();
  out.events.reserve(n);
  std::mt19937_64 rng(seed);
  auto rnd = [&](std::uint64_t k) { return rng() % k; };

  OrderBook scratch(book_config_of(out.header));  // tracks which orders are really resting
  std::vector<OrderId> live;
  OrderId next_id = 1;
  Price mid = 5000;
  std::uint64_t ts = 1'000'000'000ULL;

  while (out.events.size() < n) {
    mid = std::clamp<Price>(mid + static_cast<Price>(rnd(3)) - 1, 4800, 5200);
    ts += 500 + rnd(9000);
    const std::uint64_t r = rnd(100);
    scratch.clear_trades();

    if (r < 45) {  // passive limit order
      const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
      const Price off = 1 + static_cast<Price>(rnd(30));
      const Price price = side == Side::Buy ? mid - off : mid + off;
      const Qty qty = static_cast<Qty>(1 + rnd(100));
      const OrderId id = next_id++;
      out.events.push_back(make_event(ts, EventType::Add, id, side, price, qty));
      scratch.add_limit(id, side, price, qty);
      if (scratch.contains(id)) live.push_back(id);
    } else if (r < 70) {  // cancel something that is still resting
      OrderId victim = kInvalidOrderId;
      while (!live.empty()) {
        const std::size_t k = rnd(live.size());
        const OrderId cand = live[k];
        live[k] = live.back();
        live.pop_back();
        if (scratch.contains(cand)) {
          victim = cand;
          break;
        }
      }
      if (victim == kInvalidOrderId) continue;
      out.events.push_back(make_event(ts, EventType::Cancel, victim, Side::Buy, 0, 0));
      scratch.cancel(victim);
    } else if (r < 80) {  // modify something that is still resting
      OrderId victim = kInvalidOrderId;
      for (int tries = 0; tries < 8 && !live.empty(); ++tries) {
        const OrderId cand = live[rnd(live.size())];
        if (scratch.contains(cand)) {
          victim = cand;
          break;
        }
      }
      if (victim == kInvalidOrderId) continue;
      const Price price = mid + static_cast<Price>(rnd(41)) - 20;
      const Qty qty = static_cast<Qty>(1 + rnd(100));
      out.events.push_back(make_event(ts, EventType::Modify, victim, Side::Buy, price, qty));
      scratch.modify(victim, qty, price);
    } else if (r < 92) {  // aggressive limit order that crosses
      const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
      const Price price = side == Side::Buy ? mid + 3 : mid - 3;
      const Qty qty = static_cast<Qty>(1 + rnd(150));
      const OrderId id = next_id++;
      out.events.push_back(make_event(ts, EventType::Add, id, side, price, qty));
      scratch.add_limit(id, side, price, qty);
      if (scratch.contains(id)) live.push_back(id);
    } else {  // market order
      const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
      const Qty qty = static_cast<Qty>(1 + rnd(200));
      const OrderId id = next_id++;
      out.events.push_back(make_event(ts, EventType::Market, id, side, 0, qty));
      scratch.add_market(id, side, qty);
    }
  }
  return out;
}

GeneratedStream generate_l2(std::size_t n, std::uint64_t seed) {
  GeneratedStream out;
  out.header = make_header();
  out.events.reserve(n);
  std::mt19937_64 rng(seed);
  auto rnd = [&](std::uint64_t k) { return rng() % k; };

  const Price base = out.header.min_price;
  std::vector<Qty> bid(out.header.num_levels, 0);
  std::vector<Qty> ask(out.header.num_levels, 0);
  auto at = [&](Price p) { return static_cast<std::size_t>(p - base); };

  Price mid = 5000;
  std::uint64_t ts = 1'000'000'000ULL;
  auto emit = [&](Side side, Price price, Qty qty) {
    (side == Side::Buy ? bid : ask)[at(price)] = qty;
    out.events.push_back(make_event(ts, EventType::LevelSet, 0, side, price, qty));
  };

  // Opening snapshot: 30 levels each side.
  for (Price off = 1; off <= 30; ++off) {
    emit(Side::Buy, mid - off, static_cast<Qty>(1 + rnd(300)));
    emit(Side::Sell, mid + off, static_cast<Qty>(1 + rnd(300)));
  }

  while (out.events.size() < n) {
    ts += 500 + rnd(9000);
    if (rnd(25) == 0) mid = std::clamp<Price>(mid + (rnd(2) == 0 ? 1 : -1), 4800, 5200);
    const std::uint64_t r = rnd(100);

    if (r < 8) {  // a trade at the touch (information only)
      Price best_bid = base, best_ask = base;
      for (Price p = mid + 60; p >= mid - 60; --p) if (bid[at(p)] != 0) { best_bid = p; break; }
      for (Price p = mid - 60; p <= mid + 60; ++p) if (ask[at(p)] != 0) { best_ask = p; break; }
      const Side aggressor = rnd(2) == 0 ? Side::Buy : Side::Sell;
      out.events.push_back(make_event(ts, EventType::Trade, 0, aggressor,
                                      aggressor == Side::Buy ? best_ask : best_bid, static_cast<Qty>(1 + rnd(50))));
      continue;
    }

    const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
    const Price price = side == Side::Buy ? mid - static_cast<Price>(rnd(30)) : mid + 1 + static_cast<Price>(rnd(30));
    const Qty qty = rnd(100) < 30 ? 0 : static_cast<Qty>(1 + rnd(300));

    // Like an exchange, never leave the book crossed: delete the other side first.
    if (qty != 0) {
      const Price top = base + static_cast<Price>(out.header.num_levels);
      if (side == Side::Buy) {
        for (Price p = base; p <= price; ++p) {
          if (ask[at(p)] != 0) emit(Side::Sell, p, 0);
        }
      } else {
        for (Price p = price; p < top; ++p) {
          if (bid[at(p)] != 0) emit(Side::Buy, p, 0);
        }
      }
    }
    emit(side, price, qty);
  }
  out.events.resize(n);
  return out;
}

}  // namespace lobstar
