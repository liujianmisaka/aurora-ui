cmake_minimum_required(VERSION 4.2)

# CMake 4.3 still gates `import std;` behind an experimental activation UUID;
# it must be set before the CXX toolchain is discovered.
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")

project(AuroraUI
    VERSION 0.8.0
    DESCRIPTION "Aurora UI - a modern C++23 Windows UI toolkit (C++ modules + import std)"
    LANGUAGES CXX)
set(AURORA_VERSION_SUFFIX "")
set(AURORA_VERSION_STRING "${PROJECT_VERSION}${AURORA_VERSION_SUFFIX}")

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
option(AURORA_BUILD_SHARED "Build aurora as a DLL instead of a static library (experimental; no C++ ABI promise)" OFF)
if(AURORA_BUILD_SHARED)
    message(WARNING "AURORA_BUILD_SHARED is experimental: only the facade/ABI subset is exported; "
                    "the library release package is static-only.")
endif()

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
#   src/*.ixx            primary modules and public partitions
#   src/*.cpp            module implementation units
#   src/detail/*.ixx    private partitions, excluded from installed targets
#
# The public API is module-only; there are no .hpp files. Public partitions:
#   core, events, system, paint, theme, layout, widget, controls, model_view,
#   app, dialog; `aurora.ixx` re-exports them so consumers keep `import aurora`.
# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
# C++ module components (P10)
#
#   aurora_core     core, i18n, system, animation
#   aurora_models   headless model, proxy and selection
#   aurora_ui       paint/theme/layout/widget/controls/model_view/app/dialog/
#                   document/resources + private domain partitions
#   aurora_network  HTTP/WebSocket
#   aurora_data     SQLite
#   aurora_media    audio/video
#   aurora_com      OLE/COM/ActiveX
#   aurora_webview  WebView2
#   aurora          compatibility facade: import aurora;
#
# Static builds get independent component libraries. Shared builds keep the
# single aurora.dll for C++ module ABI safety; component split is static-only
# in P10 phase 1.
# ---------------------------------------------------------------------------
set(AURORA_CORE_MODULES
    src/aurora.core.ixx
    src/core.ixx
    src/commands.ixx
    src/types.ixx
    src/error.ixx
    src/strings.ixx
    src/signal.ixx
    src/i18n.ixx
    src/system.ixx
    src/animation.ixx)
file(GLOB_RECURSE AURORA_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/system/*.cpp")
list(APPEND AURORA_CORE_SOURCES src/animation.cpp src/i18n.cpp)

file(GLOB AURORA_PRIVATE_MODULES CONFIGURE_DEPENDS "src/detail/*.ixx")
file(GLOB AURORA_MODEL_SOURCES CONFIGURE_DEPENDS "src/model_view/*.cpp")
set(AURORA_UI_MODULES
    src/aurora.ui.ixx
    src/events.ixx
    src/accessibility.ixx
    src/paint.ixx
    src/theme.ixx
    src/layout.ixx
    src/widget.ixx
    src/controls.ixx
    src/basic_controls.ixx
    src/text_controls.ixx
    src/advanced_controls.ixx
    src/containers.ixx
    src/application.ixx
    src/deployment.ixx
    src/printing.ixx
    src/model_view.ixx
    src/plugins.ixx
    src/app.ixx
    src/dialog.ixx
    src/document.ixx
    src/resources.ixx)
file(GLOB_RECURSE AURORA_UI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/paint/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/theme/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/layout/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/widgets/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/document/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/resources/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/detail/*.cpp")

set(AURORA_NETWORK_MODULES src/network.ixx)
file(GLOB_RECURSE AURORA_NETWORK_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/network/*.cpp")
set(AURORA_DATA_MODULES src/data.ixx)
file(GLOB_RECURSE AURORA_DATA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/data/*.cpp")
set(AURORA_MEDIA_MODULES src/media.ixx)
file(GLOB_RECURSE AURORA_MEDIA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/media/*.cpp")
set(AURORA_COM_MODULES src/com.ixx)
file(GLOB_RECURSE AURORA_COM_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/com/*.cpp")
set(AURORA_WEBVIEW_MODULES src/webview.ixx)
file(GLOB_RECURSE AURORA_WEBVIEW_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/webview/*.cpp")

set(AURORA_ALL_MODULE_FILES
    ${AURORA_CORE_MODULES} src/models.ixx ${AURORA_UI_MODULES}
    ${AURORA_NETWORK_MODULES} ${AURORA_DATA_MODULES} ${AURORA_MEDIA_MODULES}
    ${AURORA_COM_MODULES} ${AURORA_WEBVIEW_MODULES}
    src/aurora.ixx)
file(GLOB_RECURSE AURORA_IMPLEMENTATION_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(LENGTH AURORA_IMPLEMENTATION_SOURCES AURORA_IMPLEMENTATION_COUNT)
if(AURORA_IMPLEMENTATION_COUNT EQUAL 0)
    message(FATAL_ERROR "No module implementation units (.cpp) found under src/.")
endif()

if(AURORA_BUILD_SHARED OR AURORA_TOOLING_ONLY)
    # Monolithic target: shared DLL / clang tooling path.
    if(AURORA_BUILD_SHARED)
        add_library(aurora SHARED ${AURORA_IMPLEMENTATION_SOURCES})
        set_target_properties(aurora PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    else()
        add_library(aurora STATIC ${AURORA_IMPLEMENTATION_SOURCES})
    endif()
    add_library(Aurora::aurora ALIAS aurora)
    if(NOT AURORA_TOOLING_ONLY)
        target_sources(aurora PUBLIC FILE_SET CXX_MODULES FILES ${AURORA_ALL_MODULE_FILES})
        target_sources(aurora PRIVATE FILE_SET implementation TYPE CXX_MODULES FILES ${AURORA_PRIVATE_MODULES})
    endif()
    target_link_libraries(aurora PUBLIC aurora_build_options)
    target_compile_features(aurora PUBLIC cxx_std_23)
    aurora_apply_default_flags(aurora)
    target_link_libraries(aurora PUBLIC
        gdiplus user32 gdi32 ole32 oleaut32 uuid shell32 comdlg32 comctl32
        uxtheme dwmapi imm32 icu dwrite d2d1 d3d11 dxgi uiautomationcore
        windowscodecs winhttp ws2_32 winspool winmm vfw32 dbghelp msimg32)
    set(AURORA_WEBVIEW_TARGET aurora)
else()
    function(aurora_component target)
        cmake_parse_arguments(ARG "" "" "MODULES;SOURCES;LINKS" ${ARGN})
        add_library(${target} STATIC ${ARG_SOURCES})
        target_sources(${target} PUBLIC FILE_SET CXX_MODULES FILES ${ARG_MODULES})
        target_link_libraries(${target} PUBLIC aurora_build_options ${ARG_LINKS})
        target_compile_features(${target} PUBLIC cxx_std_23)
        aurora_apply_default_flags(${target})
        set_target_properties(${target} PROPERTIES
            CXX_SCAN_FOR_MODULES ON
            OUTPUT_NAME ${target})
    endfunction()

    aurora_component(aurora_core
        MODULES ${AURORA_CORE_MODULES}
        SOURCES ${AURORA_CORE_SOURCES}
        LINKS user32 gdi32 ole32 oleaut32 uuid shell32 comdlg32 comctl32
              uxtheme dwmapi imm32 winspool dbghelp)
    aurora_component(aurora_models
        MODULES src/models.ixx
        SOURCES ${AURORA_MODEL_SOURCES}
        LINKS aurora_core)
    set_target_properties(aurora_models PROPERTIES EXPORT_NAME models)
    add_library(Aurora::models ALIAS aurora_models)
    aurora_component(aurora_ui
        MODULES ${AURORA_UI_MODULES}
        SOURCES ${AURORA_UI_SOURCES}
        LINKS aurora_core aurora_models gdiplus user32 gdi32 ole32 oleaut32 uuid shell32
              comdlg32 comctl32 uxtheme dwmapi imm32 icu dwrite d2d1 d3d11 dxgi
              uiautomationcore windowscodecs winspool msimg32)
    target_sources(aurora_ui PRIVATE FILE_SET implementation TYPE CXX_MODULES FILES ${AURORA_PRIVATE_MODULES})
    aurora_component(aurora_network
        MODULES ${AURORA_NETWORK_MODULES}
        SOURCES ${AURORA_NETWORK_SOURCES}
        LINKS aurora_core winhttp ws2_32)
    aurora_component(aurora_data
        MODULES ${AURORA_DATA_MODULES}
        SOURCES ${AURORA_DATA_SOURCES}
        LINKS aurora_core)
    aurora_component(aurora_media
        MODULES ${AURORA_MEDIA_MODULES}
        SOURCES ${AURORA_MEDIA_SOURCES}
        LINKS aurora_ui winmm vfw32)
    aurora_component(aurora_com
        MODULES ${AURORA_COM_MODULES}
        SOURCES ${AURORA_COM_SOURCES}
        LINKS aurora_ui ole32 oleaut32 uuid shell32)
    aurora_component(aurora_webview
        MODULES ${AURORA_WEBVIEW_MODULES}
        SOURCES ${AURORA_WEBVIEW_SOURCES}
        LINKS aurora_ui ole32 oleaut32 uuid shell32)

    add_library(aurora STATIC)
    target_sources(aurora PUBLIC FILE_SET CXX_MODULES FILES src/aurora.ixx)
    target_link_libraries(aurora PUBLIC aurora_build_options
        aurora_core aurora_ui aurora_network aurora_data
        aurora_media aurora_com aurora_webview)
    target_compile_features(aurora PUBLIC cxx_std_23)
    aurora_apply_default_flags(aurora)
    set_target_properties(aurora PROPERTIES CXX_SCAN_FOR_MODULES ON OUTPUT_NAME aurora)

    add_library(Aurora::aurora ALIAS aurora)
    set_target_properties(aurora_core PROPERTIES EXPORT_NAME core)
    set_target_properties(aurora_ui PROPERTIES EXPORT_NAME ui)
    set_target_properties(aurora_network PROPERTIES EXPORT_NAME network)
    set_target_properties(aurora_data PROPERTIES EXPORT_NAME data)
    set_target_properties(aurora_media PROPERTIES EXPORT_NAME media)
    set_target_properties(aurora_com PROPERTIES EXPORT_NAME com)
    set_target_properties(aurora_webview PROPERTIES EXPORT_NAME webview)
    add_library(Aurora::core ALIAS aurora_core)
    add_library(Aurora::ui ALIAS aurora_ui)
    add_library(Aurora::network ALIAS aurora_network)
    add_library(Aurora::data ALIAS aurora_data)
    add_library(Aurora::media ALIAS aurora_media)
    add_library(Aurora::com ALIAS aurora_com)
    add_library(Aurora::webview ALIAS aurora_webview)
    set(AURORA_WEBVIEW_TARGET aurora_webview)
endif()

# Optional feature DLLs are delay-loaded in shared builds so aurora.dll can be
# loaded on machines without media/HTTP/diagnostics/WebView2 components.
if(AURORA_BUILD_SHARED)
    set(_aurora_delayload_dlls WINHTTP.dll WINMM.dll MSVFW32.dll dbghelp.dll)
    foreach(_dll IN LISTS _aurora_delayload_dlls)
        target_link_options(aurora PRIVATE "/DELAYLOAD:${_dll}")
    endforeach()
    target_link_libraries(aurora PRIVATE delayimp)
endif()

foreach(_target aurora aurora_core aurora_models aurora_ui aurora_network aurora_data
                 aurora_media aurora_com aurora_webview)
    if(TARGET ${_target})
        foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
            set_target_properties(${_target} PROPERTIES
                ARCHIVE_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/lib")
        endforeach()
    endif()
endforeach()
# Only webview.cpp uses the SDK. Never export the builder's include or link paths.
option(AURORA_ENABLE_WEBVIEW2 "Use WebView2 when the native SDK is available" ON)
set(AURORA_WEBVIEW2_ROOT "" CACHE PATH "WebView2 SDK native root (include/WebView2.h, x64)")
set(AURORA_WEBVIEW2_ENABLED OFF)
if(AURORA_ENABLE_WEBVIEW2 AND NOT AURORA_WEBVIEW2_ROOT)
    file(GLOB _aurora_webview2_nuget
        "$ENV{USERPROFILE}/.nuget/packages/microsoft.web.webview2/*/build/native")
    if(_aurora_webview2_nuget)
        list(SORT _aurora_webview2_nuget COMPARE NATURAL)
        list(GET _aurora_webview2_nuget -1 AURORA_WEBVIEW2_ROOT)
    endif()
endif()
if(AURORA_ENABLE_WEBVIEW2 AND AURORA_WEBVIEW2_ROOT)
    file(TO_CMAKE_PATH "${AURORA_WEBVIEW2_ROOT}" AURORA_WEBVIEW2_ROOT)
    set(AURORA_WEBVIEW2_INCLUDE_DIR "${AURORA_WEBVIEW2_ROOT}/include")
    set(AURORA_WEBVIEW2_LOADER_DLL "${AURORA_WEBVIEW2_ROOT}/x64/WebView2Loader.dll")
    if(EXISTS "${AURORA_WEBVIEW2_INCLUDE_DIR}/WebView2.h" AND EXISTS "${AURORA_WEBVIEW2_LOADER_DLL}")
        set(AURORA_WEBVIEW2_ENABLED ON)
        set_property(SOURCE src/webview/webview.cpp APPEND PROPERTY
            INCLUDE_DIRECTORIES "${AURORA_WEBVIEW2_INCLUDE_DIR}")
        set_property(SOURCE src/webview/webview.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS AURORA_HAS_WEBVIEW2=1)
        add_custom_command(TARGET ${AURORA_WEBVIEW_TARGET} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${AURORA_WEBVIEW2_LOADER_DLL}" "${CMAKE_BINARY_DIR}/bin/WebView2Loader.dll")
        install(FILES "${AURORA_WEBVIEW2_LOADER_DLL}" DESTINATION bin)
        message(STATUS "WebView2 SDK enabled: ${AURORA_WEBVIEW2_ROOT}")
    else()
        message(STATUS "WebView2 SDK root set but incomplete: ${AURORA_WEBVIEW2_ROOT}")
    endif()
endif()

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
    AURORA_VERSION_STRING="${AURORA_VERSION_STRING}"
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
    add_subdirectory(samples)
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

    if(AURORA_BUILD_SHARED OR AURORA_TOOLING_ONLY)
        set(AURORA_INSTALL_TARGETS aurora aurora_abi aurora_build_options)
    else()
        set(AURORA_INSTALL_TARGETS aurora aurora_core aurora_models aurora_ui aurora_network
            aurora_data aurora_media aurora_com aurora_webview aurora_abi
            aurora_build_options)
    endif()
    install(TARGETS ${AURORA_INSTALL_TARGETS}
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
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/Aurora")
endif()

message(STATUS "Aurora UI ${PROJECT_VERSION} (C++ modules)")
message(STATUS "  compiler  : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  generator : ${CMAKE_GENERATOR}")
message(STATUS "  build     : ${CMAKE_BUILD_TYPE}")
message(STATUS "  modules   : ${AURORA_ALL_MODULE_FILES}")

# ---------------------------------------------------------------------------
# Versioned, installable binary package (P0 deployment baseline).
# `cmake --build build --target package` produces a ZIP with libs, module
# interfaces and CMake package files.
# ---------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "AuroraUI")
set(CPACK_PACKAGE_VENDOR "Aurora UI")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Aurora UI - C++23 Windows UI toolkit (modules)")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "aurora-ui-${AURORA_VERSION_STRING}-win64")
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/package")
include(CPack)







































