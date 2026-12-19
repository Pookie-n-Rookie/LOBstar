#pragma once
// The market maker: where to quote, and how to keep the exchange's orders in line with that.
//
// Fair value and reservation price (all in ticks):
//
//   fair        = mid + beta * signal            the signal predicts the next move; beta = 0 turns it off
//   reservation = fair - skew * inventory        inventory is position / max_position, in [-1, +1]
//                                                (long: lower the price we want, so we sell more easily)
//   want bid    = floor(reservation - half_spread)
//   want ask    = ceil (reservation + half_spread)
//
// Because only the best level's queue is modelled, we quote at the best price or better, never
// behind it:
//
//   bid price = clamp(want bid, best bid, best ask - 1)       ask price = clamp(want ask, best bid + 1, best ask)
//
// and we step back entirely when the model says the best price is a bad one to trade at:
//
//   no bid if want bid  < best bid - pull_tolerance           (the price is about to fall: do not buy at the touch)
//   no ask if want ask  > best ask + pull_tolerance
//
// plus the risk guards (position limit, kill switch, stale data).
//
// Messages: a quote is only replaced when its price changes, and new or replaced quotes are
// throttled to one per requote interval per side. Pulling a quote is never throttled.

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "lobstar/exchange_sim.hpp"

namespace lobstar::mm {

struct StrategyParams {
  double beta = 1.0;
  double half_spread_ticks = 0.5;
  double skew_ticks = 2.0;
  double pull_tolerance_ticks = 1.0;
  Qty order_qty = 10;                         // lots
  std::int64_t max_position_lots = 100;       // used for the inventory ratio
  Ns requote_interval_ns = 100'000'000;       // 100 ms
};

struct SideQuote {
  bool active = false;
  Price price = 0;
};
struct QuoteDecision {
  SideQuote bid, ask;
  bool bid_pulled_by_signal = false;  // inactive because of the pull rule (not risk or position)
  bool ask_pulled_by_signal = false;
};

// Pure function: the same inputs always give the same quotes. Tested by hand-computed cases.
inline QuoteDecision decide_quotes(const TopQuote& top, double signal_ticks, std::int64_t position_lots, bool may_buy,
                                   bool may_sell, const StrategyParams& p) {
  QuoteDecision d;
  if (!top.valid || top.ask <= top.bid) return d;
  constexpr double kEps = 1e-9;
  const double mid = 0.5 * (static_cast<double>(top.bid) + static_cast<double>(top.ask));
  const double inv = p.max_position_lots > 0
                         ? std::clamp(static_cast<double>(position_lots) / static_cast<double>(p.max_position_lots), -1.0, 1.0)
                         : 0.0;
  const double reservation = mid + p.beta * signal_ticks - p.skew_ticks * inv;
  const double want_bid = std::floor(reservation - p.half_spread_ticks + kEps);
  const double want_ask = std::ceil(reservation + p.half_spread_ticks - kEps);

  if (may_buy) {
    if (want_bid < static_cast<double>(top.bid) - p.pull_tolerance_ticks - kEps) {
      d.bid_pulled_by_signal = true;
    } else {
      d.bid.active = true;
      d.bid.price = static_cast<Price>(std::clamp(want_bid, static_cast<double>(top.bid), static_cast<double>(top.ask - 1)));
    }
  }
  if (may_sell) {
    if (want_ask > static_cast<double>(top.ask) + p.pull_tolerance_ticks + kEps) {
      d.ask_pulled_by_signal = true;
    } else {
      d.ask.active = true;
      d.ask.price = static_cast<Price>(std::clamp(want_ask, static_cast<double>(top.bid + 1), static_cast<double>(top.ask)));
    }
  }
  return d;
}

struct StrategyCounters {
  std::uint64_t orders_sent = 0;
  std::uint64_t cancels_sent = 0;
  std::uint64_t updates = 0;
  std::uint64_t bid_pulled_by_signal = 0;
  std::uint64_t ask_pulled_by_signal = 0;
};

// Keeps at most one resting order per side in line with decide_quotes().
class Strategy {
 public:
  explicit Strategy(StrategyParams p) : p_(p) {}

  void on_update(Ns now, const TopQuote& top, double signal_ticks, std::int64_t position_lots, bool may_buy,
                 bool may_sell, SimExchange& sim) {
    ++c_.updates;
    const QuoteDecision d = decide_quotes(top, signal_ticks, position_lots, may_buy, may_sell, p_);
    c_.bid_pulled_by_signal += d.bid_pulled_by_signal;
    c_.ask_pulled_by_signal += d.ask_pulled_by_signal;
    manage(now, Side::Buy, d.bid, bid_, sim);
    manage(now, Side::Sell, d.ask, ask_, sim);
  }

  // Take every quote off (stale data, kill switch). Not throttled.
  void pull_all(Ns now, SimExchange& sim) {
    manage(now, Side::Buy, SideQuote{}, bid_, sim);
    manage(now, Side::Sell, SideQuote{}, ask_, sim);
  }

  const StrategyCounters& counters() const { return c_; }
  const StrategyParams& params() const { return p_; }
  bool has_bid() const { return bid_.has; }
  bool has_ask() const { return ask_.has; }
  Price bid_price() const { return bid_.price; }
  Price ask_price() const { return ask_.price; }
  OrderId bid_id() const { return bid_.id; }
  OrderId ask_id() const { return ask_.id; }

 private:
  struct SideState {
    OrderId id = 0;
    Price price = 0;
    bool has = false;
    Ns last_send = 0;
    bool ever_sent = false;
  };

  void manage(Ns now, Side side, const SideQuote& want, SideState& st, SimExchange& sim) {
    if (st.has && !sim.is_open(st.id)) st.has = false;  // filled, rejected or cancelled meanwhile
    if (!want.active) {
      if (st.has) {
        sim.cancel(now, st.id);
        ++c_.cancels_sent;
        st.has = false;
      }
      return;
    }
    if (st.has && st.price == want.price) return;
    const bool throttled = st.ever_sent && now < st.last_send + p_.requote_interval_ns;
    if (throttled) return;
    if (st.has) {
      sim.cancel(now, st.id);
      ++c_.cancels_sent;
    }
    st.id = sim.submit(now, side, want.price, p_.order_qty);
    st.price = want.price;
    st.has = true;
    st.last_send = now;
    st.ever_sent = true;
    ++c_.orders_sent;
  }

  StrategyParams p_;
  StrategyCounters c_;
  SideState bid_, ask_;
};

}  // namespace lobstar::mm
