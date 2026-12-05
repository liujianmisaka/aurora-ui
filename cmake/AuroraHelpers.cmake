include_guard(GLOBAL)

# Shared warning/flag policy for every Aurora-owned target.
function(aurora_apply_default_flags target)
    target_compile_options(${target} PRIVATE /W4 /permissive- /source-charset:utf-8 /execution-charset:utf-8 /Zc:__cplusplus)
    if(AURORA_WARNINGS_AS_ERRORS)
        target_compile_options(${target} PRIVATE /WX)
    endif()
endfunction()

# Declare a GUI example: WIN32 subsystem, wWinMain entry point.
function(aurora_add_gui_example name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Aurora::aurora)
    target_compile_features(${name} PRIVATE cxx_std_23)
    aurora_apply_default_flags(${name})
    set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE TRUE)
    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(${name} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
    endforeach()
    target_link_options(${name} PRIVATE /ENTRY:wWinMainCRTStartup)
endfunction()

# Declare a console example/tool.
function(aurora_add_console_example name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Aurora::aurora)
    target_compile_features(${name} PRIVATE cxx_std_23)
    aurora_apply_default_flags(${name})
    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(${name} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
    endforeach()
endfunction()


