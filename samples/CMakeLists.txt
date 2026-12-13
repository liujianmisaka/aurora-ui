# Optional sample applications and experiments.
#
# These are built for development, visual review and smoke tests, but they are
# not part of the installed library package and not part of library-gate.ps1.
aurora_add_gui_example(gallery apps/gallery/main.cpp)
target_compile_definitions(gallery PRIVATE AURORA_GALLERY_VERSION="${AURORA_VERSION_STRING}")
aurora_add_gui_example(sticky_notes apps/sticky_notes/main.cpp)
aurora_add_console_example(designer_preview apps/designer_preview/main.cpp)
aurora_add_console_example(designer_editor apps/designer_editor/main.cpp)
# Localized MSVC /showIncludes output is not recognized by all Ninja versions.
file(GLOB designer_parts CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/apps/designer_editor/*.inc")
set(preview_data "${CMAKE_CURRENT_SOURCE_DIR}/apps/designer_preview/preview_data.inc")
set_property(SOURCE apps/designer_editor/main.cpp APPEND PROPERTY OBJECT_DEPENDS
    "${designer_parts};${preview_data}")
set_property(SOURCE apps/designer_preview/main.cpp APPEND PROPERTY OBJECT_DEPENDS "${preview_data}")
aurora_add_console_example(d2d_compositor experimental/d2d_compositor/main.cpp)

# P8 plugin SDK sample: a DLL with only the stable C entry point.
add_library(aurora_sample_plugin SHARED experimental/plugin_demo/plugin.cpp)
target_compile_features(aurora_sample_plugin PRIVATE cxx_std_23)
set_target_properties(aurora_sample_plugin PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    PREFIX "")
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(aurora_sample_plugin PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
endforeach()

aurora_add_console_example(device_manager apps/device_manager/main.cpp)

target_sources(device_manager PRIVATE FILE_SET CXX_MODULES FILES
    apps/device_manager/fleet.ixx
    apps/device_manager/reads.ixx
    apps/device_manager/refresh.ixx
    apps/device_manager/alerts.ixx
    apps/device_manager/panel.ixx
    apps/device_manager/dynamic.ixx)
