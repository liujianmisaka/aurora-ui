cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(DeviceSettings LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora 0.8.0 CONFIG REQUIRED COMPONENTS core ui)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/support/controls.cmake")
    include(support/controls.cmake)
else()
    include(../support/controls.cmake)
endif()
add_executable(settings main.cpp)
target_link_libraries(settings PRIVATE device_app)
device_deploy(settings)
# Schema export needs no UI files. Validation and deployment also run on form-only builds.
add_custom_command(OUTPUT schema/gauge.aurora.schema schema/endpointeditor.aurora.schema schema/statusindicator.aurora.schema
    COMMAND settings --export-schema DEPENDS settings
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
set(form "${CMAKE_CURRENT_SOURCE_DIR}/form.aurora.ui")
set(validation)
if(AURORA_RESOURCE_COMPILER)
    set(validation COMMAND "${AURORA_RESOURCE_COMPILER}" --validate "${form}" --schema-dir "${CMAKE_CURRENT_BINARY_DIR}/schema")
endif()
add_custom_target(deploy_form ALL
    ${validation}
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:settings>/resources"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${form}" "$<TARGET_FILE_DIR:settings>/resources/form.aurora.ui"
    DEPENDS settings schema/gauge.aurora.schema schema/endpointeditor.aurora.schema schema/statusindicator.aurora.schema VERBATIM)
aurora_project_resources(settings deploy_form settings_resources)
