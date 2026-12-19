#pragma once
// The baseline the lock-free queue is compared against: the same bounded ring, same interface,
// protected by a std::mutex. It exists only for the benchmark and the tests.

#include <bit>
#include <cstddef>
#include <memory>
#include <mutex>
#include <type_traits>

namespace lobstar {

template <typename T>
class MutexQueue {
  static_assert(std::is_trivially_copyable_v<T>);

 public:
  explicit MutexQueue(std::size_t capacity)
      : capacity_(std::bit_ceil(capacity < 2 ? std::size_t{2} : capacity)),
        mask_(capacity_ - 1),
        slots_(std::make_unique<T[]>(capacity_)) {}

  std::size_t capacity() const noexcept { return capacity_; }

  bool try_push(const T& v) {
    std::lock_guard<std::mutex> lock(m_);
    if (tail_ - head_ == capacity_) return false;
    slots_[tail_ & mask_] = v;
    ++tail_;
    return true;
  }

  bool try_pop(T& out) {
    std::lock_guard<std::mutex> lock(m_);
    if (head_ == tail_) return false;
    out = slots_[head_ & mask_];
    ++head_;
    return true;
  }

 private:
  const std::size_t capacity_;
  const std::size_t mask_;
  std::unique_ptr<T[]> slots_;
  std::mutex m_;
  std::size_t head_ = 0, tail_ = 0;
};

}  // namespace lobstar
