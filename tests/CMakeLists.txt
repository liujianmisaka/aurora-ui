# Placeholder test executable; the real suite is added by the test milestone.
add_executable(aurora_tests test_main.cpp)
target_link_libraries(aurora_tests PRIVATE Aurora::aurora)
target_compile_features(aurora_tests PRIVATE cxx_std_23)
aurora_apply_default_flags(aurora_tests)
set_target_properties(aurora_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME aurora_tests COMMAND aurora_tests)
