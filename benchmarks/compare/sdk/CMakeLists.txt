cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(AuroraScrollComparison LANGUAGES CXX)

set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED COMPONENTS aurora)

add_executable(scroll ../aurora.cpp)
target_link_libraries(scroll PRIVATE Aurora::aurora)

option(AURORA_TABLE_BENCH "Measure the installed TableView and native row updates" OFF)
if(AURORA_TABLE_BENCH)
    add_executable(table table.cpp)
    target_link_libraries(table PRIVATE Aurora::aurora)
endif()
