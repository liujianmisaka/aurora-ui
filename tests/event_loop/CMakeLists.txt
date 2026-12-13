cmake_minimum_required(VERSION 4.2)

# This directory can also be built by itself against a freshly unpacked SDK.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
    project(AuroraEvents LANGUAGES CXX)
    set(CMAKE_CXX_MODULE_STD ON)
    find_package(Aurora CONFIG REQUIRED COMPONENTS aurora)
    enable_testing()
endif()

add_executable(aurora_events main.cpp widgets.cpp pump.cpp editors.cpp stress.cpp)
target_link_libraries(aurora_events PRIVATE Aurora::aurora)
if(COMMAND aurora_apply_default_flags)
    aurora_apply_default_flags(aurora_events)
endif()
set_target_properties(aurora_events PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

foreach(scenario IN ITEMS
    click manual modal prequeued direct-tree direct-property table-direct
    quit quit-manual quit-modal quit-double quit-standalone quit-cascade
    unowned unowned-pump transfer reattach detached
    pair order owner-disabled owner-nested owner-close
    table-accept table-reject table-switch table-cancel
    signal timer native injection key outer-signal
    saturated repost shutdown
    property tree stale-tree stale-property stale-table
    worker worker-removed
)
    add_test(NAME aurora_events_${scenario} COMMAND aurora_events ${scenario})
    set_tests_properties(aurora_events_${scenario} PROPERTIES LABELS "events" TIMEOUT 30)
endforeach()

add_test(NAME aurora_events_stress COMMAND aurora_events stress 2801)
set_tests_properties(aurora_events_stress PROPERTIES LABELS "events" TIMEOUT 120)
