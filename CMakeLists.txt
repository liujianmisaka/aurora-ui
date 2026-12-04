cmake_minimum_required(VERSION 3.25)

project(AuroraUI
    VERSION 0.1.0
    DESCRIPTION "Aurora UI - a modern C++23 Windows UI toolkit"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Aurora UI is a Windows-only toolkit (Win32 + GDI+).")
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS 14.0)
        message(FATAL_ERROR "Aurora UI requires GCC >= 14 for practical C++23 support "
                            "(std::expected, std::format, std::generator, deducing this). "
                            "Found ${CMAKE_CXX_COMPILER_VERSION}.")
    endif()
elseif(NOT MSVC)
    message(WARNING "Aurora UI is tested with MinGW-w64 g++ 15.2; current compiler: "
                    "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(AuroraHelpers)

# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
add_library(aurora STATIC)
add_library(Aurora::aurora ALIAS aurora)

file(GLOB_RECURSE AURORA_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
target_sources(aurora PRIVATE ${AURORA_SOURCES})

target_include_directories(aurora
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src")

target_compile_features(aurora PUBLIC cxx_std_23)
aurora_apply_default_flags(aurora)

# Windows SDK feature level used by the implementation (per-monitor DPI v2,
# dark title bars). PUBLIC so apps/tests share the same headers/behaviour.
target_compile_definitions(aurora PUBLIC
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
    NOMINMAX
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00)

# Win32 / GDI+ system libraries. PUBLIC because public headers intentionally do
# not include <windows.h>, but consumers of the static library still need them.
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
    POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# Examples & tests
# ---------------------------------------------------------------------------
option(AURORA_BUILD_EXAMPLES "Build Aurora UI example applications" ON)
option(AURORA_BUILD_TESTS "Build Aurora UI tests" ON)
option(AURORA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
if(AURORA_WARNINGS_AS_ERRORS)
    target_compile_options(aurora PRIVATE -Werror)
endif()

if(AURORA_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(AURORA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# Convenience: dump configuration summary
# ---------------------------------------------------------------------------
message(STATUS "Aurora UI ${PROJECT_VERSION}")
message(STATUS "  compiler : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  build    : ${CMAKE_BUILD_TYPE}")
message(STATUS "  examples : ${AURORA_BUILD_EXAMPLES}")
message(STATUS "  tests    : ${AURORA_BUILD_TESTS}")

