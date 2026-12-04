cmake_minimum_required(VERSION 4.2)

# CMake 4.3 still gates `import std;` behind an experimental activation UUID.
# It must be set before the CXX toolchain is discovered.
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")

project(AuroraUI
    VERSION 0.2.0
    DESCRIPTION "Aurora UI - a modern C++23 Windows UI toolkit (C++ modules)"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Aurora UI is a Windows-only toolkit (Win32 + GDI+).")
endif()

if(MSVC)
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19.40)
        message(FATAL_ERROR "Aurora UI requires MSVC 19.40+ / VS 2022 17.10+; found "
                            "${CMAKE_CXX_COMPILER_VERSION}.")
    endif()
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16.0)
        message(FATAL_ERROR "Aurora UI requires GCC 16+ for C++ modules; found "
                            "${CMAKE_CXX_COMPILER_VERSION}.")
    endif()
else()
    message(FATAL_ERROR "Aurora UI requires MSVC or MinGW-w64 GCC 16+; found "
                        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}.")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)
get_filename_component(AURORA_COMPILER_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
set(CMAKE_CXX_MODULE_STD ON)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    add_compile_options(/utf-8 /Zc:__cplusplus /permissive-)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(AuroraHelpers)

# ---------------------------------------------------------------------------
# Build options
# ---------------------------------------------------------------------------
option(AURORA_BUILD_EXAMPLES "Build Aurora UI example applications" ON)
option(AURORA_BUILD_TESTS "Build Aurora UI tests" ON)
option(AURORA_BUILD_BENCHMARKS "Build Aurora UI micro-benchmarks" ON)
option(AURORA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

add_library(aurora_build_options INTERFACE)
target_compile_features(aurora_build_options INTERFACE cxx_std_23)
target_compile_definitions(aurora_build_options INTERFACE
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
    NOMINMAX
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00)

# ---------------------------------------------------------------------------
# Library: one module `aurora` with partitions, one static archive.
#
#   aurora:core      values, errors, strings, signals, events
#   aurora:paint     font/image/painter
#   aurora:theme     palettes and control theme
#   aurora:ui        layout, widgets, application/window
#
# Consumers write `import aurora;` (the umbrella re-exports std and the public
# partitions). The Win32/GDI+ implementation is compiled from traditional
# translation units because GCC 16.2's `import std;` cannot coexist with
# <windows.h> in one TU yet; this keeps system headers out of the module API.
# ---------------------------------------------------------------------------
set(AURORA_MODULE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/aurora.cppm")

file(GLOB_RECURSE AURORA_IMPLEMENTATION_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/paint/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/theme/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/detail/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/layout/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/widgets/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp")

add_library(aurora STATIC ${AURORA_IMPLEMENTATION_SOURCES})
add_library(Aurora::aurora ALIAS aurora)

target_sources(aurora PUBLIC FILE_SET CXX_MODULES FILES ${AURORA_MODULE_FILES})

target_include_directories(aurora
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

target_link_libraries(aurora PRIVATE aurora_build_options)
target_compile_features(aurora PUBLIC cxx_std_23)
aurora_apply_default_flags(aurora)

# Windows SDK feature level used by the implementation (per-monitor DPI v2,
# dark title bars). PUBLIC so apps/tests share the same ABI definitions.
target_compile_definitions(aurora PUBLIC
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
    NOMINMAX
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00)

target_link_libraries(aurora PUBLIC
    gdiplus
    user32
    gdi32
    ole32
    oleaut32
    uuid
    shell32
    comdlg32
    comctl32
    uxtheme
    dwmapi
    imm32)

set_target_properties(aurora PROPERTIES
    OUTPUT_NAME aurora
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    CXX_MODULE_STD ON
    CXX_SCAN_FOR_MODULES ON)

if(AURORA_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(AURORA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(AURORA_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

message(STATUS "Aurora UI ${PROJECT_VERSION} (C++ modules)")
message(STATUS "  compiler  : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  generator : ${CMAKE_GENERATOR}")
message(STATUS "  build     : ${CMAKE_BUILD_TYPE}")
message(STATUS "  modules   : ${AURORA_MODULE_FILES}")



