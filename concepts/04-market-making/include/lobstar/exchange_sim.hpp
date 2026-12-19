#pragma once
// A simulated exchange for our own passive orders, driven by recorded market data.
//
// We only know the best bid and ask (with sizes) and the trades. So the model works at the top
// of the book and is deliberately conservative. An order of ours becomes a fill only through real
// traded volume (or the market moving through our price).
//
//   Our order joins the queue at its price. "queue_ahead" = volume that was there before us.
//
//     arrival   at the best price      queue_ahead = displayed size at that price
//               one tick better        queue_ahead = 0 (we become the best price)
//               worse than the best    unknown depth: we assume we are at the very back, and
//                                      only a trade THROUGH our price fills us
//     trade     at our price           reduces queue_ahead first; only the excess fills us
//               through our price      fills us completely (we were ahead of that trade)
//     quote     size at our price      Conservative: queue_ahead = min(queue_ahead, displayed)
//               drops (cancels)        (everyone ahead is inside the displayed size, so it is an
//                                      upper bound; cancels ahead are NOT assumed to help us)
//                                      Proportional: the part of the drop not explained by trades
//                                      removes the same share of queue_ahead (optimistic)
//               best price moves
//               through our price      we are filled
//
//   latency   an order or a cancel reaches the exchange `latency_ns` after we send it.
//             Fills can happen while a cancel is still in flight.
//   post-only an order that would cross the market on arrival is rejected, never matched.
//
// Assumptions that always apply (stated in the README): our small orders do not move the market;
// every fill is at our own limit price; there is no hidden or iceberg liquidity.

#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

#include "lobstar/types.hpp"

namespace lobstar::mm {

using Ns = std::uint64_t;

enum class FillModel : std::uint8_t { Conservative, Proportional };

struct SimConfig {
  Ns latency_ns = 0;
  FillModel model = FillModel::Conservative;
};

// Best bid and ask with sizes, as last published. Sizes in lots.
struct TopQuote {
  bool valid = false;
  Price bid = 0;
  Price ask = 0;
  std::uint64_t bid_qty = 0;
  std::uint64_t ask_qty = 0;
};

struct Fill {
  Ns ts;
  OrderId id;
  Side side;
  Price price;
  Qty qty;
};

struct SimStats {
  std::uint64_t submitted = 0;
  std::uint64_t rejected_crossing = 0;   // post-only: would have crossed on arrival
  std::uint64_t rejected_no_market = 0;  // arrived before any quote was known
  std::uint64_t cancelled = 0;           // removed by a cancel before filling completely
  std::uint64_t cancel_too_late = 0;     // cancel reached the exchange after the order was gone
  std::uint64_t fills = 0;
  std::uint64_t filled_lots = 0;
  // Why each fill happened (counts of fills), to see how much of the result rests on which assumption:
  std::uint64_t fills_trade_at_price = 0;   // a trade printed at our price, after the queue ahead of us was used up
  std::uint64_t fills_trade_through = 0;    // a trade printed at a worse price than ours: we must have been reached
  std::uint64_t fills_quote_through = 0;    // the best price on the other side moved to or through our price
};

enum class FillCause : std::uint8_t { TradeAtPrice, TradeThrough, QuoteThrough };

class SimExchange {
 public:
  explicit SimExchange(SimConfig cfg = {}) : cfg_(cfg) { orders_.reserve(16); }

  // Send a passive limit order. Returns its id. It reaches the exchange at now + latency.
  OrderId submit(Ns now, Side side, Price price, Qty qty) {
    Order o;
    o.id = next_id_++;
    o.side = side;
    o.price = price;
    o.remaining = qty;
    o.state = State::InFlight;
    o.arrive_ts = now + cfg_.latency_ns;
    orders_.push_back(o);
    ++stats_.submitted;
    return o.id;
  }

  // Ask the exchange to cancel. Takes effect at now + latency.
  void cancel(Ns now, OrderId id) {
    for (Order& o : orders_) {
      if (o.id == id) {
        if (o.cancel_ts == kNever) o.cancel_ts = now + cfg_.latency_ns;
        return;
      }
    }
    ++stats_.cancel_too_late;  // already filled or gone
  }

  // True while the order is in flight or resting (it may still have a cancel in flight).
  bool is_open(OrderId id) const {
    for (const Order& o : orders_) {
      if (o.id == id) return true;
    }
    return false;
  }

  // Deliver arrivals and cancels that are due. `inclusive` decides whether those due exactly at
  // `ts` count. Call with false BEFORE applying the market event at `ts`, with true AFTER.
  void deliver(Ns ts, bool inclusive) {
    for (;;) {
      // Next due action in time order (arrival before cancel at equal times).
      Order* pick = nullptr;
      Ns best = kNever;
      bool is_cancel = false;
      for (Order& o : orders_) {
        if (o.state == State::InFlight && due(o.arrive_ts, ts, inclusive) && o.arrive_ts < best) {
          best = o.arrive_ts;
          pick = &o;
          is_cancel = false;
        }
        if (o.cancel_ts != kNever && due(o.cancel_ts, ts, inclusive) && o.cancel_ts < best) {
          best = o.cancel_ts;
          pick = &o;
          is_cancel = true;
        }
      }
      if (!pick) return;
      if (is_cancel) {
        ++stats_.cancelled;
        erase(*pick);
      } else {
        arrive(*pick, best);
      }
    }
  }

  // A trade printed on the tape. `aggressor` is the side that crossed the spread.
  void on_trade(Ns ts, Side aggressor, Price price, Qty qty) {
    // Volume traded at the displayed best price explains part of the next size change there.
    if (last_.valid) {
      if (aggressor == Side::Sell && price == last_.bid) bid_traded_ += qty;
      if (aggressor == Side::Buy && price == last_.ask) ask_traded_ += qty;
    }
    for (std::size_t i = 0; i < orders_.size();) {
      Order& o = orders_[i];
      bool removed = false;
      if (o.state == State::Live && o.side == opposite(aggressor)) {
        const bool through = o.side == Side::Buy ? price < o.price : price > o.price;
        if (through) {
          removed = fill(o, ts, o.remaining, FillCause::TradeThrough);
        } else if (price == o.price) {
          if (qty <= o.queue_ahead) {
            o.queue_ahead -= qty;
          } else {
            const std::uint64_t excess = qty - o.queue_ahead;
            o.queue_ahead = 0;
            removed = fill(o, ts, static_cast<Qty>(std::min<std::uint64_t>(excess, o.remaining)),
                           FillCause::TradeAtPrice);
          }
        }
      }
      if (!removed) ++i;
    }
  }

  // The best bid/ask changed. Call once per COMPLETE update (not in the middle of one).
  void on_quote(Ns ts, const TopQuote& now) {
    const TopQuote prior = last_;
    last_ = now;
    if (now.valid) {
      for (std::size_t i = 0; i < orders_.size();) {
        Order& o = orders_[i];
        bool removed = false;
        if (o.state == State::Live) {
          if (o.side == Side::Buy) {
            if (o.price >= now.ask) removed = fill(o, ts, o.remaining, FillCause::QuoteThrough);   // market moved through us
            else update_queue(o, prior, now.bid, now.bid_qty, prior.bid, prior.bid_qty, bid_traded_);
          } else {
            if (o.price <= now.bid) removed = fill(o, ts, o.remaining, FillCause::QuoteThrough);
            else update_queue(o, prior, now.ask, now.ask_qty, prior.ask, prior.ask_qty, ask_traded_);
          }
        }
        if (!removed) ++i;
      }
    }
    bid_traded_ = 0;
    ask_traded_ = 0;
  }

  const std::vector<Fill>& fills() const { return fills_; }
  void clear_fills() { fills_.clear(); }
  const SimStats& stats() const { return stats_; }

  // For tests and the display.
  struct View {
    bool found;
    bool live;
    std::uint64_t queue_ahead;
    Qty remaining;
    bool behind;
  };
  View view(OrderId id) const {
    for (const Order& o : orders_) {
      if (o.id == id) return {true, o.state == State::Live, o.queue_ahead, o.remaining, o.behind};
    }
    return {false, false, 0, 0, false};
  }
  std::size_t open_orders() const { return orders_.size(); }

 private:
  static constexpr Ns kNever = std::numeric_limits<Ns>::max();
  static constexpr std::uint64_t kUnknownQueue = std::numeric_limits<std::uint64_t>::max() / 4;

  enum class State : std::uint8_t { InFlight, Live };

  struct Order {
    OrderId id = 0;
    Side side = Side::Buy;
    Price price = 0;
    Qty remaining = 0;
    State state = State::InFlight;
    Ns arrive_ts = 0;
    Ns cancel_ts = kNever;
    std::uint64_t queue_ahead = 0;
    bool behind = false;  // arrived worse than the best price: queue unknown
  };

  static bool due(Ns t, Ns ts, bool inclusive) { return inclusive ? t <= ts : t < ts; }

  void erase(const Order& o) {
    const std::size_t i = static_cast<std::size_t>(&o - orders_.data());
    orders_.erase(orders_.begin() + static_cast<std::ptrdiff_t>(i));
  }

  // Returns true if the order was removed (fully filled).
  bool fill(Order& o, Ns ts, Qty qty, FillCause cause) {
    if (qty == 0) return false;
    fills_.push_back({ts, o.id, o.side, o.price, qty});
    ++stats_.fills;
    switch (cause) {
      case FillCause::TradeAtPrice: ++stats_.fills_trade_at_price; break;
      case FillCause::TradeThrough: ++stats_.fills_trade_through; break;
      case FillCause::QuoteThrough: ++stats_.fills_quote_through; break;
    }
    stats_.filled_lots += qty;
    o.remaining -= qty;
    if (o.remaining == 0) {
      erase(o);
      return true;
    }
    return false;
  }

  void arrive(Order& o, Ns ts) {
    if (!last_.valid) {
      ++stats_.rejected_no_market;
      erase(o);
      return;
    }
    if (o.side == Side::Buy) {
      if (o.price >= last_.ask) { ++stats_.rejected_crossing; erase(o); return; }
      if (o.price > last_.bid) o.queue_ahead = 0;
      else if (o.price == last_.bid) o.queue_ahead = last_.bid_qty;
      else { o.queue_ahead = kUnknownQueue; o.behind = true; }
    } else {
      if (o.price <= last_.bid) { ++stats_.rejected_crossing; erase(o); return; }
      if (o.price < last_.ask) o.queue_ahead = 0;
      else if (o.price == last_.ask) o.queue_ahead = last_.ask_qty;
      else { o.queue_ahead = kUnknownQueue; o.behind = true; }
    }
    o.state = State::Live;
    (void)ts;
  }

  // Shared by both sides: our price level's displayed size after a quote update.
  void update_queue(Order& o, const TopQuote& prior, Price best_now, std::uint64_t qty_now, Price best_before,
                    std::uint64_t qty_before, std::uint64_t traded) const {
    const bool better_than_best = o.side == Side::Buy ? o.price > best_now : o.price < best_now;
    if (better_than_best) {
      // Everyone who was ahead of us at our price is gone and we are now the best price.
      o.queue_ahead = 0;
      o.behind = false;
      return;
    }
    if (o.price != best_now) return;  // our level is behind the best price: no information about it
    if (o.behind) {
      // The best price came back to our level; we are assumed to be at the back of what is shown.
      o.queue_ahead = qty_now;
      o.behind = false;
      return;
    }
    if (cfg_.model == FillModel::Proportional && prior.valid && best_before == best_now && qty_before > qty_now) {
      const std::uint64_t drop = qty_before - qty_now;
      const std::uint64_t unexplained = drop > traded ? drop - traded : 0;
      const std::uint64_t basis = qty_before > traded ? qty_before - traded : 0;
      if (unexplained > 0 && basis > 0) {
        const double keep = 1.0 - static_cast<double>(unexplained) / static_cast<double>(basis);
        o.queue_ahead = static_cast<std::uint64_t>(static_cast<double>(o.queue_ahead) * std::max(0.0, keep));
      }
    }
    o.queue_ahead = std::min(o.queue_ahead, qty_now);  // never more than what is displayed
  }

  SimConfig cfg_;
  std::vector<Order> orders_;
  std::vector<Fill> fills_;
  SimStats stats_;
  TopQuote last_;
  OrderId next_id_ = 1;
  std::uint64_t bid_traded_ = 0;  // trade volume at the best bid since the last quote update
  std::uint64_t ask_traded_ = 0;
};

}  // namespace lobstar::mm
