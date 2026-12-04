cmake_minimum_required(VERSION 4.2)

project(AuroraUI
    VERSION 0.3.0
    DESCRIPTION "Aurora UI - a modern C++23 Windows UI toolkit (C++ modules + MSVC)"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Aurora UI is a Windows-only toolkit (Win32 + GDI+).")
endif()

if(NOT MSVC)
    message(FATAL_ERROR "Aurora UI now targets MSVC x64 (Visual Studio 18 2026); found "
                        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}.")
endif()
if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19.40)
    message(FATAL_ERROR "Aurora UI requires MSVC 19.40+ / VS 2022 17.10+; found "
                        "${CMAKE_CXX_COMPILER_VERSION}.")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_compile_options(/utf-8 /Zc:__cplusplus /permissive-)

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
# Library: one exported module `aurora`.
#
#   src/aurora.cppm      module interface: all public declarations
#   src/**/*.cpp         module implementation units (`module aurora;`)
#   src/internal/        textual internal headers + std/platform preludes
#
# Consumers write `import aurora;`. Standard headers are included textually
# (no `import std`) because the Visual Studio CMake generator cannot build the
# std module; the public API is nevertheless a real C++ module.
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

target_include_directories(aurora PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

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
    CXX_SCAN_FOR_MODULES ON)
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(aurora PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/lib")
endforeach()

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




