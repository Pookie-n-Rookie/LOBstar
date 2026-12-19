add_library(lobstar_mm STATIC
  src/signal.cpp
  src/backtest.cpp)
target_include_directories(lobstar_mm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(lobstar_mm PUBLIC lobstar_replay lobstar_options)

add_executable(mm_backtest tools/mm_backtest.cpp)
target_link_libraries(mm_backtest PRIVATE lobstar_mm)

foreach(t test_simulator test_pnl test_strategy test_signal test_backtest)
  add_executable(${t} tests/${t}.cpp)
  target_link_libraries(${t} PRIVATE lobstar_mm)
  target_compile_definitions(${t} PRIVATE LOBSTAR_ROOT="${PROJECT_SOURCE_DIR}")
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# Converter tests (Python with numpy). Registered only if the project's Python has numpy and pandas.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
  execute_process(COMMAND ${Python3_EXECUTABLE} -c "import numpy, pandas"
                  RESULT_VARIABLE _np_rc OUTPUT_QUIET ERROR_QUIET)
  if(_np_rc EQUAL 0)
    add_test(NAME test_convert_bookticker
             COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_convert_bookticker.py)
  endif()
endif()
