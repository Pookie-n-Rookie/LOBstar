#pragma once
// Shared vocabulary for the order book: prices, quantities, ids, trades.

#include <cstdint>

namespace lobstar {

// Prices are integer multiples of the tick size ("ticks"), never floating point.
// Integers compare exactly and can be used directly as array indexes.
using Price = std::int32_t;
using Qty = std::uint32_t;
using OrderId = std::uint64_t;

enum class Side : std::uint8_t { Buy = 0, Sell = 1 };

constexpr Side opposite(Side s) noexcept { return s == Side::Buy ? Side::Sell : Side::Buy; }

// "No slot / no link". Used for list links, pool slots and failed lookups.
constexpr std::uint32_t kNil = ~std::uint32_t{0};

// Reserved id (marks an empty hash slot). Callers may not use it.
constexpr OrderId kInvalidOrderId = ~OrderId{0};

enum class Status : std::uint8_t {
  Ok,
  ZeroQty,
  InvalidId,
  DuplicateId,
  PriceOutOfRange,
  PoolFull,
  NotFound,
};

// One fill. The price is always the resting order's price.
struct Trade {
  OrderId resting_id;
  OrderId aggressor_id;
  Price price;
  Qty qty;
  Side aggressor_side;

  bool operator==(const Trade&) const = default;
};

// Version one uses a fixed price window [min_price, min_price + num_levels).
// Orders outside the window are rejected. Re-centring the window is later work.
struct BookConfig {
  Price min_price;
  std::uint32_t num_levels;
  std::uint32_t max_orders;
};

}  // namespace lobstar
