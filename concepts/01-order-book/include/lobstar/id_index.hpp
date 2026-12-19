#pragma once
// Maps an order id to its pool slot in O(1): an open-addressing hash table with
// linear probing and backward-shift deletion (no tombstones, so lookups never degrade).
// Capacity is at least twice the maximum number of orders, so the load stays at or below 50%.

#include <bit>
#include <cstdint>
#include <vector>

#include "lobstar/types.hpp"

namespace lobstar {

class IdIndex {
 public:
  explicit IdIndex(std::uint32_t max_entries) {
    std::uint32_t cap = 16;
    while (cap < max_entries * 2U) cap <<= 1;
    mask_ = cap - 1;
    shift_ = 64U - static_cast<unsigned>(std::countr_zero(cap));
    entries_.assign(cap, Entry{kInvalidOrderId, kNil});
  }

  // Returns the slot, or kNil if the id is absent.
  std::uint32_t find(OrderId key) const noexcept {
    std::uint32_t i = home(key);
    while (entries_[i].key != kInvalidOrderId) {
      if (entries_[i].key == key) return entries_[i].slot;
      i = (i + 1) & mask_;
    }
    return kNil;
  }

  // The key must not already be present.
  void insert(OrderId key, std::uint32_t slot) noexcept {
    std::uint32_t i = home(key);
    while (entries_[i].key != kInvalidOrderId) i = (i + 1) & mask_;
    entries_[i] = Entry{key, slot};
    ++size_;
  }

  void erase(OrderId key) noexcept {
    std::uint32_t i = home(key);
    while (entries_[i].key != key) {
      if (entries_[i].key == kInvalidOrderId) return;  // not present
      i = (i + 1) & mask_;
    }
    // Backward shift: pull later entries of the same probe run into the hole,
    // unless they are already as close to their home slot as they can be.
    std::uint32_t j = i;
    for (;;) {
      j = (j + 1) & mask_;
      if (entries_[j].key == kInvalidOrderId) break;
      const std::uint32_t k = home(entries_[j].key);
      const bool k_in_gap = (i <= j) ? (i < k && k <= j) : (i < k || k <= j);
      if (k_in_gap) continue;
      entries_[i] = entries_[j];
      i = j;
    }
    entries_[i].key = kInvalidOrderId;
    --size_;
  }

  std::uint32_t size() const noexcept { return size_; }

 private:
  struct Entry {
    OrderId key;
    std::uint32_t slot;
  };

  // Fibonacci hashing: multiply by 2^64 / golden ratio and keep the top bits.
  std::uint32_t home(OrderId key) const noexcept {
    return static_cast<std::uint32_t>((key * 0x9E3779B97F4A7C15ULL) >> shift_);
  }

  std::vector<Entry> entries_;
  std::uint32_t mask_{0};
  unsigned shift_{0};
  std::uint32_t size_{0};
};

}  // namespace lobstar
