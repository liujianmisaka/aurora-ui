include_guard(GLOBAL)

# Shared warning/flag policy for every Aurora-owned target.
function(aurora_apply_default_flags target)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wshadow
            -Wnon-virtual-dtor
            -Wno-unused-parameter)
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    endif()
endfunction()

# Declare a GUI example: WIN32 subsystem, wWinMain entry point.
function(aurora_add_gui_example name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Aurora::aurora)
    target_compile_features(${name} PRIVATE cxx_std_23)
    aurora_apply_default_flags(${name})
    if(AURORA_WARNINGS_AS_ERRORS)
        target_compile_options(${name} PRIVATE -Werror)
    endif()
    set_target_properties(${name} PROPERTIES
        WIN32_EXECUTABLE TRUE
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    if(MINGW)
        # WIN32_EXECUTABLE already implies -mwindows; -municode selects wWinMain.
        target_link_options(${name} PRIVATE -municode)
    endif()
endfunction()

# Declare a console example/tool.
function(aurora_add_console_example name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Aurora::aurora)
    target_compile_features(${name} PRIVATE cxx_std_23)
    aurora_apply_default_flags(${name})
    if(AURORA_WARNINGS_AS_ERRORS)
        target_compile_options(${name} PRIVATE -Werror)
    endif()
    set_target_properties(${name} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endfunction()
