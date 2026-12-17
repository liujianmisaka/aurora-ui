cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(DeviceDirectory LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora 0.8.0 CONFIG REQUIRED COMPONENTS core ui)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/support/controls.cmake")
    include(support/controls.cmake)
else()
    include(../support/controls.cmake)
endif()
add_executable(devices main.cpp)
target_link_libraries(devices PRIVATE device_app)
device_deploy(devices)
add_custom_command(OUTPUT schema/gauge.aurora.schema schema/endpointeditor.aurora.schema schema/statusindicator.aurora.schema
    COMMAND devices --export-schema DEPENDS devices
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(devices_schema DEPENDS schema/gauge.aurora.schema schema/endpointeditor.aurora.schema schema/statusindicator.aurora.schema)
foreach(name IN ITEMS main edit)
    set(form "${CMAKE_CURRENT_SOURCE_DIR}/${name}.aurora.ui")
    set(validation "")
    if(AURORA_RESOURCE_COMPILER)
        set(validation COMMAND "${AURORA_RESOURCE_COMPILER}" --validate "${form}" --schema-dir "${CMAKE_CURRENT_BINARY_DIR}/schema")
    endif()
    add_custom_target(deploy_${name} ALL
        ${validation}
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:devices>/resources"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${form}" "$<TARGET_FILE_DIR:devices>/resources/${name}.aurora.ui"
        DEPENDS devices_schema VERBATIM)
endforeach()
aurora_project_resources(devices deploy_main deploy_edit devices_resources)
