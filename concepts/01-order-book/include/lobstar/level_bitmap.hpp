#pragma once
// A hierarchical bitmap: one bit per price level, set when the level holds orders.
//
//   level 0:  one bit per price level           (64 bits per word)
//   level 1:  one bit per word of level 0       (set if that word is non-zero)
//   level 2:  ... and so on until a single word
//
// Finding the lowest or highest set bit walks down the tree, one count-trailing-zeros
// (or leading-zeros) instruction per level: a few steps for hundreds of thousands of levels.

#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lobstar {

class LevelBitmap {
 public:
  static constexpr std::uint32_t kNone = ~std::uint32_t{0};

  explicit LevelBitmap(std::uint32_t nbits) {
    std::size_t words = (static_cast<std::size_t>(nbits) + 63) / 64;
    if (words == 0) words = 1;
    for (;;) {
      levels_.emplace_back(words, std::uint64_t{0});
      if (words == 1) break;
      words = (words + 63) / 64;
    }
  }

  void set(std::uint32_t i) noexcept {
    for (auto& lv : levels_) {
      std::uint64_t& w = lv[i >> 6];
      const bool was_empty = (w == 0);
      w |= std::uint64_t{1} << (i & 63);
      if (!was_empty) return;  // upper levels already know this word is non-empty
      i >>= 6;
    }
  }

  void clear(std::uint32_t i) noexcept {
    for (auto& lv : levels_) {
      std::uint64_t& w = lv[i >> 6];
      w &= ~(std::uint64_t{1} << (i & 63));
      if (w != 0) return;  // word still has other bits, so upper levels stay set
      i >>= 6;
    }
  }

  bool test(std::uint32_t i) const noexcept {
    return ((levels_[0][i >> 6] >> (i & 63)) & 1U) != 0;
  }

  bool empty() const noexcept { return levels_.back()[0] == 0; }

  // Lowest set bit, or kNone. Used for the best ask.
  std::uint32_t lowest() const noexcept {
    if (empty()) return kNone;
    std::uint32_t idx = 0;
    for (std::size_t l = levels_.size(); l-- > 0;) {
      const std::uint64_t w = levels_[l][idx];
      idx = idx * 64 + static_cast<std::uint32_t>(std::countr_zero(w));
    }
    return idx;
  }

  // Highest set bit, or kNone. Used for the best bid.
  std::uint32_t highest() const noexcept {
    if (empty()) return kNone;
    std::uint32_t idx = 0;
    for (std::size_t l = levels_.size(); l-- > 0;) {
      const std::uint64_t w = levels_[l][idx];
      idx = idx * 64 + static_cast<std::uint32_t>(63 - std::countl_zero(w));
    }
    return idx;
  }

 private:
  std::vector<std::vector<std::uint64_t>> levels_;  // levels_[0] is the bottom
};

}  // namespace lobstar
