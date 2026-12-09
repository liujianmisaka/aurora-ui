cmake_minimum_required(VERSION 4.2)

# CMake 4.3 still gates `import std;` behind an experimental activation UUID;
# it must be set before the CXX toolchain is discovered.
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")

project(AuroraUI
    VERSION 0.5.0
    DESCRIPTION "Aurora UI - a modern C++23 Windows UI toolkit (C++ modules + import std)"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Aurora UI is a Windows-only toolkit (Win32 + GDI+).")
endif()

option(AURORA_TOOLING_ONLY "Configure only for compile_commands.json (clang-cl; no build)" OFF)

if(AURORA_TOOLING_ONLY)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "AURORA_TOOLING_ONLY requires clang-cl; found "
                            "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}.")
    endif()
elseif(NOT MSVC)
    message(FATAL_ERROR "Aurora UI targets MSVC 19.40+ with Ninja; found "
                        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}.")
elseif(CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19.40)
    message(FATAL_ERROR "Aurora UI requires MSVC 19.40+; found ${CMAKE_CXX_COMPILER_VERSION}.")
endif()

if(AURORA_TOOLING_ONLY)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
else()
    set(CMAKE_CXX_SCAN_FOR_MODULES ON)
    set(CMAKE_CXX_MODULE_STD ON)
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    add_compile_options(/source-charset:utf-8 /execution-charset:utf-8 /Zc:__cplusplus /permissive-)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(AuroraHelpers)

# ---------------------------------------------------------------------------
# Build options
# ---------------------------------------------------------------------------
option(AURORA_BUILD_EXAMPLES "Build Aurora UI example applications" ON)
option(AURORA_BUILD_TESTS "Build Aurora UI tests" ON)
option(AURORA_BUILD_BENCHMARKS "Build Aurora UI micro-benchmarks" ON)
option(AURORA_BUILD_STRESS_TESTS "Build stress/fuzz smoke executables" ON)
option(AURORA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(AURORA_INSTALL "Generate install rules and find_package(Aurora) support" ON)
option(AURORA_BUILD_SHARED "Build aurora as a DLL instead of a static library" OFF)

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
# Library: exported C++ module `aurora` (aggregate over layered partitions)
# plus a separate stable C ABI module `aurora.abi`, built with Ninja + MSVC.
#
# Sources are collected by suffix, not by hard-coded paths:
#   src/*.ixx            primary module + layered public partitions + private internal
#   src/*.cpp            module implementation units
#   src/internal.ixx     private partition: Win32/GDI+ implementation helpers
#
# The public API is module-only; there are no .hpp files. Public partitions:
#   core, events, system, paint, theme, layout, widget, controls, model_view,
#   app, dialog; `aurora.ixx` re-exports them so consumers keep `import aurora`.
# ---------------------------------------------------------------------------
file(GLOB_RECURSE AURORA_MODULE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.ixx")
list(FILTER AURORA_MODULE_FILES EXCLUDE REGEX "/src/abi/")
list(LENGTH AURORA_MODULE_FILES AURORA_MODULE_FILE_COUNT)
if(AURORA_MODULE_FILE_COUNT EQUAL 0)
    message(FATAL_ERROR "No module interface (.ixx) found under src/.")
endif()

file(GLOB_RECURSE AURORA_IMPLEMENTATION_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(LENGTH AURORA_IMPLEMENTATION_SOURCES AURORA_IMPLEMENTATION_COUNT)
if(AURORA_IMPLEMENTATION_COUNT EQUAL 0)
    message(FATAL_ERROR "No module implementation units (.cpp) found under src/.")
endif()

if(AURORA_BUILD_SHARED)
    add_library(aurora SHARED ${AURORA_IMPLEMENTATION_SOURCES})
    set_target_properties(aurora PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
else()
    add_library(aurora STATIC ${AURORA_IMPLEMENTATION_SOURCES})
endif()
add_library(Aurora::aurora ALIAS aurora)

# Optional feature DLLs are delay-loaded in shared builds so aurora.dll can be
# loaded on machines without media/HTTP/diagnostics/WebView2 components.
if(AURORA_BUILD_SHARED)
    set(_aurora_delayload_dlls WINHTTP.dll WINMM.dll MSVFW32.dll dbghelp.dll)
    if(AURORA_WEBVIEW2_LOADER_DLL)
        list(APPEND _aurora_delayload_dlls WebView2Loader.dll)
    endif()
    foreach(_dll IN LISTS _aurora_delayload_dlls)
        target_link_options(aurora PRIVATE "/DELAYLOAD:${_dll}")
    endforeach()
    target_link_libraries(aurora PRIVATE delayimp)
endif()

if(NOT AURORA_TOOLING_ONLY)
    target_sources(aurora PUBLIC FILE_SET CXX_MODULES FILES ${AURORA_MODULE_FILES})
endif()

target_link_libraries(aurora PUBLIC aurora_build_options)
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
    imm32
    dwrite
    d2d1
    d3d11
    dxgi
    uiautomationcore
    windowscodecs
    winhttp
    ws2_32
    winspool
    winmm
    vfw32
    dbghelp
    msimg32)

# Optional WebView2 SDK. The SDK is not vendored; point AURORA_WEBVIEW2_ROOT at
# a WebView2 NuGet/vcpkg native SDK directory (containing include/WebView2.h and
# x64/WebView2Loader.dll.lib). Auto-detects the NuGet cache when available.
set(AURORA_WEBVIEW2_ROOT "" CACHE PATH "WebView2 SDK native root (include/WebView2.h, x64)")
if(NOT AURORA_WEBVIEW2_ROOT)
    file(GLOB _aurora_webview2_nuget
        "$ENV{USERPROFILE}/.nuget/packages/microsoft.web.webview2/*/build/native")
    if(_aurora_webview2_nuget)
        list(SORT _aurora_webview2_nuget)
        list(GET _aurora_webview2_nuget -1 AURORA_WEBVIEW2_ROOT)
    endif()
endif()
if(AURORA_WEBVIEW2_ROOT)
    find_path(AURORA_WEBVIEW2_INCLUDE_DIR WebView2.h
        PATHS "${AURORA_WEBVIEW2_ROOT}/include" NO_DEFAULT_PATH)
    find_library(AURORA_WEBVIEW2_LOADER_LIB WebView2Loader.dll
        PATHS "${AURORA_WEBVIEW2_ROOT}/x64" NO_DEFAULT_PATH)
    find_file(AURORA_WEBVIEW2_LOADER_DLL WebView2Loader.dll
        PATHS "${AURORA_WEBVIEW2_ROOT}/x64" NO_DEFAULT_PATH)
    if(AURORA_WEBVIEW2_INCLUDE_DIR AND AURORA_WEBVIEW2_LOADER_LIB AND AURORA_WEBVIEW2_LOADER_DLL)
        target_include_directories(aurora PRIVATE "${AURORA_WEBVIEW2_INCLUDE_DIR}")
        target_link_libraries(aurora PUBLIC "${AURORA_WEBVIEW2_LOADER_LIB}")
        target_compile_definitions(aurora PRIVATE AURORA_HAS_WEBVIEW2=1)
        add_custom_command(TARGET aurora POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${AURORA_WEBVIEW2_LOADER_DLL}" "${CMAKE_BINARY_DIR}/bin/WebView2Loader.dll")
        install(FILES "${AURORA_WEBVIEW2_LOADER_DLL}" DESTINATION bin)
        message(STATUS "WebView2 SDK enabled: ${AURORA_WEBVIEW2_ROOT}")
    else()
        message(STATUS "WebView2 SDK root set but incomplete: ${AURORA_WEBVIEW2_ROOT}")
    endif()
endif()

set_target_properties(aurora PROPERTIES OUTPUT_NAME aurora)
if(AURORA_TOOLING_ONLY)
    set_target_properties(aurora PROPERTIES CXX_SCAN_FOR_MODULES OFF)
else()
    set_target_properties(aurora PROPERTIES CXX_SCAN_FOR_MODULES ON)
endif()
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(aurora PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/lib")
endforeach()

# ---------------------------------------------------------------------------
# Stable C ABI module. This is a separate module/target so its surface stays
# small and independent from the experimental C++ module ABI.
# ---------------------------------------------------------------------------
if(AURORA_BUILD_SHARED)
    if(AURORA_TOOLING_ONLY)
        add_library(aurora_abi SHARED src/abi/abi.ixx)
    else()
        add_library(aurora_abi SHARED)
    endif()
    target_compile_definitions(aurora_abi PRIVATE AURORA_ABI_BUILD=1)
    target_compile_definitions(aurora_abi INTERFACE AURORA_ABI_IMPORT=1)
    target_link_options(aurora_abi PRIVATE "/DEF:${CMAKE_CURRENT_SOURCE_DIR}/src/abi/aurora_abi.def")
else()
    if(AURORA_TOOLING_ONLY)
        add_library(aurora_abi STATIC src/abi/abi.ixx)
    else()
        add_library(aurora_abi STATIC)
    endif()
endif()
add_library(Aurora::aurora_abi ALIAS aurora_abi)
if(NOT AURORA_TOOLING_ONLY)
    target_sources(aurora_abi PUBLIC FILE_SET CXX_MODULES FILES src/abi/abi.ixx)
endif()
target_link_libraries(aurora_abi PUBLIC aurora_build_options)
target_compile_features(aurora_abi PUBLIC cxx_std_23)
aurora_apply_default_flags(aurora_abi)
target_compile_definitions(aurora_abi PRIVATE
    AURORA_VERSION_STRING="${PROJECT_VERSION}"
    AURORA_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    AURORA_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    AURORA_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    $<$<BOOL:${AURORA_BUILD_SHARED}>:AURORA_ABI_SHARED=1>)
set_target_properties(aurora_abi PROPERTIES OUTPUT_NAME aurora_abi)
if(AURORA_TOOLING_ONLY)
    set_target_properties(aurora_abi PROPERTIES CXX_SCAN_FOR_MODULES OFF)
else()
    set_target_properties(aurora_abi PROPERTIES CXX_SCAN_FOR_MODULES ON)
endif()
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(aurora_abi PROPERTIES ARCHIVE_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/lib")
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

# ---------------------------------------------------------------------------
# Install / find_package. The module file set is installed alongside the static
# library so consumers can rebuild the C++23 BMI with their own toolchain.
# ---------------------------------------------------------------------------
if(AURORA_INSTALL)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)

    install(TARGETS aurora aurora_abi aurora_build_options
        EXPORT AuroraTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        FILE_SET CXX_MODULES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/aurora")
    install(EXPORT AuroraTargets
        FILE AuroraTargets.cmake
        NAMESPACE Aurora::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Aurora")

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/AuroraConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/AuroraConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Aurora")
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/AuroraConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMinorVersion)
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/AuroraConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/AuroraConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Aurora")
endif()

message(STATUS "Aurora UI ${PROJECT_VERSION} (C++ modules)")
message(STATUS "  compiler  : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  generator : ${CMAKE_GENERATOR}")
message(STATUS "  build     : ${CMAKE_BUILD_TYPE}")
message(STATUS "  modules   : ${AURORA_MODULE_FILES}")

# ---------------------------------------------------------------------------
# Versioned, installable binary package (P0 deployment baseline).
# `cmake --build build --target package` produces a ZIP with libs, module
# interfaces and CMake package files.
# ---------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "AuroraUI")
set(CPACK_PACKAGE_VENDOR "Aurora UI")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Aurora UI - C++23 Windows UI toolkit (modules)")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "aurora-ui-${PROJECT_VERSION}-win64")
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/package")
include(CPack)


































