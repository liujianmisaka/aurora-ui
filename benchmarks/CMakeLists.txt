aurora_add_console_example(aurora_benchmarks main.cpp)

option(AURORA_COMPARE_DESKTOP "Build optional Windows desktop comparison programs" OFF)
if(AURORA_COMPARE_DESKTOP)
    add_subdirectory(compare)
endif()
