#pragma once
// A fixed-capacity pool of orders. All memory is allocated once at construction;
// alloc() and release() are O(1) and never touch the heap.

#include <cstdint>
#include <vector>

#include "lobstar/types.hpp"

namespace lobstar {

// 32 bytes: two orders share one 64-byte cache line.
struct Order {
  OrderId id;
  Qty qty;
  Price price;
  std::uint32_t prev;  // neighbour in the same price level (or kNil)
  std::uint32_t next;  // neighbour in the same price level (or the free list)
  Side side;
};
static_assert(sizeof(Order) == 32, "Order should stay 32 bytes");

class OrderPool {
 public:
  explicit OrderPool(std::uint32_t capacity) : orders_(capacity) {
    for (std::uint32_t i = 0; i < capacity; ++i) {
      orders_[i].next = (i + 1 < capacity) ? i + 1 : kNil;
    }
    free_head_ = capacity > 0 ? 0 : kNil;
  }

  // Returns a slot index, or kNil if the pool is full.
  std::uint32_t alloc() noexcept {
    const std::uint32_t slot = free_head_;
    if (slot == kNil) return kNil;
    free_head_ = orders_[slot].next;
    ++used_;
    return slot;
  }

  void release(std::uint32_t slot) noexcept {
    orders_[slot].next = free_head_;
    free_head_ = slot;
    --used_;
  }

  Order& operator[](std::uint32_t slot) noexcept { return orders_[slot]; }
  const Order& operator[](std::uint32_t slot) const noexcept { return orders_[slot]; }

  std::uint32_t used() const noexcept { return used_; }
  std::uint32_t capacity() const noexcept { return static_cast<std::uint32_t>(orders_.size()); }

  // Walks the free list. For tests only.
  std::uint32_t free_list_length() const noexcept {
    std::uint32_t n = 0;
    for (std::uint32_t s = free_head_; s != kNil && n <= capacity(); s = orders_[s].next) ++n;
    return n;
  }

 private:
  std::vector<Order> orders_;
  std::uint32_t free_head_{kNil};
  std::uint32_t used_{0};
};

}  // namespace lobstar
