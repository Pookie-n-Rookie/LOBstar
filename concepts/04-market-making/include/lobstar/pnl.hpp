#pragma once
// Profit and loss, split into where it came from, and markouts.
//
//   equity = spread captured + inventory PnL - fees
//
//   spread captured  at each fill:  side * (mid at fill - fill price) * quantity
//                    (a buy below the mid, or a sell above it, earns the gap)
//   inventory PnL    between fills:  position * (change in mid)
//                    (what holding a position through price moves earned or lost)
//   fees             price * quantity * fee rate (a negative rate is a rebate)
//
// This is an exact identity, not an approximation: cash + position * mid - fees always equals
// the sum of the three parts. The tests check it on random sequences.
//
// Markout = side * (mid some time AFTER the fill - fill price), averaged over fills. It measures
// adverse selection: persistently negative values mean we tend to get filled just before the
// price moves against us.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "lobstar/exchange_sim.hpp"

namespace lobstar::mm {

struct PnlConfig {
  double tick_usd = 0.1;      // price of one tick in USD
  double lot_btc = 0.001;     // size of one lot in BTC
  double maker_fee_bps = 0.0;
  double taker_fee_bps = 0.0;  // only used by liquidation_cost
};

class PnlTracker {
 public:
  explicit PnlTracker(PnlConfig cfg = {}) : cfg_(cfg) {}

  // Mark to a new mid (in ticks). Adds the inventory PnL since the previous mark.
  void on_mid(double mid_ticks) {
    if (have_mid_) inventory_usd_ += position_btc() * (mid_ticks - last_mid_) * cfg_.tick_usd;
    last_mid_ = mid_ticks;
    have_mid_ = true;
    const double eq = equity_usd();
    peak_ = std::max(peak_, eq);
    max_drawdown_ = std::max(max_drawdown_, peak_ - eq);
  }

  // A fill of ours. Uses the mid currently marked.
  void on_fill(const Fill& f) {
    const double qty_btc = static_cast<double>(f.qty) * cfg_.lot_btc;
    const double price_usd = static_cast<double>(f.price) * cfg_.tick_usd;
    const double sign = f.side == Side::Buy ? 1.0 : -1.0;
    if (have_mid_) spread_usd_ += sign * (last_mid_ - static_cast<double>(f.price)) * cfg_.tick_usd * qty_btc;
    cash_usd_ -= sign * price_usd * qty_btc;
    fees_usd_ += price_usd * qty_btc * cfg_.maker_fee_bps / 1e4;
    position_lots_ += f.side == Side::Buy ? static_cast<std::int64_t>(f.qty) : -static_cast<std::int64_t>(f.qty);
    (f.side == Side::Buy ? bought_lots_ : sold_lots_) += f.qty;
    max_abs_position_ = std::max<std::int64_t>(max_abs_position_, std::llabs(position_lots_));
    ++fills_;
    const double eq = equity_usd();
    peak_ = std::max(peak_, eq);
    max_drawdown_ = std::max(max_drawdown_, peak_ - eq);
  }

  std::int64_t position_lots() const { return position_lots_; }
  double position_btc() const { return static_cast<double>(position_lots_) * cfg_.lot_btc; }
  double spread_usd() const { return spread_usd_; }
  double inventory_usd() const { return inventory_usd_; }
  double fees_usd() const { return fees_usd_; }
  double cash_usd() const { return cash_usd_; }
  double equity_usd() const { return spread_usd_ + inventory_usd_ - fees_usd_; }
  double max_drawdown_usd() const { return max_drawdown_; }
  std::int64_t max_abs_position_lots() const { return max_abs_position_; }
  std::uint64_t bought_lots() const { return bought_lots_; }
  std::uint64_t sold_lots() const { return sold_lots_; }
  std::uint64_t fills() const { return fills_; }
  double last_mid() const { return last_mid_; }

  // What it would cost to close the position now by crossing the spread (a taker order at the
  // touch), including the taker fee. Always >= 0 for a sensible book.
  double liquidation_cost_usd(Price best_bid, Price best_ask) const {
    if (position_lots_ == 0) return 0.0;
    const double qty = std::abs(position_btc());
    const double exit = position_lots_ > 0 ? static_cast<double>(best_bid) : static_cast<double>(best_ask);
    const double slip = (position_lots_ > 0 ? last_mid_ - exit : exit - last_mid_) * cfg_.tick_usd * qty;
    const double fee = exit * cfg_.tick_usd * qty * cfg_.taker_fee_bps / 1e4;
    return slip + fee;
  }

 private:
  PnlConfig cfg_;
  bool have_mid_ = false;
  double last_mid_ = 0.0;
  std::int64_t position_lots_ = 0;
  std::int64_t max_abs_position_ = 0;
  std::uint64_t bought_lots_ = 0, sold_lots_ = 0, fills_ = 0;
  double cash_usd_ = 0.0, spread_usd_ = 0.0, inventory_usd_ = 0.0, fees_usd_ = 0.0;
  double peak_ = 0.0, max_drawdown_ = 0.0;
};

class MarkoutTracker {
 public:
  explicit MarkoutTracker(std::vector<Ns> horizons_ns) : horizons_(std::move(horizons_ns)), next_(horizons_.size(), 0) {
    sum_.assign(horizons_.size(), {0.0, 0.0});
    count_.assign(horizons_.size(), {0, 0});
    sum_lots_.assign(horizons_.size(), 0.0);
    lots_.assign(horizons_.size(), 0);
  }

  void on_fill(const Fill& f) { fills_.push_back(f); }

  // Call BEFORE the mid changes at time ts, passing the mid still in force (in ticks): any fill
  // whose horizon has been reached by ts is measured against that mid.
  void advance(Ns ts, double mid_in_force) {
    for (std::size_t h = 0; h < horizons_.size(); ++h) {
      std::size_t& i = next_[h];
      while (i < fills_.size() && fills_[i].ts + horizons_[h] <= ts) {
        const Fill& f = fills_[i];
        const double sign = f.side == Side::Buy ? 1.0 : -1.0;
        const std::size_t s = f.side == Side::Buy ? 0 : 1;
        const double ticks = sign * (mid_in_force - static_cast<double>(f.price));
        sum_[h][s] += ticks;
        ++count_[h][s];
        sum_lots_[h] += ticks * static_cast<double>(f.qty);
        lots_[h] += f.qty;
        ++i;
      }
    }
  }

  std::size_t horizons() const { return horizons_.size(); }
  Ns horizon_ns(std::size_t h) const { return horizons_[h]; }
  std::uint64_t count(std::size_t h) const { return count_[h][0] + count_[h][1]; }
  std::uint64_t count_side(std::size_t h, Side s) const { return count_[h][s == Side::Buy ? 0 : 1]; }
  // Mean markout in ticks over all matured fills (NaN-free: 0 when none).
  double mean_ticks(std::size_t h) const {
    const auto n = count(h);
    return n ? (sum_[h][0] + sum_[h][1]) / static_cast<double>(n) : 0.0;
  }
  double mean_ticks_side(std::size_t h, Side s) const {
    const std::size_t i = s == Side::Buy ? 0 : 1;
    return count_[h][i] ? sum_[h][i] / static_cast<double>(count_[h][i]) : 0.0;
  }
  // Mean markout in ticks per LOT (each fill weighted by its size). This is the one that adds up to money:
  // sum of (markout ticks x lots) x tick value x lot size is the profit from marking every fill at +h.
  double mean_ticks_by_lot(std::size_t h) const {
    return lots_[h] ? sum_lots_[h] / static_cast<double>(lots_[h]) : 0.0;
  }
  std::uint64_t lots(std::size_t h) const { return lots_[h]; }
  std::uint64_t unmatured(std::size_t h) const { return fills_.size() - next_[h]; }

 private:
  std::vector<Ns> horizons_;
  std::vector<std::size_t> next_;
  std::vector<std::array<double, 2>> sum_;
  std::vector<std::array<std::uint64_t, 2>> count_;
  std::vector<double> sum_lots_;
  std::vector<std::uint64_t> lots_;
  std::vector<Fill> fills_;
};

}  // namespace lobstar::mm
