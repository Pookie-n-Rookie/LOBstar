cmake_minimum_required(VERSION 3.22)
project(lobstar LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(LOBSTAR_NATIVE "Tune for this CPU (-march=native)" ON)
option(LOBSTAR_SANITIZE "Build with ASan + UBSan" OFF)
option(LOBSTAR_TSAN "Build with ThreadSanitizer (exclusive with SANITIZE)" OFF)

add_library(lobstar_options INTERFACE)
target_compile_options(lobstar_options INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
if(LOBSTAR_NATIVE)
  target_compile_options(lobstar_options INTERFACE -march=native)
endif()
target_compile_options(lobstar_options INTERFACE
  $<$<CONFIG:Release>:-O3>
  $<$<CONFIG:Debug>:-O0 -g>)
if(LOBSTAR_SANITIZE)
  target_compile_options(lobstar_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(lobstar_options INTERFACE -fsanitize=address,undefined)
elseif(LOBSTAR_TSAN)
  target_compile_options(lobstar_options INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
  target_link_options(lobstar_options INTERFACE -fsanitize=thread)
endif()

enable_testing()

# Each concept folder is added only once it has its own CMakeLists.txt.
foreach(concept
    00-toolchain
    01-order-book
    02-replay-latency
    04-market-making
    05-showcase)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/concepts/${concept}/CMakeLists.txt")
    add_subdirectory(concepts/${concept})
  endif()
endforeach()
