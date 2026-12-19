// Differential fuzzer: feed the same random operations to the fast book and to the
// simple reference book, and require identical results after every single operation.
//
//   fuzz_book [seed] [num_ops]
//
// On a mismatch it prints the seed and operation number, so the failure can be replayed.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "lobstar/order_book.hpp"
#include "reference_book.hpp"

using namespace lobstar;
using lobstar::test::ReferenceBook;

namespace {

const char* status_name(Status s) {
  switch (s) {
    case Status::Ok: return "Ok";
    case Status::ZeroQty: return "ZeroQty";
    case Status::InvalidId: return "InvalidId";
    case Status::DuplicateId: return "DuplicateId";
    case Status::PriceOutOfRange: return "PriceOutOfRange";
    case Status::PoolFull: return "PoolFull";
    case Status::NotFound: return "NotFound";
  }
  return "?";
}

[[noreturn]] void die(std::uint64_t seed, std::uint64_t op, const std::string& what, const std::string& desc) {
  std::printf("MISMATCH  seed=%llu  op=%llu\n  operation: %s\n  %s\n", static_cast<unsigned long long>(seed),
              static_cast<unsigned long long>(op), desc.c_str(), what.c_str());
  std::exit(1);
}

}  // namespace

int main(int argc, char** argv) {
  const std::uint64_t seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1;
  const std::uint64_t num_ops = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 200000;

  const BookConfig cfg{1000, 512, 600};  // prices 1000..1511, up to 600 resting orders
  OrderBook fast(cfg);
  ReferenceBook ref(cfg);

  std::mt19937_64 rng(seed);
  auto rnd = [&](std::uint64_t n) { return rng() % n; };

  std::vector<OrderId> issued;  // every id ever used, so cancels and modifies hit live, dead and unknown ids
  OrderId next_id = 1;
  Price mid = 1256;

  std::uint64_t n_trades = 0, n_limit = 0, n_cancel = 0, n_modify = 0, n_market = 0, n_reject = 0;

  for (std::uint64_t op = 0; op < num_ops; ++op) {
    mid += static_cast<Price>(rnd(3)) - 1;
    mid = std::clamp<Price>(mid, 1100, 1400);

    fast.clear_trades();
    ref.clear_trades();
    char desc[160];
    Status sf{}, sr{};

    const std::uint64_t r = rnd(100);
    if (r < 50) {
      // Limit order. Buys lean below the mid and sells above it, so some cross.
      OrderId id = next_id;
      if (!issued.empty() && rnd(100) < 3) id = issued[rnd(issued.size())];  // occasional duplicate id
      const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
      Price price = side == Side::Buy ? mid + static_cast<Price>(rnd(19)) - 15 : mid + static_cast<Price>(rnd(19)) - 3;
      if (rnd(200) == 0) price = static_cast<Price>(900 + rnd(800));  // sometimes out of the window
      const Qty qty = static_cast<Qty>(rnd(60));                       // includes 0
      std::snprintf(desc, sizeof desc, "add_limit id=%llu %s price=%d qty=%u", static_cast<unsigned long long>(id),
                    side == Side::Buy ? "BUY" : "SELL", price, qty);
      sf = fast.add_limit(id, side, price, qty);
      sr = ref.add_limit(id, side, price, qty);
      if (sf == Status::Ok) issued.push_back(id), ++next_id;
      else ++n_reject;
      ++n_limit;
    } else if (r < 70) {
      const OrderId id = issued.empty() ? 12345 : issued[rnd(issued.size())];
      std::snprintf(desc, sizeof desc, "cancel id=%llu", static_cast<unsigned long long>(id));
      sf = fast.cancel(id);
      sr = ref.cancel(id);
      ++n_cancel;
    } else if (r < 85) {
      const OrderId id = issued.empty() ? 12345 : issued[rnd(issued.size())];
      Price cur_price = mid;
      Qty cur_qty = 0;
      const bool live = ref.lookup(id, &cur_price, &cur_qty);
      Price new_price = cur_price;
      Qty new_qty = static_cast<Qty>(rnd(70));
      const std::uint64_t k = rnd(10);
      if (live && k < 4) new_qty = static_cast<Qty>(rnd(cur_qty + 1));  // reduce at same price
      else if (k >= 6) new_price = mid + static_cast<Price>(rnd(21)) - 10;  // move price
      std::snprintf(desc, sizeof desc, "modify id=%llu qty=%u price=%d", static_cast<unsigned long long>(id), new_qty,
                    new_price);
      sf = fast.modify(id, new_qty, new_price);
      sr = ref.modify(id, new_qty, new_price);
      ++n_modify;
    } else {
      const OrderId id = next_id++;
      const Side side = rnd(2) == 0 ? Side::Buy : Side::Sell;
      const Qty qty = static_cast<Qty>(rnd(120));
      std::snprintf(desc, sizeof desc, "add_market id=%llu %s qty=%u", static_cast<unsigned long long>(id),
                    side == Side::Buy ? "BUY" : "SELL", qty);
      sf = fast.add_market(id, side, qty);
      sr = ref.add_market(id, side, qty);
      ++n_market;
    }

    if (sf != sr) {
      die(seed, op, std::string("status differs: fast=") + status_name(sf) + " reference=" + status_name(sr), desc);
    }
    if (!(fast.trades() == ref.trades())) {
      die(seed, op, "trades differ: fast=" + std::to_string(fast.trades().size()) + " reference=" + std::to_string(ref.trades().size()), desc);
    }
    if (fast.best_bid() != ref.best_bid()) die(seed, op, "best bid differs", desc);
    if (fast.best_ask() != ref.best_ask()) die(seed, op, "best ask differs", desc);
    if (fast.order_count() != ref.order_count()) die(seed, op, "order count differs", desc);
    n_trades += fast.trades().size();

    if (op % 997 == 0) {
      std::string why;
      if (!fast.validate(&why)) die(seed, op, "internal invariant broken: " + why, desc);
      if (!(fast.dump() == ref.dump())) die(seed, op, "full book state differs", desc);
    }
  }

  std::string why;
  if (!fast.validate(&why)) die(seed, num_ops, "internal invariant broken at end: " + why, "(end)");
  if (!(fast.dump() == ref.dump())) die(seed, num_ops, "full book state differs at end", "(end)");

  std::printf("OK  seed=%llu  ops=%llu  (limit %llu, cancel %llu, modify %llu, market %llu, rejected adds %llu)  trades=%llu  resting=%zu\n",
              static_cast<unsigned long long>(seed), static_cast<unsigned long long>(num_ops),
              static_cast<unsigned long long>(n_limit), static_cast<unsigned long long>(n_cancel),
              static_cast<unsigned long long>(n_modify), static_cast<unsigned long long>(n_market),
              static_cast<unsigned long long>(n_reject), static_cast<unsigned long long>(n_trades), fast.order_count());
  return 0;
}
