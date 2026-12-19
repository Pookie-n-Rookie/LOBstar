#include "lobstar/timing.hpp"

#include <pthread.h>
#include <sched.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <vector>

namespace lobstar::timing {

double calibrate_cycles_per_ns(double seconds) {
  using clock = std::chrono::steady_clock;
  const auto t0 = clock::now();
  const std::uint64_t c0 = cycles();
  while (std::chrono::duration<double>(clock::now() - t0).count() < seconds) {
  }
  const std::uint64_t c1 = cycles();
  const double ns = std::chrono::duration<double, std::nano>(clock::now() - t0).count();
  return static_cast<double>(c1 - c0) / ns;
}

std::uint64_t overhead_cycles(std::size_t samples) {
  std::vector<std::uint64_t> d(samples);
  for (auto& v : d) {
    const std::uint64_t a = cycles();
    const std::uint64_t b = cycles();
    v = b - a;
  }
  std::sort(d.begin(), d.end());
  return d[d.size() / 2];
}

bool tsc_invariant() {
  std::ifstream f("/proc/cpuinfo");
  std::string line;
  while (std::getline(f, line)) {
    if (line.rfind("flags", 0) == 0) {
      return line.find(" constant_tsc") != std::string::npos && line.find(" nonstop_tsc") != std::string::npos;
    }
  }
  return false;
}

std::string cpu_model() {
  std::ifstream f("/proc/cpuinfo");
  std::string line;
  while (std::getline(f, line)) {
    if (line.rfind("model name", 0) == 0) {
      const auto p = line.find(':');
      if (p != std::string::npos) return line.substr(p + 2);
    }
  }
  return "unknown";
}

bool pin_to_cpu(int cpu) {
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu, &set);
  return pthread_setaffinity_np(pthread_self(), sizeof set, &set) == 0;
}

}  // namespace lobstar::timing
