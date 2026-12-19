# Concept 00: The toolchain, from zero to the details

## 1. The plain-language version

Before building anything fast, you need to know exactly how your tools turn your code into a program. A toolchain
is the kitchen: the compiler is the oven, the flags are the temperature, and the sanitizers are the smoke alarms.
If the kitchen changes between runs, you cannot compare two meals. This concept sets the kitchen up once so every
other concept cooks the same way.

## 2. The words

| Word | Meaning |
|---|---|
| Compiler | Turns C++ source into machine code (here GCC 13 and Clang 18) |
| Flag | An option that changes how the compiler works, such as `-O3` |
| CMake / Ninja | CMake describes the build; Ninja runs it quickly |
| Sanitizer | A debugging mode that checks the running program for mistakes |
| ASan / UBSan | Catch bad memory use / undefined behaviour |
| TSan | Catches data races between threads |

## 3. What the flags do

- **`-O3`** asks the compiler to optimise hard. It makes the program faster and harder to step through.
- **`-march=native`** lets the compiler use every instruction this exact CPU supports. Faster, but the binary may not run
  on an older CPU, which is why benchmark results state the CPU.
- **Warnings** are turned up so the compiler points out suspicious code before it becomes a bug.
- **Sanitizers** are switched on in separate builds, not the fast one, because they slow the program down a lot.

## 4. Why define the flags once

An interface target called `lobstar_options` in the top-level `CMakeLists.txt` holds all of it. Every concept links to
it, so a latency number from concept 01 and one from concept 04 were produced with the same settings. The smoke test
program prints the compiler, the C++ standard, the build mode and the core count, so a result can always state what
it ran on.

## 5. Advanced notes

- Three switches: `LOBSTAR_NATIVE`, `LOBSTAR_SANITIZE` (ASan plus UBSan together) and `LOBSTAR_TSAN` (alone, because
  TSan cannot be combined with ASan).
- I build four ways to catch different mistakes: GCC release, GCC with ASan and UBSan, Clang release, and TSan.
- Timing numbers from a virtual machine have noisy tails, because the hypervisor can pause a thread. I report the
  median and high percentiles and say so, instead of quoting a best case.

## 6. Quiz

1. Why is a sanitizer build not used for benchmarks?
2. What is the cost of `-march=native`?
3. Why define the flags in one place?

Answers: (1) it slows the program, so the timings would be meaningless; (2) the binary may not run on other CPUs;
(3) so results from different concepts are comparable.

## 7. Code map

| File | Role |
|---|---|
| `main.cpp` | Prints compiler, standard, build mode and cores |
| `CMakeLists.txt` | Registers the smoke test |
| top-level `CMakeLists.txt` | Defines `lobstar_options` and the switches |
