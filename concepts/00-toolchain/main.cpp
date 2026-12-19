// Smoke test: proves the toolchain builds C++20 and shows what we are compiling with.
#include <cstdio>
#include <thread>

int main() {
#if defined(__clang__)
  std::printf("compiler : clang %d.%d.%d\n", __clang_major__, __clang_minor__, __clang_patchlevel__);
#elif defined(__GNUC__)
  std::printf("compiler : gcc %d.%d.%d\n", __GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__);
#endif
  std::printf("C++ std  : %ld\n", __cplusplus);
#ifdef NDEBUG
  std::printf("build    : optimized (NDEBUG)\n");
#else
  std::printf("build    : debug/assertions on\n");
#endif
  std::printf("cores    : %u\n", std::thread::hardware_concurrency());
  return 0;
}
