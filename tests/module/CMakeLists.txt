# Module-only consumer smoke test: no textual aurora includes, only `import aurora;`.
add_executable(aurora_module_smoke "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
target_link_libraries(aurora_module_smoke PRIVATE Aurora::aurora)
target_compile_features(aurora_module_smoke PRIVATE cxx_std_23)
aurora_apply_default_flags(aurora_module_smoke)
set_target_properties(aurora_module_smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(aurora_module_smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
endforeach()
add_test(NAME aurora_module_smoke COMMAND aurora_module_smoke)

