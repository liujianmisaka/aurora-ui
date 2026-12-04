# Aurora UI test suite.
#
# tests/aurora_test.hpp is a self-contained registry-based test framework; every
# *.cpp file in this directory is globbed into the single aurora_tests binary
# (CONFIGURE_DEPENDS re-runs the glob when files are added or removed).
file(GLOB AURORA_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_executable(aurora_tests ${AURORA_TEST_SOURCES})
target_link_libraries(aurora_tests PRIVATE Aurora::aurora)
target_compile_features(aurora_tests PRIVATE cxx_std_23)
aurora_apply_default_flags(aurora_tests)
if(AURORA_WARNINGS_AS_ERRORS)
    target_compile_options(aurora_tests PRIVATE -Werror)
endif()
set_target_properties(aurora_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME aurora_tests COMMAND aurora_tests)

# Public headers are compiled standalone as part of the test build (see the
# aurora_header_checks target in the top-level CMakeLists.txt).
if(TARGET aurora_header_checks)
    add_dependencies(aurora_tests aurora_header_checks)
endif()

# Dependency-direction gate (foundation must not depend on UI modules, etc.).
add_test(NAME aurora_module_layers
    COMMAND ${CMAKE_COMMAND}
        "-DAURORA_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check_module_layers.cmake")
