cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(AuroraDeviceManager LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora 0.8.0 CONFIG REQUIRED COMPONENTS core ui)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/support/controls.cmake")
    include(support/controls.cmake)
else()
    include(../support/controls.cmake)
endif()
set(manager_sources main.cpp domain/catalog.cpp storage/store.cpp windows/workspace.cpp windows/dialogs.cpp tests/scenarios.cpp tests/rules.cpp)
add_executable(DeviceManager ${manager_sources})
# A localized cl.exe can print /showIncludes lines that Ninja fails to recognize.
# Track our shared type definitions explicitly to avoid stale object layouts.
set_property(SOURCE ${manager_sources} APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/domain/catalog.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/models/directory.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/windows/workspace.hpp")
target_compile_options(DeviceManager PRIVATE /source-charset:utf-8 /execution-charset:utf-8)
target_link_libraries(DeviceManager PRIVATE device_app windowsapp)
device_deploy(DeviceManager)
add_custom_command(OUTPUT schema/gauge.aurora.schema schema/endpointeditor.aurora.schema schema/statusindicator.aurora.schema
    COMMAND DeviceManager --export-schema DEPENDS DeviceManager
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(DeviceManager_schema DEPENDS schema/gauge.aurora.schema schema/endpointeditor.aurora.schema schema/statusindicator.aurora.schema)
foreach(name IN ITEMS main device group settings about)
    set(form "${CMAKE_CURRENT_SOURCE_DIR}/forms/${name}.aurora.ui")
    set(validation "")
    if(AURORA_RESOURCE_COMPILER)
        set(validation COMMAND "${AURORA_RESOURCE_COMPILER}" --validate "${form}" --schema-dir "${CMAKE_CURRENT_BINARY_DIR}/schema")
    endif()
    add_custom_target(deploy_${name} ALL
        ${validation}
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:DeviceManager>/resources"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${form}" "$<TARGET_FILE_DIR:DeviceManager>/resources/${name}.aurora.ui"
        DEPENDS DeviceManager_schema VERBATIM)
endforeach()
