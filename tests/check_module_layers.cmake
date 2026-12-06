# Real C++ module architecture gate (Ninja + MSVC, import std).
#
# Naming convention enforced here:
#   - module interface files use `.ixx`  (src/**/*.ixx)
#   - module implementation files use `.cpp` (src/**/*.cpp)
# CMake collects both sets by suffix, not by hard-coded file names.
#
# The library is one exported module `aurora` built from layered partitions:
#   - src/aurora.ixx        primary interface: export module aurora + export import :...
#   - src/*.ixx             public partitions and the private `:internal` partition
#   - src/**/*.cpp          module implementation units (`module aurora; import std;`)
# Consumers use `import std; import aurora;`.
#
# Checks:
#   - one or more `.ixx` interfaces; at least one exports `export module aurora;` and all use `import std;`,
#     an export block, and no textual aurora/windows includes;
#   - no legacy `.cppm` module files;
#   - every `.cpp` implementation unit declares `module aurora;`, imports std,
#     keeps platform includes in the GMF, and never includes textual aurora
#     headers.

if(NOT DEFINED AURORA_SOURCE_DIR)
    message(FATAL_ERROR "AURORA_SOURCE_DIR is required")
endif()

# No textual headers are allowed: the public API is modules-only and internal
# implementation helpers live in the private partition src/internal.ixx.
file(GLOB_RECURSE hpp_files
    "${AURORA_SOURCE_DIR}/src/*.hpp"
    "${AURORA_SOURCE_DIR}/src/**/*.hpp"
    "${AURORA_SOURCE_DIR}/include/*.hpp"
    "${AURORA_SOURCE_DIR}/include/**/*.hpp")
if(hpp_files)
    message(FATAL_ERROR "no .hpp files are allowed (found: ${hpp_files})")
endif()
file(GLOB_RECURSE module_files "${AURORA_SOURCE_DIR}/src/*.ixx")
list(LENGTH module_files module_count)
if(module_count EQUAL 0)
    message(FATAL_ERROR "no module interface (.ixx) found under src/")
endif()
set(primary_interface FALSE)
set(abi_interface FALSE)
set(partition_count 0)
foreach(module_file IN LISTS module_files)
    file(READ "${module_file}" iface)
    if(iface MATCHES "export module aurora;")
        set(primary_interface TRUE)
        if(NOT iface MATCHES "export import :[A-Za-z0-9_]+;")
            message(FATAL_ERROR "primary interface ${module_file} must re-export module partitions")
        endif()
        if(iface MATCHES "#[ \t]*include[ \t]*<windows")
            message(FATAL_ERROR "primary interface must not include <windows.h>: ${module_file}")
        endif()
    elseif(iface MATCHES "export module aurora\\.abi;")
        set(abi_interface TRUE)
        if(iface MATCHES "#[ \t]*include[ \t]*<windows")
            message(FATAL_ERROR "ABI interface must remain platform-neutral: ${module_file}")
        endif()
    elseif(NOT iface MATCHES "export module aurora:[A-Za-z0-9_]+;")
        message(FATAL_ERROR "unexpected .ixx module unit (expected aurora, aurora.abi or aurora:partition): ${module_file}")
    endif()
    if(NOT iface MATCHES "(^|\n)import std;")
        message(FATAL_ERROR "module unit ${module_file} must use `import std;`")
    endif()
    if(iface MATCHES "internal/std_prelude")
        message(FATAL_ERROR "std_prelude must not be used after moving to import std: ${module_file}")
    endif()
    if(iface MATCHES "#[ \t]*include[ \t]*[<\"](aurora/|include/aurora/)")
        message(FATAL_ERROR "module unit must not include textual aurora headers: ${module_file}")
    endif()
endforeach()
if(NOT primary_interface)
    message(FATAL_ERROR "no .ixx interface declares `export module aurora;`; found: ${module_files}")
endif()

file(GLOB_RECURSE legacy_modules "${AURORA_SOURCE_DIR}/src/*.cppm")
if(legacy_modules)
    message(FATAL_ERROR "module interfaces must use .ixx, found: ${legacy_modules}")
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

message(STATUS "module gate ok: ${module_count} .ixx units (primary + private partitions), ${impl_count} .cpp implementation units (import std)")







