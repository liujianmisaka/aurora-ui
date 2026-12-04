# Public module facade check.
#
# GCC 16.2 MinGW cannot compile Win32 implementation units as module units
# (`import std;` conflicts with <windows.h>), so the implementation stays in
# traditional TUs and the public module re-exports the global-module API. That
# is still a real, importable C++ module for consumers; these checks keep it
# honest:
#   - the umbrella module must exist;
#   - it must include the public umbrella header in the global module fragment;
#   - it must re-export the API through `using` declarations (module facade);
#   - module sources must never include <windows.h>.

if(NOT DEFINED AURORA_SOURCE_DIR)
    message(FATAL_ERROR "AURORA_SOURCE_DIR is required")
endif()

set(module_file "${AURORA_SOURCE_DIR}/modules/aurora.cppm")
if(NOT EXISTS "${module_file}")
    message(FATAL_ERROR "missing public module: ${module_file}")
endif()
file(READ "${module_file}" text)

if(NOT text MATCHES "#include \"aurora/aurora.hpp\"")
    message(FATAL_ERROR "aurora.cppm must include the public umbrella in its global module fragment")
endif()
if(NOT text MATCHES "export module aurora;")
    message(FATAL_ERROR "aurora.cppm must declare `export module aurora;`")
endif()
if(NOT text MATCHES "export namespace aurora")
    message(FATAL_ERROR "aurora.cppm must export the aurora namespace facade")
endif()
if(NOT text MATCHES "using ::aurora::Widget;")
    message(FATAL_ERROR "aurora.cppm is missing the Widget export")
endif()
if(text MATCHES "#[ \t]*include[ \t]*<windows")
    message(FATAL_ERROR "public module must not include <windows.h>")
endif()

# Implementation may legitimately include the public headers, but no module
# interface may include a textual aurora header outside the GMF umbrella.
file(GLOB module_sources "${AURORA_SOURCE_DIR}/modules/*.cppm")
foreach(source IN LISTS module_sources)
    file(READ "${source}" body)
    string(REGEX MATCHALL "#[ \t]*include[ \t]*\"aurora/[^\"]+\"" includes "${body}")
    if(includes)
        list(LENGTH includes count)
        if(count GREATER 1)
            message(FATAL_ERROR "module ${source} includes too many textual aurora headers: ${includes}")
        endif()
    endif()
endforeach()

message(STATUS "public module facade ok: import aurora")
