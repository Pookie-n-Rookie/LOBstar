#pragma once
// Cycle-accurate timing for x86-64.
//
// cycles() reads the CPU's timestamp counter (TSC). The two lfence instructions stop the
// CPU from reordering the read with the work being timed, so the number means
// "this instruction stream finished before this read".
//
// The TSC ticks at a fixed rate on modern CPUs ("invariant TSC"), so cycle differences
// convert to nanoseconds with a calibrated ratio.

#include <cstddef>
#include <cstdint>
#include <string>

#if !defined(__x86_64__)
#error "lobstar timing uses the x86-64 timestamp counter"
#endif
#include <x86intrin.h>

namespace lobstar::timing {

inline std::uint64_t cycles() noexcept {
  _mm_lfence();
  const std::uint64_t t = __rdtsc();
  _mm_lfence();
  return t;
}

// Saturating subtraction: a - b, but never below zero.
inline std::uint64_t sub_sat(std::uint64_t a, std::uint64_t b) noexcept { return a > b ? a - b : 0; }

// Measures TSC cycles per nanosecond against the OS clock. Takes `seconds` of wall time.
double calibrate_cycles_per_ns(double seconds = 0.25);

// Median cost, in cycles, of one back-to-back pair of cycles() calls. Every stage delta
// includes one such read, so this is the number to subtract.
std::uint64_t overhead_cycles(std::size_t samples = 200000);

// True if the OS reports a constant-rate, non-stopping TSC (Linux: /proc/cpuinfo flags).
bool tsc_invariant();

std::string cpu_model();

// Pins the calling thread to one CPU core. Returns false if the OS refuses.
bool pin_to_cpu(int cpu);

}  // namespace lobstar::timing
