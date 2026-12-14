# Aurora UI test suite.
#
# tests/aurora_test.hpp is a self-contained registry-based test framework; every
# *.cpp file in this directory is globbed into the single aurora_tests binary
# (CONFIGURE_DEPENDS re-runs the glob when files are added or removed).
file(GLOB AURORA_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
list(FILTER AURORA_TEST_SOURCES EXCLUDE REGEX "/ole_clipboard_test\\.cpp$")

add_executable(aurora_tests ${AURORA_TEST_SOURCES})
target_link_libraries(aurora_tests PRIVATE Aurora::aurora Aurora::aurora_abi)
if(TARGET aurora_sample_plugin)
    add_dependencies(aurora_tests aurora_sample_plugin)
    target_compile_definitions(aurora_tests PRIVATE AURORA_PLUGIN_FIXTURE="$<TARGET_FILE:aurora_sample_plugin>")
endif()
target_compile_features(aurora_tests PRIVATE cxx_std_23)
set_property(SOURCE test_settings.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    AURORA_EXPECTED_VERSION="${AURORA_VERSION_STRING}")
aurora_apply_default_flags(aurora_tests)
set_target_properties(aurora_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(aurora_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
endforeach()
# Read the caller's choice at test time, including when using ctest --test-dir.
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/test-windows.cmake")
add_test(NAME aurora_tests COMMAND aurora_tests)

# P6 tooling smoke tests (targets are created by examples/).
if(TARGET resource_compiler)
    add_test(NAME aurora_resource_compiler_tool COMMAND $<TARGET_FILE:resource_compiler> --self-test)
    set_tests_properties(aurora_resource_compiler_tool PROPERTIES LABELS "tool")
endif()
if(TARGET aurora_lsp)
    add_test(NAME aurora_lsp_tool COMMAND $<TARGET_FILE:aurora_lsp> --self-test)
    set_tests_properties(aurora_lsp_tool PROPERTIES LABELS "tool")
endif()
if(TARGET designer_preview)
    add_test(NAME aurora_designer_preview
        COMMAND $<TARGET_FILE:designer_preview>
            --form "${CMAKE_SOURCE_DIR}/samples/apps/designer_preview/form.aurora.ui"
            --screenshot "${CMAKE_BINARY_DIR}/designer-preview.png")
    set_tests_properties(aurora_designer_preview PROPERTIES LABELS "tool")
endif()
if(TARGET designer_editor)
    add_test(NAME aurora_designer_editor_tool COMMAND $<TARGET_FILE:designer_editor> --self-test)
    set_tests_properties(aurora_designer_editor_tool PROPERTIES LABELS "tool")
endif()

if(TARGET designer_editor AND TARGET designer_preview)
    aurora_add_console_example(aurora_designer_reference designer/application.cpp)
    find_program(AURORA_DESIGNER_PYTHON NAMES python python3 REQUIRED)
    add_executable(aurora_preview_fault designer/preview_fault.cpp)
    target_compile_features(aurora_preview_fault PRIVATE cxx_std_17)
    add_test(NAME aurora_preview_recovery COMMAND "${AURORA_DESIGNER_PYTHON}"
        "${CMAKE_CURRENT_SOURCE_DIR}/designer/preview_recovery.py" "$<TARGET_FILE:designer_editor>"
        "$<TARGET_FILE:aurora_preview_fault>" "${CMAKE_SOURCE_DIR}/templates/devices/main.aurora.ui")
    set_tests_properties(aurora_preview_recovery PROPERTIES LABELS "tool" TIMEOUT 30)
    add_test(NAME aurora_designer_forms COMMAND $<TARGET_FILE:designer_editor>
        --form "${CMAKE_SOURCE_DIR}/templates/devices/main.aurora.ui" --exercise-forms)
    set_tests_properties(aurora_designer_forms PROPERTIES LABELS "tool" TIMEOUT 45)
    add_test(NAME aurora_designer_layout COMMAND "${AURORA_DESIGNER_PYTHON}"
        "${CMAKE_CURRENT_SOURCE_DIR}/designer_layout.py" "$<TARGET_FILE:designer_editor>"
        "$<TARGET_FILE:designer_preview>" "${CMAKE_BINARY_DIR}/designer"
        "$<TARGET_FILE:aurora_designer_reference>")
    set_tests_properties(aurora_designer_layout PROPERTIES LABELS "tool" TIMEOUT 180)
    set(_schemas "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/designer")
    add_test(NAME aurora_designer_roundtrip COMMAND $<TARGET_FILE:designer_editor>
        --schema-dir "${_schemas}" --form "${_schemas}/device.aurora.ui"
        --smoke-design "${CMAKE_BINARY_DIR}/p23-form.aurora.ui")
    add_test(NAME aurora_designer_inspect COMMAND $<TARGET_FILE:designer_preview>
        --schema-dir "${_schemas}" --form "${CMAKE_BINARY_DIR}/p23-form.aurora.ui"
        --inspect --screenshot "${CMAKE_BINARY_DIR}/p23-form.png")
    set_tests_properties(aurora_designer_roundtrip PROPERTIES LABELS "tool" FIXTURES_SETUP designer_form)
    set_tests_properties(aurora_designer_inspect PROPERTIES LABELS "tool" FIXTURES_REQUIRED designer_form
        PASS_REGULAR_EXPRESSION "Label meter.*Button save")
endif()

# OLE clipboard smoke test runs in its own process to isolate OLE global state
# from D2D/UI tests.
add_executable(aurora_ole_clipboard_test "${CMAKE_CURRENT_SOURCE_DIR}/ole_clipboard_test.cpp")
target_link_libraries(aurora_ole_clipboard_test PRIVATE Aurora::aurora)
target_compile_features(aurora_ole_clipboard_test PRIVATE cxx_std_23)
aurora_apply_default_flags(aurora_ole_clipboard_test)
set_target_properties(aurora_ole_clipboard_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME aurora_ole_clipboard COMMAND aurora_ole_clipboard_test)
set_tests_properties(aurora_ole_clipboard PROPERTIES LABELS "a11y" SKIP_RETURN_CODE 77)

# Real module architecture gate.
add_test(NAME aurora_module_layers
    COMMAND ${CMAKE_COMMAND}
        "-DAURORA_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check_module_layers.cmake")
add_subdirectory(module)
add_subdirectory(event_loop)
add_subdirectory(refresh)

# Example-app smoke test: headless model/persistence flow for Aurora Notes.
if(TARGET sticky_notes)
    add_test(NAME aurora_sticky_notes_smoke COMMAND $<TARGET_FILE:sticky_notes> --self-test)
    set_tests_properties(aurora_sticky_notes_smoke PROPERTIES LABELS "app")
endif()

if(AURORA_BUILD_STRESS_TESTS)
    add_subdirectory(stress)
    add_subdirectory(fuzz)
    add_subdirectory(memory)
endif()



if(TARGET uia_audit)
    add_test(NAME aurora_uia_audit_tool COMMAND $<TARGET_FILE:uia_audit>)
    set_tests_properties(aurora_uia_audit_tool PROPERTIES LABELS "a11y" SKIP_RETURN_CODE 77)
endif()
if(TARGET render_benchmark)
    add_test(NAME aurora_render_benchmark_smoke COMMAND $<TARGET_FILE:render_benchmark>)
    set_tests_properties(aurora_render_benchmark_smoke PROPERTIES LABELS "benchmark")
endif()
if(TARGET uia_audit)
    add_test(NAME aurora_uia_audit_high_contrast COMMAND $<TARGET_FILE:uia_audit> --high-contrast)
    set_tests_properties(aurora_uia_audit_high_contrast PROPERTIES LABELS "a11y" SKIP_RETURN_CODE 77)
endif()
if(TARGET system_info)
    add_test(NAME aurora_system_info COMMAND $<TARGET_FILE:system_info>)
    set_tests_properties(aurora_system_info PROPERTIES LABELS "release")
endif()
if(TARGET d2d_compositor)
    add_test(NAME aurora_d2d_compositor_tool
        COMMAND $<TARGET_FILE:d2d_compositor> "${CMAKE_BINARY_DIR}/d2d-composite.png")
    set_tests_properties(aurora_d2d_compositor_tool PROPERTIES LABELS "benchmark")
endif()

# Exercise application teardown independently of the singleton in test_main.
add_executable(aurora_lifecycle lifecycle/main.cpp)
target_link_libraries(aurora_lifecycle PRIVATE Aurora::aurora)
aurora_apply_default_flags(aurora_lifecycle)
set_target_properties(aurora_lifecycle PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME aurora_lifecycle COMMAND aurora_lifecycle)
set_tests_properties(aurora_lifecycle PROPERTIES TIMEOUT 30)

add_test(NAME aurora_render_no_cache COMMAND aurora_tests --filter=render.p18.)
set_tests_properties(aurora_render_no_cache PROPERTIES ENVIRONMENT "AURORA_NO_PAINT_CACHES=1")

if(TARGET device_manager)
    add_test(NAME aurora_device_manager COMMAND $<TARGET_FILE:device_manager> --self-test)
    set_tests_properties(aurora_device_manager PROPERTIES LABELS "sample")
    add_test(NAME aurora_device_dynamic
        COMMAND $<TARGET_FILE:device_manager> --self-test --dynamic 2701 1000)
    set_tests_properties(aurora_device_dynamic PROPERTIES LABELS "sample" TIMEOUT 120)
    add_test(NAME aurora_device_soak
        COMMAND $<TARGET_FILE:device_manager> --self-test --soak-seconds 2)
    set_tests_properties(aurora_device_soak PROPERTIES LABELS "soak" TIMEOUT 45
        PASS_REGULAR_EXPRESSION "device soak verified")
endif()
