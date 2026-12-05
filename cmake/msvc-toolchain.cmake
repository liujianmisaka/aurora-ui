# CMake toolchain: Ninja + MSVC x64, with import std support.
#
# CMake's Visual Studio generator cannot build the std module, so the real
# build uses Ninja + cl.exe. This file discovers Visual Studio + the Windows SDK
# directly and passes include/library search paths explicitly, so `cmake --build`
# works from a normal shell (Ninja does not inherit configure-time env changes).

if(NOT WIN32)
    message(FATAL_ERROR "The MSVC toolchain requires Windows.")
endif()
if(NOT CMAKE_GENERATOR STREQUAL "Ninja")
    message(FATAL_ERROR "The MSVC toolchain requires the Ninja generator.")
endif()

get_property(_aurora_toolchain_initialized GLOBAL PROPERTY AURORA_MSVC_TOOLCHAIN_INITIALIZED)
if(_aurora_toolchain_initialized)
    return()
endif()
set_property(GLOBAL PROPERTY AURORA_MSVC_TOOLCHAIN_INITIALIZED TRUE)

# --- Visual Studio installation -------------------------------------------------
set(_vswhere "C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe")
set(_vs_root "")
if(EXISTS "${_vswhere}")
    execute_process(
        COMMAND "${_vswhere}" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64
                -property installationPath
        OUTPUT_VARIABLE _vs_root
        OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
if(NOT _vs_root)
    foreach(_candidate "C:/Program Files/Microsoft Visual Studio/2022/Professional"
                      "C:/Program Files/Microsoft Visual Studio/2022/Community"
                      "C:/Program Files/Microsoft Visual Studio/18/Professional"
                      "C:/Program Files/Microsoft Visual Studio/18/Community")
        if(EXISTS "${_candidate}/VC/Tools/MSVC")
            set(_vs_root "${_candidate}")
            break()
        endif()
    endforeach()
endif()
if(NOT _vs_root OR NOT EXISTS "${_vs_root}/VC/Tools/MSVC")
    message(FATAL_ERROR "Visual Studio with the C++ workload was not found. "
                        "Install 'Desktop development with C++'.")
endif()
file(TO_CMAKE_PATH "${_vs_root}" _vs_root)

# --- MSVC toolset (latest) ------------------------------------------------------
file(GLOB _msvc_toolsets "${_vs_root}/VC/Tools/MSVC/*")
list(SORT _msvc_toolsets COMPARE NATURAL ORDER DESCENDING)
set(_msvc_root "")
set(_msvc_bin "")
foreach(_toolset IN LISTS _msvc_toolsets)
    if(EXISTS "${_toolset}/bin/Hostx64/x64/cl.exe")
        set(_msvc_root "${_toolset}")
        set(_msvc_bin "${_toolset}/bin/Hostx64/x64")
        break()
    endif()
endforeach()
if(NOT _msvc_root)
    message(FATAL_ERROR "No x64 MSVC toolset found under ${_vs_root}/VC/Tools/MSVC.")
endif()

# --- Windows SDK (latest complete include set) ----------------------------------
set(_sdk_root "C:/Program Files (x86)/Windows Kits/10")
if(NOT EXISTS "${_sdk_root}/Include")
    message(FATAL_ERROR "Windows 10/11 SDK was not found at ${_sdk_root}.")
endif()
file(GLOB _sdk_include_versions "${_sdk_root}/Include/*")
list(SORT _sdk_include_versions COMPARE NATURAL ORDER DESCENDING)
set(_sdk_version "")
foreach(_version IN LISTS _sdk_include_versions)
    if(EXISTS "${_version}/um/Windows.h" AND EXISTS "${_version}/ucrt/stdio.h")
        set(_sdk_version "${_version}")
        break()
    endif()
endforeach()
if(NOT _sdk_version)
    message(FATAL_ERROR "No complete Windows SDK include set found under ${_sdk_root}/Include.")
endif()
get_filename_component(_sdk_version_name "${_sdk_version}" NAME)
set(_sdk_lib_root "${_sdk_root}/Lib/${_sdk_version_name}")
set(_sdk_bin "${_sdk_root}/bin/${_sdk_version_name}/x64")
if(NOT EXISTS "${_sdk_bin}/rc.exe")
    set(_sdk_bin "${_sdk_root}/bin/x64")
endif()
if(NOT EXISTS "${_sdk_bin}/rc.exe")
    message(FATAL_ERROR "rc.exe was not found under ${_sdk_root}/bin.")
endif()

# --- Include and library directories --------------------------------------------
set(_include_dirs
    "${_msvc_root}/include"
    "${_sdk_version}/ucrt"
    "${_sdk_version}/um"
    "${_sdk_version}/shared"
    "${_sdk_version}/winrt"
    "${_sdk_version}/cppwinrt")
set(_lib_dirs
    "${_msvc_root}/lib/x64"
    "${_sdk_lib_root}/ucrt/x64"
    "${_sdk_lib_root}/um/x64")

# `AURORA_TOOLCHAIN=clang` is used by the IntelliSense/compile_commands preset:
# clang-cl is only configured, never built, and produces compile_commands.json
# for clangd. The real build uses the default MSVC toolchain.
set(AURORA_TOOLCHAIN "msvc" CACHE STRING "msvc or clang (compile_commands)")
set(CMAKE_CXX_COMPILER "" CACHE FILEPATH "C++ compiler" FORCE)
set(CMAKE_C_COMPILER "" CACHE FILEPATH "C compiler" FORCE)

if(AURORA_TOOLCHAIN STREQUAL "clang")
    find_program(AURORA_CLANG_CL NAMES clang-cl.exe clang-cl)
    if(NOT AURORA_CLANG_CL)
        message(FATAL_ERROR "clang-cl.exe was not found in PATH (needed by the compile_commands preset).")
    endif()
    set(CMAKE_CXX_COMPILER "${AURORA_CLANG_CL}" CACHE FILEPATH "clang-cl compiler" FORCE)
    set(CMAKE_C_COMPILER "${AURORA_CLANG_CL}" CACHE FILEPATH "clang-cl compiler" FORCE)
else()
    set(CMAKE_CXX_COMPILER "${_msvc_bin}/cl.exe" CACHE FILEPATH "MSVC x64 compiler" FORCE)
    set(CMAKE_C_COMPILER "${_msvc_bin}/cl.exe" CACHE FILEPATH "MSVC x64 compiler" FORCE)
endif()
set(CMAKE_MT "${_sdk_bin}/mt.exe" CACHE FILEPATH "Windows SDK mt.exe" FORCE)
set(CMAKE_RC_COMPILER "${_sdk_bin}/rc.exe" CACHE FILEPATH "Windows SDK rc.exe" FORCE)

set(ENV{PATH} "${_msvc_bin};${_sdk_bin};$ENV{PATH}")
set(ENV{VCToolsInstallDir} "${_msvc_root}/")

# Ninja build processes do not inherit configure-time env changes. Pass the
# search paths as compiler/linker flags, which also keeps clangd/compile_commands
# self-contained.
set(_aurora_compile_flags "")
foreach(_dir IN LISTS _include_dirs)
    string(APPEND _aurora_compile_flags " /I\"${_dir}\"")
endforeach()
set(CMAKE_CXX_FLAGS_INIT "${CMAKE_CXX_FLAGS_INIT}${_aurora_compile_flags}")
set(CMAKE_C_FLAGS_INIT "${CMAKE_C_FLAGS_INIT}${_aurora_compile_flags}")

set(_aurora_link_flags "")
foreach(_dir IN LISTS _lib_dirs)
    string(APPEND _aurora_link_flags " /LIBPATH:\"${_dir}\"")
endforeach()
set(CMAKE_EXE_LINKER_FLAGS_INIT "${CMAKE_EXE_LINKER_FLAGS_INIT}${_aurora_link_flags}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${CMAKE_SHARED_LINKER_FLAGS_INIT}${_aurora_link_flags}")

message(STATUS "Aurora toolchain: ${AURORA_TOOLCHAIN}; MSVC ${_msvc_root} (SDK ${_sdk_version_name})")
