# MSVC toolchain bootstrap for the Ninja generator.
#
# `cmake --preset debug` can be run from a normal PowerShell/cmd shell: this
# toolchain file loads the x64 MSVC environment from vcvars64.bat, so cl.exe,
# link.exe and the Windows SDK are available without opening a Developer
# Command Prompt first.
if(NOT WIN32)
    message(FATAL_ERROR "The MSVC toolchain requires Windows.")
endif()

set(AURORA_MSVC_VCVARS
    "C:/Program Files/Microsoft Visual Studio/2022/Professional/VC/Auxiliary/Build/vcvars64.bat"
    CACHE FILEPATH "Visual Studio x64 developer environment script")

if(NOT EXISTS "${AURORA_MSVC_VCVARS}")
    set(_vswhere "C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe")
    if(EXISTS "${_vswhere}")
        execute_process(
            COMMAND "${_vswhere}" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64
                    -property installationPath
            OUTPUT_VARIABLE _vs_install
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        if(EXISTS "${_vs_install}/VC/Auxiliary/Build/vcvars64.bat")
            set(AURORA_MSVC_VCVARS "${_vs_install}/VC/Auxiliary/Build/vcvars64.bat" CACHE FILEPATH "" FORCE)
        endif()
    endif()
endif()

if(NOT EXISTS "${AURORA_MSVC_VCVARS}")
    message(FATAL_ERROR "Cannot find vcvars64.bat. Set -DAURORA_MSVC_VCVARS=<path>.")
endif()

message(STATUS "Loading MSVC environment from ${AURORA_MSVC_VCVARS}")
file(TO_NATIVE_PATH "${AURORA_MSVC_VCVARS}" _aurora_msvc_vcvars_native)
set(_aurora_msvc_script "${CMAKE_BINARY_DIR}/aurora-msvc-env.bat")
file(WRITE "${_aurora_msvc_script}"
    "@echo off\r\ncall \"${_aurora_msvc_vcvars_native}\" >nul 2>&1\r\nset\r\n")
file(TO_NATIVE_PATH "${_aurora_msvc_script}" _aurora_msvc_script_native)
execute_process(
    COMMAND "C:/Windows/System32/cmd.exe" /c "${_aurora_msvc_script_native}"
    OUTPUT_VARIABLE _aurora_msvc_env
    ERROR_VARIABLE _aurora_msvc_err
    RESULT_VARIABLE _aurora_msvc_result)
if(NOT _aurora_msvc_result EQUAL 0)
    message(FATAL_ERROR "vcvars64.bat failed (${_aurora_msvc_result})\nstdout:\n${_aurora_msvc_env}\nstderr:\n${_aurora_msvc_err}")
endif()

string(REPLACE "\r\n" "\n" _aurora_msvc_env "${_aurora_msvc_env}")
string(REPLACE "\n" ";" _aurora_msvc_env "${_aurora_msvc_env}")
foreach(_line IN LISTS _aurora_msvc_env)
    if(_line MATCHES "^([^=]+)=(.*)$")
        set(ENV{${CMAKE_MATCH_1}} "${CMAKE_MATCH_2}")
    endif()
endforeach()

if(NOT DEFINED ENV{VCToolsInstallDir})
    message(FATAL_ERROR "vcvars64.bat did not set VCToolsInstallDir.")
endif()
set(CMAKE_CXX_COMPILER "${VCToolsInstallDir}/bin/Hostx64/x64/cl.exe")
set(CMAKE_CXX_COMPILER "${CMAKE_CXX_COMPILER}" CACHE FILEPATH "MSVC x64 compiler" FORCE)
set(CMAKE_C_COMPILER "${VCToolsInstallDir}/bin/Hostx64/x64/cl.exe" CACHE FILEPATH "MSVC x64 compiler" FORCE)
