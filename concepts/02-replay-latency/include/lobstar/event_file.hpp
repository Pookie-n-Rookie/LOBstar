#pragma once
// Reading and writing event files (see events.hpp for the format).
//
// EventFile maps the whole file into memory read-only. Pages are pre-loaded
// (MAP_POPULATE) so that page faults do not show up as latency spikes in the middle of a
// replay. Linux/POSIX only, which matches our WSL2 build environment.

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "lobstar/events.hpp"

namespace lobstar {

class EventFile {
 public:
  // Opens and validates a file. On failure returns nullopt and fills *err (if given):
  // missing file, too small, wrong magic, wrong version, wrong record size, or a size
  // that does not equal header + count * record (a truncated or padded file).
  static std::optional<EventFile> open(const std::string& path, std::string* err = nullptr);

  // Internal: takes ownership of an existing mapping. Use open().
  EventFile(void* base, std::size_t size) noexcept : base_(base), size_(size) {}
  EventFile(const EventFile&) = delete;
  EventFile& operator=(const EventFile&) = delete;
  EventFile(EventFile&& o) noexcept : base_(o.base_), size_(o.size_) {
    o.base_ = nullptr;
    o.size_ = 0;
  }
  EventFile& operator=(EventFile&& o) noexcept;
  ~EventFile();

  const FileHeader& header() const noexcept { return *static_cast<const FileHeader*>(base_); }

  std::span<const Event> events() const noexcept {
    const auto* first = reinterpret_cast<const Event*>(static_cast<const char*>(base_) + sizeof(FileHeader));
    return {first, static_cast<std::size_t>(header().event_count)};
  }

  // True if timestamps never go backwards. Replay assumes this.
  bool timestamps_sorted() const noexcept;

 private:
  void* base_;
  std::size_t size_;
};

// Writes header + events. The magic, version, record size and event count are filled in
// here; the caller supplies min_price, num_levels, max_orders, tick_size, qty_unit.
bool write_event_file(const std::string& path, FileHeader header, const std::vector<Event>& events,
                      std::string* err = nullptr);

}  // namespace lobstar
