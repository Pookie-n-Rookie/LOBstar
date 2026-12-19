#pragma once
// Deterministic synthetic event streams, so tests and benchmarks never depend on the
// network. The same seed always gives the same file.
//
//   generate_l3: order-level flow (Add, Cancel, Modify, Market). Cancels and modifies
//                always target orders that are really resting.
//   generate_l2: level-2 flow (LevelSet), like a public exchange depth feed, plus
//                occasional Trade records. The feed never shows a crossed book.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "lobstar/events.hpp"

namespace lobstar {

struct GeneratedStream {
  FileHeader header;
  std::vector<Event> events;
};

GeneratedStream generate_l3(std::size_t n, std::uint64_t seed);
GeneratedStream generate_l2(std::size_t n, std::uint64_t seed);

}  // namespace lobstar
