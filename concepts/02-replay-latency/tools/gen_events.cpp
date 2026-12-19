// gen_events: write a deterministic synthetic event file.
//
//   gen_events <out.lobev> <num_events> [seed] [l2]
//
// Without "l2" the file holds order-level events (Add, Cancel, Modify, Market).
// With "l2" it holds level-2 events (LevelSet) and a few Trade records.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "lobstar/event_file.hpp"
#include "lobstar/event_gen.hpp"

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <out.lobev> <num_events> [seed] [l2]\n", argv[0]);
    return 2;
  }
  const std::string path = argv[1];
  const std::size_t n = static_cast<std::size_t>(std::strtoull(argv[2], nullptr, 10));
  const std::uint64_t seed = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 1;
  const bool l2 = argc > 4 && std::strcmp(argv[4], "l2") == 0;

  const lobstar::GeneratedStream s = l2 ? lobstar::generate_l2(n, seed) : lobstar::generate_l3(n, seed);
  std::string err;
  if (!lobstar::write_event_file(path, s.header, s.events, &err)) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }
  std::printf("wrote %zu %s events to %s (seed %llu)\n", s.events.size(), l2 ? "level-2" : "order-level", path.c_str(),
              static_cast<unsigned long long>(seed));
  return 0;
}
