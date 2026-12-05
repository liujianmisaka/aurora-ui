# Real C++ module architecture gate (Ninja + MSVC, import std).
#
# The library is one exported module `aurora`:
#   - src/aurora.cppm       module interface: declarations + `import std;`
#   - src/**/*.cpp          module implementation units (`module aurora; import std;`)
# Consumers use `import std; import aurora;`.
#
# Checks:
#   - interface declares `export module aurora;`, imports std, exports API, and
#     has no textual aurora/windows includes;
#   - every implementation unit declares `module aurora;`, imports std, keeps
#     platform includes in the GMF, and never includes textual aurora headers.

if(NOT DEFINED AURORA_SOURCE_DIR)
    message(FATAL_ERROR "AURORA_SOURCE_DIR is required")
endif()

set(module_file "${AURORA_SOURCE_DIR}/src/aurora.cppm")
if(NOT EXISTS "${module_file}")
    message(FATAL_ERROR "missing module interface: ${module_file}")
endif()
file(READ "${module_file}" iface)

if(NOT iface MATCHES "export module aurora;")
    message(FATAL_ERROR "src/aurora.cppm must declare `export module aurora;`")
endif()
if(NOT iface MATCHES "(^|\n)import std;")
    message(FATAL_ERROR "src/aurora.cppm must use `import std;`")
endif()
if(NOT iface MATCHES "export \\{")
    message(FATAL_ERROR "src/aurora.cppm must contain an export block")
endif()
if(iface MATCHES "internal/std_prelude")
    message(FATAL_ERROR "std_prelude must not be used after moving to import std")
endif()
if(iface MATCHES "#[ \t]*include[ \t]*[<\"](aurora/|include/aurora/)")
    message(FATAL_ERROR "module interface must not include textual aurora headers")
endif()
if(iface MATCHES "#[ \t]*include[ \t]*<windows")
    message(FATAL_ERROR "module interface must not include <windows.h>")
endif()

file(GLOB_RECURSE impls "${AURORA_SOURCE_DIR}/src/*.cpp")
list(LENGTH impls impl_count)
if(impl_count LESS 30)
    message(FATAL_ERROR "expected at least 30 module implementation units, found ${impl_count}")
endif()
foreach(source IN LISTS impls)
    file(READ "${source}" body)
    if(NOT body MATCHES "(^|\n)module aurora;")
        message(FATAL_ERROR "not a module implementation unit: ${source}")
    endif()
    if(NOT body MATCHES "(^|\n)import std;")
        message(FATAL_ERROR "implementation unit must `import std;`: ${source}")
    endif()
    if(body MATCHES "#[ \t]*include[ \t]*[<\"](aurora/|include/aurora/)")
        message(FATAL_ERROR "implementation unit includes textual aurora headers: ${source}")
    endif()
    string(FIND "${body}" "module aurora;" module_pos)
    string(SUBSTRING "${body}" 0 ${module_pos} gmf)
    if(body MATCHES "#[ \t]*include[ \t]*<windows" AND NOT gmf MATCHES "windows")
        message(FATAL_ERROR "platform include after module declaration: ${source}")
    endif()
endforeach()

message(STATUS "module gate ok: 1 interface, ${impl_count} implementation units (import std)")
