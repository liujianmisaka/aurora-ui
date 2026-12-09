aurora_add_gui_example(hello hello/main.cpp)
aurora_add_gui_example(gallery gallery/main.cpp)
aurora_add_gui_example(sticky_notes sticky_notes/main.cpp)
aurora_add_console_example(module_demo module_demo/main.cpp)
aurora_add_console_example(designer_preview designer_preview/main.cpp)
aurora_add_console_example(designer_editor designer_editor/main.cpp)

aurora_add_console_example(uia_audit uia_audit/main.cpp)
if(TARGET uia_audit)
    add_test(NAME aurora_uia_audit_tool COMMAND $<TARGET_FILE:uia_audit>)
    set_tests_properties(aurora_uia_audit_tool PROPERTIES LABELS "a11y")
endif()

aurora_add_console_example(render_benchmark render_benchmark/main.cpp)
aurora_add_console_example(system_info system_info/main.cpp)
if(TARGET system_info)
    target_link_libraries(system_info PRIVATE shcore)
endif()
aurora_add_console_example(d2d_compositor d2d_compositor/main.cpp)
aurora_add_console_example(resource_compiler resource_compiler/main.cpp)
aurora_add_console_example(aurora_lsp aurora_lsp/main.cpp)
aurora_add_console_example(model_benchmark model_benchmark/main.cpp)

# P8 plugin SDK sample: a DLL with only the stable C entry point.
add_library(aurora_sample_plugin SHARED plugin_demo/plugin.cpp)
target_compile_features(aurora_sample_plugin PRIVATE cxx_std_23)
set_target_properties(aurora_sample_plugin PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    PREFIX "")
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(aurora_sample_plugin PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
endforeach()
