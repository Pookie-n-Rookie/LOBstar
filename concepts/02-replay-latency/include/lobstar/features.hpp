#pragma once
// The "decision input" computed after every book change: the best bid and ask with their
// sizes, and three numbers derived from them. Later concepts build signals on these.
//
//   mid         = (bid + ask) / 2
//   imbalance   = (bid_qty - ask_qty) / (bid_qty + ask_qty)       in [-1, +1]
//   microprice  = (bid * ask_qty + ask * bid_qty) / (bid_qty + ask_qty)
//
// Microprice leans toward the side with LESS size: if few shares are offered, the next
// trade is more likely to eat them and push the price up, so fair value sits nearer the ask.

#include <cstdint>

#include "lobstar/order_book.hpp"

namespace lobstar {

struct TopOfBook {
  bool has_bid;
  bool has_ask;
  Price bid;
  Price ask;
  std::uint64_t bid_qty;
  std::uint64_t ask_qty;
};

inline TopOfBook read_top(const OrderBook& b) noexcept {
  TopOfBook t{false, false, 0, 0, 0, 0};
  if (const auto bid = b.best_bid()) {
    t.has_bid = true;
    t.bid = *bid;
    t.bid_qty = b.qty_at(Side::Buy, *bid);
  }
  if (const auto ask = b.best_ask()) {
    t.has_ask = true;
    t.ask = *ask;
    t.ask_qty = b.qty_at(Side::Sell, *ask);
  }
  return t;
}

struct Features {
  double mid;
  double imbalance;
  double microprice;
};

inline Features compute_features(const TopOfBook& t) noexcept {
  Features f{0.0, 0.0, 0.0};
  if (!t.has_bid || !t.has_ask) return f;
  const double bp = static_cast<double>(t.bid);
  const double ap = static_cast<double>(t.ask);
  const double bq = static_cast<double>(t.bid_qty);
  const double aq = static_cast<double>(t.ask_qty);
  f.mid = 0.5 * (bp + ap);
  const double total = bq + aq;
  if (total > 0.0) {
    f.imbalance = (bq - aq) / total;
    f.microprice = (bp * aq + ap * bq) / total;
  } else {
    f.microprice = f.mid;
  }
  return f;
}

}  // namespace lobstar
