# Aurora module architecture gate (P10 layered primary modules).
#
# Layers:
#   aurora.core     core / i18n / system / animation
#   aurora.models   headless model, proxy and selection
#   aurora.ui       events / paint / theme / layout / widget / controls /
#                   model_view / app / dialog / document / resources
#   aurora.network  HTTP/WebSocket
#   aurora.data     SQLite
#   aurora.media    audio/video
#   aurora.com      OLE/COM/ActiveX
#   aurora.webview  WebView2
#   aurora          compatibility facade (`import aurora;`)
#   aurora.abi      stable C ABI
#
# The gate enforces module declarations, implementation ownership, no textual
# headers, and the service/UI dependency direction.

if(NOT DEFINED AURORA_SOURCE_DIR)
    message(FATAL_ERROR "AURORA_SOURCE_DIR is required")
endif()

file(GLOB_RECURSE hpp_files
    "${AURORA_SOURCE_DIR}/src/*.hpp"
    "${AURORA_SOURCE_DIR}/src/**/*.hpp"
    "${AURORA_SOURCE_DIR}/include/*.hpp"
    "${AURORA_SOURCE_DIR}/include/**/*.hpp")
if(hpp_files)
    message(FATAL_ERROR "no .hpp files are allowed (found: ${hpp_files})")
endif()
file(GLOB_RECURSE legacy_modules "${AURORA_SOURCE_DIR}/src/*.cppm")
if(legacy_modules)
    message(FATAL_ERROR "module interfaces must use .ixx, found: ${legacy_modules}")
endif()

file(GLOB_RECURSE module_files "${AURORA_SOURCE_DIR}/src/*.ixx")
list(LENGTH module_files module_count)
if(module_count EQUAL 0)
    message(FATAL_ERROR "no module interface (.ixx) found under src/")
endif()

set(primary_modules
    aurora.core aurora.models aurora.ui aurora.network aurora.data aurora.media
    aurora.com aurora.webview)
set(found_primaries "")
set(found_facade FALSE)
set(found_abi FALSE)
set(partition_count 0)

foreach(module_file IN LISTS module_files)
    file(READ "${module_file}" iface)
    if(iface MATCHES "export module aurora;")
        set(found_facade TRUE)
        if(NOT iface MATCHES "export import aurora\\.(core|models|ui|network|data|media|com|webview);")
            message(FATAL_ERROR "facade ${module_file} must re-export primary modules")
        endif()
        if(iface MATCHES "#[ \t]*include[ \t]*<windows")
            message(FATAL_ERROR "facade must not include <windows.h>: ${module_file}")
        endif()
    elseif(iface MATCHES "export module aurora\\.abi;")
        set(found_abi TRUE)
        if(iface MATCHES "#[ \t]*include[ \t]*<windows")
            message(FATAL_ERROR "ABI interface must remain platform-neutral: ${module_file}")
        endif()
    elseif(iface MATCHES "export module aurora\\.(core|models|ui|network|data|media|com|webview);")
        string(REGEX REPLACE ".*export module (aurora\\.[a-z]+);.*" "\\1" _primary "${iface}")
        list(APPEND found_primaries "${_primary}")
        if(iface MATCHES "#[ \t]*include[ \t]*<windows")
            message(FATAL_ERROR "primary module must not include <windows.h>: ${module_file}")
        endif()
    elseif(iface MATCHES "export module aurora\\.(core|ui):[A-Za-z0-9_]+;")
        math(EXPR partition_count "${partition_count} + 1")
        if(iface MATCHES "#[ \t]*include[ \t]*<windows" AND NOT module_file MATCHES "/src/detail/[^/]+\\.ixx$")
            message(FATAL_ERROR "public partition must not include <windows.h>: ${module_file}")
        endif()
    else()
        message(FATAL_ERROR "unexpected .ixx module unit: ${module_file}")
    endif()
    if(NOT iface MATCHES "(^|\n)import std;")
        message(FATAL_ERROR "module unit ${module_file} must use `import std;`")
    endif()
    if(iface MATCHES "#[ \t]*include[ \t]*[<\"](aurora/|include/aurora/)")
        message(FATAL_ERROR "module unit must not include textual aurora headers: ${module_file}")
    endif()
endforeach()

if(NOT found_facade)
    message(FATAL_ERROR "no facade `export module aurora;` found")
endif()
if(NOT found_abi)
    message(FATAL_ERROR "no `export module aurora.abi;` found")
endif()
foreach(primary IN LISTS primary_modules)
    list(FIND found_primaries "${primary}" _idx)
    if(_idx EQUAL -1)
        message(FATAL_ERROR "missing primary module: ${primary}")
    endif()
endforeach()
if(partition_count EQUAL 0)
    message(FATAL_ERROR "no layered module partitions found")
endif()

# Service/UI dependency direction: network/data must not import UI; UI must not
# import optional services.
foreach(module_file IN LISTS module_files)
    file(READ "${module_file}" iface)
    if(iface MATCHES "export module aurora\\.(core|ui):")
        if(iface MATCHES "import aurora\\.(network|data|media|com|webview);")
            message(FATAL_ERROR "UI/core partition must not import optional services: ${module_file}")
        endif()
    endif()
    if(iface MATCHES "export module aurora\\.(network|data);")
        if(iface MATCHES "import aurora\\.ui;")
            message(FATAL_ERROR "headless service must not import aurora.ui: ${module_file}")
        endif()
    endif()
endforeach()

# Implementation units must belong to a concrete module (never the facade).
file(GLOB_RECURSE implementation_files "${AURORA_SOURCE_DIR}/src/*.cpp")
list(LENGTH implementation_files implementation_count)
if(implementation_count EQUAL 0)
    message(FATAL_ERROR "no module implementation units found")
endif()
foreach(impl_file IN LISTS implementation_files)
    file(READ "${impl_file}" impl)
    if(NOT impl MATCHES "(^|\n)module aurora\\.(core|models|ui|network|data|media|com|webview);")
        message(FATAL_ERROR "implementation unit must declare a concrete module: ${impl_file}")
    endif()
    if(impl MATCHES "(^|\n)module aurora;")
        message(FATAL_ERROR "facade has no implementation units: ${impl_file}")
    endif()
    if(impl MATCHES "#[ \t]*include[ \t]*[<\"](aurora/|include/aurora/)")
        message(FATAL_ERROR "implementation unit must not include textual aurora headers: ${impl_file}")
    endif()
endforeach()
