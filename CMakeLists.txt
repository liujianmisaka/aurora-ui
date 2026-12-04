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
# Build options
# ---------------------------------------------------------------------------
option(AURORA_BUILD_EXAMPLES "Build Aurora UI example applications" ON)
option(AURORA_BUILD_TESTS "Build Aurora UI tests" ON)
option(AURORA_BUILD_BENCHMARKS "Build Aurora UI micro-benchmarks" ON)
option(AURORA_BUILD_HEADER_CHECKS "Compile every public header standalone" ON)
option(AURORA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

# ---------------------------------------------------------------------------
# Module layout
#
#   aurora_foundation (OBJECT): core/ + paint/ + theme/ + detail/
#   aurora_ui         (OBJECT): layout/ + widgets/ + app/
#   aurora            (STATIC): aggregates both, keeps Aurora::aurora stable
#
# The split is enforced by tests/check_module_layers.cmake: foundation code may
# not include widgets/layout/app headers, and layout code may not include app.
# ---------------------------------------------------------------------------
add_library(aurora_build_options INTERFACE)
target_include_directories(aurora_build_options INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(aurora_build_options INTERFACE cxx_std_23)
target_compile_definitions(aurora_build_options INTERFACE
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
    NOMINMAX
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00)

function(aurora_configure_module target)
    target_link_libraries(${target} PRIVATE aurora_build_options)
    aurora_apply_default_flags(${target})
    if(AURORA_WARNINGS_AS_ERRORS)
        target_compile_options(${target} PRIVATE -Werror)
    endif()
    set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endfunction()

file(GLOB_RECURSE AURORA_FOUNDATION_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/paint/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/theme/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/detail/*.cpp")
file(GLOB_RECURSE AURORA_UI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/layout/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/widgets/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp")

add_library(aurora_foundation OBJECT ${AURORA_FOUNDATION_SOURCES})
add_library(aurora_ui OBJECT ${AURORA_UI_SOURCES})
aurora_configure_module(aurora_foundation)
aurora_configure_module(aurora_ui)

add_library(aurora STATIC
    $<TARGET_OBJECTS:aurora_foundation>
    $<TARGET_OBJECTS:aurora_ui>)
add_library(Aurora::aurora ALIAS aurora)

target_include_directories(aurora
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>)

target_compile_features(aurora PUBLIC cxx_std_23)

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
# Header self-containment check: one generated TU per public header. A header
# that forgets a dependency fails this target, not a downstream user build.
# ---------------------------------------------------------------------------
if(AURORA_BUILD_HEADER_CHECKS)
    file(GLOB_RECURSE AURORA_PUBLIC_HEADERS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/include/aurora/*.hpp")
    set(AURORA_HEADER_CHECK_DIR "${CMAKE_BINARY_DIR}/header_checks")
    file(MAKE_DIRECTORY "${AURORA_HEADER_CHECK_DIR}")
    set(AURORA_HEADER_CHECK_SOURCES)
    foreach(header IN LISTS AURORA_PUBLIC_HEADERS)
        file(RELATIVE_PATH relative "${CMAKE_CURRENT_SOURCE_DIR}/include" "${header}")
        string(REGEX REPLACE "[/\\.]" "_" identifier "${relative}")
        set(source "${AURORA_HEADER_CHECK_DIR}/${identifier}.cpp")
        file(CONFIGURE OUTPUT "${source}" CONTENT "#include <${relative}>\n")
        list(APPEND AURORA_HEADER_CHECK_SOURCES "${source}")
    endforeach()
    add_library(aurora_header_checks OBJECT ${AURORA_HEADER_CHECK_SOURCES})
    aurora_configure_module(aurora_header_checks)
endif()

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

# ---------------------------------------------------------------------------
# Convenience: dump configuration summary
# ---------------------------------------------------------------------------
message(STATUS "Aurora UI ${PROJECT_VERSION}")
message(STATUS "  compiler : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  build    : ${CMAKE_BUILD_TYPE}")
message(STATUS "  examples : ${AURORA_BUILD_EXAMPLES}")
message(STATUS "  tests    : ${AURORA_BUILD_TESTS}")
message(STATUS "  benchmarks: ${AURORA_BUILD_BENCHMARKS}")
message(STATUS "  header checks: ${AURORA_BUILD_HEADER_CHECKS}")

