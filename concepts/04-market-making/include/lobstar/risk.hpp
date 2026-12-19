#pragma once
// Pre-trade risk checks. Three independent guards, each simple enough to read in one go:
//
//   position limit   no new buy at or above +max_position, no new sell at or below -max_position
//   loss limit       once equity falls to -max_loss the kill switch latches: no more quotes, ever
//   stale data       if no market data arrived for stale_after, quotes are not trustworthy: pull them
//
// The kill switch is a latch on purpose. After a loss limit trips, the run does not trade again.

#include <cstdint>

#include "lobstar/exchange_sim.hpp"

namespace lobstar::mm {

struct RiskParams {
  std::int64_t max_position_lots = 100;
  double max_loss_usd = 1e18;          // positive number: trips when equity <= -max_loss_usd
  Ns stale_after_ns = 2'000'000'000;   // 2 s without a quote update
};

class RiskManager {
 public:
  explicit RiskManager(RiskParams p = {}) : p_(p) {}

  void on_equity(double equity_usd) {
    if (equity_usd <= -p_.max_loss_usd) killed_ = true;
  }
  bool killed() const { return killed_; }

  bool stale(Ns now, Ns last_data_ts, bool have_data) const {
    return !have_data || now > last_data_ts + p_.stale_after_ns;
  }

  bool may_buy(std::int64_t position_lots) const { return !killed_ && position_lots < p_.max_position_lots; }
  bool may_sell(std::int64_t position_lots) const { return !killed_ && position_lots > -p_.max_position_lots; }

  const RiskParams& params() const { return p_; }

 private:
  RiskParams p_;
  bool killed_ = false;
};

}  // namespace lobstar::mm
