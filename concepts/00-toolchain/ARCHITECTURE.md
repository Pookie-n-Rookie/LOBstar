# 00 Toolchain: Architecture

[← System overview](../../docs/ARCHITECTURE.md)

**Job:** prove the build setup works and define the shared compile settings every other
folder uses.

**In plain words:** a one-time setup of the compiler and its settings, so that every later measurement in the project is made the same way and can be compared.

```mermaid
flowchart LR
    SRC[main.cpp] --> CMP[Compiler<br/>GCC 13 or Clang 18]
    OPT[lobstar_options<br/>warnings, -O3, -march=native,<br/>optional sanitizers] --> CMP
    CMP --> BIN[toolchain_check]
    BIN --> CT[ctest passes]
```

- `lobstar_options` is an interface target in the top-level `CMakeLists.txt`. Every
  concept links to it, so flags are defined once.
- Switches: `LOBSTAR_NATIVE`, `LOBSTAR_SANITIZE` (ASan + UBSan), `LOBSTAR_TSAN`.
- The program prints compiler, C++ standard, build mode, and core count, so benchmark
  results can state exactly what they ran on.
