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

set(_device "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/apps/device_manager")
add_executable(aurora_device_refresh device.cpp)
target_sources(aurora_device_refresh PRIVATE FILE_SET CXX_MODULES BASE_DIRS "${_device}" FILES
    "${_device}/fleet.ixx" "${_device}/reads.ixx"
    "${_device}/refresh.ixx" "${_device}/alerts.ixx"
    "${_device}/panel.ixx")
target_link_libraries(aurora_device_refresh PRIVATE Aurora::aurora)
if(COMMAND aurora_apply_default_flags)
    aurora_apply_default_flags(aurora_device_refresh)
endif()
set_target_properties(aurora_device_refresh PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(scenario IN ITEMS model-check app-reopen offline dual-blocked dual-queued dual-cancel dual-stop
         dual-503 dual-disconnect dual-timeout dual-invalid query-reopen query-control query-source query-filter query-device query-error
         query-reentry query-modal query-start four-close four-fair replay dual-fair dual-reverse browse competing latest error stale-error switch return edit undo relocate hide remove reset close cancel rebind start-error capacity modal
         http-ok http-reverse http-cancel http-close http-rebuild http-capacity stress)
    add_test(NAME aurora_reads_${scenario} COMMAND aurora_device_refresh ${scenario})
    set_tests_properties(aurora_reads_${scenario} PROPERTIES LABELS "refresh;device" TIMEOUT 30)
endforeach()

add_test(NAME aurora_reads_soak COMMAND aurora_device_refresh soak 2)
set_tests_properties(aurora_reads_soak PROPERTIES LABELS "refresh;device" TIMEOUT 30)

add_test(NAME aurora_reads_dual_soak COMMAND aurora_device_refresh dual-soak 2)
set_tests_properties(aurora_reads_dual_soak PROPERTIES LABELS "refresh;device" TIMEOUT 30)
