# Module-only consumer smoke test. Kept outside the top-level tests/*.cpp glob
# because it deliberately uses `import aurora;` while the unit-test suite keeps
# traditional includes for the Win32-aware tests.
add_executable(aurora_module_smoke "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
target_link_libraries(aurora_module_smoke PRIVATE Aurora::aurora)
target_compile_features(aurora_module_smoke PRIVATE cxx_std_23)
aurora_apply_default_flags(aurora_module_smoke)
aurora_copy_runtime_dlls(aurora_module_smoke)
if(AURORA_WARNINGS_AS_ERRORS)
    target_compile_options(aurora_module_smoke PRIVATE -Werror)
endif()
set_target_properties(aurora_module_smoke PROPERTIES
    CXX_SCAN_FOR_MODULES ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME aurora_module_smoke COMMAND aurora_module_smoke)
set_tests_properties(aurora_module_smoke PROPERTIES ENVIRONMENT "PATH=${AURORA_COMPILER_BIN_DIR};$ENV{PATH}")



