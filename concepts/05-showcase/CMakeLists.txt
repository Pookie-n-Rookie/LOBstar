# The live engine: runs the market maker at a chosen speed and streams snapshots to the display.
# (The display itself is a Node app in web/; it is not built by CMake.)
find_package(Threads REQUIRED)
add_executable(live_engine tools/live_engine.cpp)
target_include_directories(live_engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(live_engine PRIVATE lobstar_mm Threads::Threads)

add_executable(test_snapshot tests/test_snapshot.cpp)
target_include_directories(test_snapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(test_snapshot PRIVATE lobstar_options)
add_test(NAME test_snapshot COMMAND test_snapshot)
