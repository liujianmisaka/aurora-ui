aurora_add_gui_example(hello hello/main.cpp)
aurora_add_gui_example(gallery gallery/main.cpp)
aurora_add_gui_example(sticky_notes sticky_notes/main.cpp)
aurora_add_console_example(module_demo module_demo/main.cpp)
aurora_add_console_example(designer_preview designer_preview/main.cpp)

aurora_add_console_example(uia_audit uia_audit/main.cpp)
if(TARGET uia_audit)
    add_test(NAME aurora_uia_audit_tool COMMAND $<TARGET_FILE:uia_audit>)
    set_tests_properties(aurora_uia_audit_tool PROPERTIES LABELS "a11y")
endif()

aurora_add_console_example(render_benchmark render_benchmark/main.cpp)
