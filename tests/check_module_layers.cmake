# Module layering gate, run by CTest.
#
# Enforces the dependency direction documented in docs/01:
#
#   foundation (core/paint/theme/detail) -> nothing UI-specific
#   layout                              -> widget forward declarations only
#   widgets + app                       -> may use every lower layer
#
# Public headers must never include <windows.h>/<gdiplus.h>: the Win32 boundary
# lives in src/detail/native.hpp.
if(NOT DEFINED AURORA_SOURCE_DIR)
    message(FATAL_ERROR "AURORA_SOURCE_DIR is required")
endif()

set_property(GLOBAL PROPERTY AURORA_LAYER_VIOLATIONS "")

function(aurora_scan_files description forbidden_regex)
    set(files ${ARGN})
    foreach(file IN LISTS files)
        file(STRINGS "${file}" include_lines REGEX "^[ \t]*#[ \t]*include")
        foreach(line IN LISTS include_lines)
            if(line MATCHES "${forbidden_regex}")
                file(RELATIVE_PATH relative "${AURORA_SOURCE_DIR}" "${file}")
                set_property(GLOBAL APPEND PROPERTY AURORA_LAYER_VIOLATIONS
                    "[${description}] ${relative}: ${line}")
            endif()
        endforeach()
    endforeach()
endfunction()

file(GLOB_RECURSE foundation_sources
    "${AURORA_SOURCE_DIR}/src/core/*.cpp"
    "${AURORA_SOURCE_DIR}/src/paint/*.cpp"
    "${AURORA_SOURCE_DIR}/src/theme/*.cpp"
    "${AURORA_SOURCE_DIR}/src/detail/*.cpp")
file(GLOB_RECURSE foundation_public_headers
    "${AURORA_SOURCE_DIR}/include/aurora/core/*.hpp"
    "${AURORA_SOURCE_DIR}/include/aurora/paint/*.hpp"
    "${AURORA_SOURCE_DIR}/include/aurora/theme/*.hpp")
file(GLOB_RECURSE layout_sources "${AURORA_SOURCE_DIR}/src/layout/*.cpp")
file(GLOB_RECURSE layout_public_headers "${AURORA_SOURCE_DIR}/include/aurora/layout/*.hpp")
file(GLOB_RECURSE all_public_headers "${AURORA_SOURCE_DIR}/include/aurora/*.hpp")

aurora_scan_files("foundation source" "#include[ \t]*[<\"]aurora/(app|layout|widgets)/"
    ${foundation_sources})
aurora_scan_files("foundation public header" "#include[ \t]*[<\"]aurora/(app|layout|widgets)/"
    ${foundation_public_headers})
aurora_scan_files("public header must not expose Win32/GDI+"
    "#include[ \t]*[<\"](windows|windowsx|gdiplus|gdiplusinit)\\.h[>\"]"
    ${all_public_headers})
aurora_scan_files("layout source must not depend on app"
    "#include[ \t]*[<\"]aurora/app/" ${layout_sources})
aurora_scan_files("layout public header must not depend on app/widgets"
    "#include[ \t]*[<\"]aurora/(app|widgets)/" ${layout_public_headers})

get_property(violations GLOBAL PROPERTY AURORA_LAYER_VIOLATIONS)
if(violations)
    string(REPLACE ";" "\n  " formatted "${violations}")
    message(FATAL_ERROR "Aurora module layering violations:\n  ${formatted}")
endif()

message(STATUS "Aurora module layers OK (foundation -> layout -> widgets/app)")
