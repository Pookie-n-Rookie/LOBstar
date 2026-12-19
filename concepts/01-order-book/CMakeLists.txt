add_library(lobstar_book STATIC src/order_book.cpp)
target_include_directories(lobstar_book PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(lobstar_book PUBLIC lobstar_options)

add_executable(test_book tests/test_book.cpp)
target_link_libraries(test_book PRIVATE lobstar_book)
add_test(NAME test_book COMMAND test_book)

add_executable(fuzz_book tests/fuzz_book.cpp)
target_include_directories(fuzz_book PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_link_libraries(fuzz_book PRIVATE lobstar_book)
foreach(seed 1 2 3 4 5)
  add_test(NAME fuzz_book_seed${seed} COMMAND fuzz_book ${seed} 300000)
endforeach()

add_executable(bench_book bench/bench_book.cpp)
target_link_libraries(bench_book PRIVATE lobstar_book)
