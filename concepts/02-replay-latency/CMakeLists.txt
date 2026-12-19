add_library(lobstar_replay STATIC
  src/event_file.cpp
  src/event_gen.cpp
  src/timing.cpp)
target_include_directories(lobstar_replay PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(lobstar_replay PUBLIC lobstar_book lobstar_options)

add_executable(gen_events tools/gen_events.cpp)
target_link_libraries(gen_events PRIVATE lobstar_replay)

add_executable(replay_tool tools/replay_tool.cpp)
target_link_libraries(replay_tool PRIVATE lobstar_replay)

add_executable(feature_dump tools/feature_dump.cpp)
target_link_libraries(feature_dump PRIVATE lobstar_replay)

# Threads: the lock-free queue, its benchmark and its tests.
find_package(Threads REQUIRED)
add_executable(queue_bench tools/queue_bench.cpp)
target_link_libraries(queue_bench PRIVATE lobstar_replay Threads::Threads)

add_executable(test_spsc tests/test_spsc.cpp)
target_include_directories(test_spsc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(test_spsc PRIVATE lobstar_options Threads::Threads)
add_test(NAME test_spsc COMMAND test_spsc)

add_executable(test_events tests/test_events.cpp)
target_link_libraries(test_events PRIVATE lobstar_replay)
add_test(NAME test_events COMMAND test_events)

add_executable(test_histogram tests/test_histogram.cpp)
target_link_libraries(test_histogram PRIVATE lobstar_replay)
add_test(NAME test_histogram COMMAND test_histogram)

# Converter tests (Python, standard library only). Skipped if no Python 3 is found.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
  add_test(NAME test_convert_feed
           COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_convert_feed.py)
endif()

# test_replay uses the simple reference book from concept 01 as its oracle.
add_executable(test_replay tests/test_replay.cpp)
target_include_directories(test_replay PRIVATE ${CMAKE_SOURCE_DIR}/concepts/01-order-book/tests)
target_link_libraries(test_replay PRIVATE lobstar_replay)
add_test(NAME test_replay COMMAND test_replay)
