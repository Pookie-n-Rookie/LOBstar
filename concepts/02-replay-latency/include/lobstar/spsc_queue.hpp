#pragma once
// A bounded single-producer single-consumer (SPSC) ring buffer.
//
// Exactly ONE thread may call try_push and exactly ONE thread may call try_pop. With that promise
// each index has a single writer, so no locks and no compare-and-swap are needed, only ordering.
//
//   producer:  write the slot   ->  tail.store(release)      "the slot is ready"
//   consumer:  tail.load(acquire) -> read the slot -> head.store(release)    "the slot is free again"
//
// Why these orderings are enough:
//   * release on tail + acquire on tail: everything the producer wrote to the slot BEFORE the release store
//     is visible to a consumer that sees the new tail. Without it the consumer could read a half-written slot.
//   * release on head + acquire on head: the producer only reuses a slot after the consumer has finished
//     reading it. Without it the producer could overwrite data that is still being read.
//   * Each thread reads ITS OWN index with relaxed: nobody else writes it.
//
// Performance details:
//   * head and tail live on separate 64-byte cache lines (false sharing would make every push invalidate
//     the consumer's line).
//   * Each side keeps a cached copy of the other side's index and only re-reads the shared atomic when the
//     cached value says full (producer) or empty (consumer). In steady state this removes most cross-core
//     cache-line traffic.
//   * Capacity is a power of two, so wrap-around is `i & mask`.
//   * Indices count up forever (size_t) and are masked on use, so "full" is tail - head == capacity and
//     "empty" is tail == head, with no wasted slot.
//
// T must be trivially copyable: slots are copied, never constructed in place.

#include <atomic>
#include <bit>
#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>

namespace lobstar {

inline constexpr std::size_t kCacheLine = 64;

template <typename T>
class SpscQueue {
  static_assert(std::is_trivially_copyable_v<T>, "slots are copied, never constructed in place");

 public:
  // capacity is rounded up to a power of two (minimum 2).
  explicit SpscQueue(std::size_t capacity)
      : capacity_(std::bit_ceil(capacity < 2 ? std::size_t{2} : capacity)),
        mask_(capacity_ - 1),
        slots_(std::make_unique<T[]>(capacity_)) {}

  SpscQueue(const SpscQueue&) = delete;
  SpscQueue& operator=(const SpscQueue&) = delete;

  std::size_t capacity() const noexcept { return capacity_; }

  // Producer thread only. Returns false if the queue is full (the caller decides: retry, or drop).
  bool try_push(const T& v) noexcept {
    const std::size_t t = tail_.load(std::memory_order_relaxed);   // our own index
    if (t - head_cache_ == capacity_) {                            // looks full: refresh from the consumer
      head_cache_ = head_.load(std::memory_order_acquire);
      if (t - head_cache_ == capacity_) return false;
    }
    slots_[t & mask_] = v;
    tail_.store(t + 1, std::memory_order_release);                 // publish the slot
    return true;
  }

  // Consumer thread only. Returns false if the queue is empty.
  bool try_pop(T& out) noexcept {
    const std::size_t h = head_.load(std::memory_order_relaxed);   // our own index
    if (h == tail_cache_) {                                        // looks empty: refresh from the producer
      tail_cache_ = tail_.load(std::memory_order_acquire);
      if (h == tail_cache_) return false;
    }
    out = slots_[h & mask_];
    head_.store(h + 1, std::memory_order_release);                 // free the slot
    return true;
  }

  // Approximate (the other side may be moving); fine for statistics, not for control flow.
  std::size_t size_approx() const noexcept {
    return tail_.load(std::memory_order_acquire) - head_.load(std::memory_order_acquire);
  }

 private:
  const std::size_t capacity_;
  const std::size_t mask_;
  std::unique_ptr<T[]> slots_;

  // Consumer-owned line: head_ (written by the consumer) and tail_cache_ (the consumer's copy of tail).
  alignas(kCacheLine) std::atomic<std::size_t> head_{0};
  std::size_t tail_cache_ = 0;

  // Producer-owned line: tail_ (written by the producer) and head_cache_ (the producer's copy of head).
  alignas(kCacheLine) std::atomic<std::size_t> tail_{0};
  std::size_t head_cache_ = 0;
};

}  // namespace lobstar
