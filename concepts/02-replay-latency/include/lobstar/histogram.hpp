#pragma once
// A log-linear histogram for latency values (in cycles or nanoseconds).
//
// Values 0..255 each get their own bucket (exact). Above that, every power-of-two range
// is split into 128 equal sub-buckets, so the error stays below 1/128 (about 0.8%) at
// any magnitude, and the whole histogram is a fixed 7424 counters (58 KB) whatever
// range of values it sees. Recording is a few instructions with no allocation.
//
//   value:      0..255      256..511     512..1023    1024..2047   ...
//   bucket width:  1           2            4             8
//
// This is the same idea as HdrHistogram. We keep our own so the learning is visible.

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lobstar {

class Histogram {
 public:
  static constexpr unsigned kSubBits = 7;
  static constexpr std::uint64_t kSub = std::uint64_t{1} << kSubBits;  // 128
  static constexpr std::size_t kBuckets = (64 - kSubBits + 1) * kSub;  // 7424

  Histogram() : counts_(kBuckets, 0) {}

  void record(std::uint64_t v) noexcept {
    ++counts_[index_of(v)];
    ++total_;
    sum_ += static_cast<double>(v);
    if (v < min_) min_ = v;
    if (v > max_) max_ = v;
  }

  void merge(const Histogram& o) noexcept {
    for (std::size_t i = 0; i < kBuckets; ++i) counts_[i] += o.counts_[i];
    total_ += o.total_;
    sum_ += o.sum_;
    min_ = std::min(min_, o.min_);
    max_ = std::max(max_, o.max_);
  }

  std::uint64_t count() const noexcept { return total_; }
  std::uint64_t min() const noexcept { return total_ == 0 ? 0 : min_; }
  std::uint64_t max() const noexcept { return max_; }
  double mean() const noexcept { return total_ == 0 ? 0.0 : sum_ / static_cast<double>(total_); }

  // p in [0, 100]. Returns the highest value that falls in the same bucket as the
  // requested rank, capped at the true maximum. So p100 is exact, and other percentiles
  // are never under-reported (by at most 0.8%).
  std::uint64_t percentile(double p) const noexcept {
    if (total_ == 0) return 0;
    if (p <= 0.0) return min_;
    if (p >= 100.0) return max_;
    auto rank = static_cast<std::uint64_t>(p / 100.0 * static_cast<double>(total_));
    if (static_cast<double>(rank) < p / 100.0 * static_cast<double>(total_)) ++rank;  // ceil
    if (rank < 1) rank = 1;
    std::uint64_t seen = 0;
    for (std::size_t i = 0; i < kBuckets; ++i) {
      seen += counts_[i];
      if (seen >= rank) return std::min(highest_equivalent(i), max_);
    }
    return max_;
  }

  // ---- bucket arithmetic (public so the tests can check it) ----

  static std::size_t index_of(std::uint64_t v) noexcept {
    if (v < 2 * kSub) return static_cast<std::size_t>(v);
    const unsigned msb = 63U - static_cast<unsigned>(std::countl_zero(v));
    const unsigned shift = msb - kSubBits;
    return static_cast<std::size_t>((shift + 1) * kSub + ((v >> shift) - kSub));
  }

  static std::uint64_t lowest_equivalent(std::size_t idx) noexcept {
    if (idx < 2 * kSub) return idx;
    const unsigned shift = static_cast<unsigned>(idx / kSub) - 1;
    return ((idx % kSub) + kSub) << shift;
  }

  static std::uint64_t highest_equivalent(std::size_t idx) noexcept {
    if (idx < 2 * kSub) return idx;
    const unsigned shift = static_cast<unsigned>(idx / kSub) - 1;
    return lowest_equivalent(idx) + (std::uint64_t{1} << shift) - 1;
  }

 private:
  std::vector<std::uint64_t> counts_;
  std::uint64_t total_{0};
  double sum_{0.0};
  std::uint64_t min_{~std::uint64_t{0}};
  std::uint64_t max_{0};
};

}  // namespace lobstar
