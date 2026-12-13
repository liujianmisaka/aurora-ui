cmake_minimum_required(VERSION 4.2)

# Build the same probes against a single unpacked SDK or the source tree.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
    project(AuroraRefresh LANGUAGES CXX)
    set(CMAKE_CXX_MODULE_STD ON)
    find_package(Aurora CONFIG REQUIRED COMPONENTS aurora)
    enable_testing()
endif()

add_executable(aurora_refresh main.cpp)
target_link_libraries(aurora_refresh PRIVATE Aurora::aurora)
if(COMMAND aurora_apply_default_flags)
    aurora_apply_default_flags(aurora_refresh)
endif()
set_target_properties(aurora_refresh PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

foreach(scenario IN ITEMS delivery headless empty pending queued inside after close rebuild reverse control)
    add_test(NAME aurora_refresh_${scenario} COMMAND aurora_refresh ${scenario})
    set_tests_properties(aurora_refresh_${scenario} PROPERTIES LABELS "refresh" TIMEOUT 30)
endforeach()
