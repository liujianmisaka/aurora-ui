cmake_minimum_required(VERSION 4.2)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
    project(DeviceControls VERSION 1.0.0 LANGUAGES CXX)
    set(CMAKE_CXX_MODULE_STD ON)
    find_package(Aurora 0.8.0 CONFIG REQUIRED COMPONENTS core ui)
endif()
add_library(device_controls STATIC registry.cpp)
target_compile_features(device_controls PUBLIC cxx_std_23)
target_sources(device_controls PUBLIC FILE_SET CXX_MODULES FILES device.controls.ixx)
target_link_libraries(device_controls PUBLIC Aurora::core Aurora::ui)

add_library(DeviceControls::controls ALIAS device_controls)
set_property(TARGET device_controls PROPERTY DEVICE_FORMS "${CMAKE_CURRENT_SOURCE_DIR}/forms")

function(device_deploy target)
    get_target_property(forms device_controls DEVICE_FORMS)
    add_custom_target(${target}_resources ALL
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/resources"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${forms}/endpointeditor.aurora.ui"
            "$<TARGET_FILE_DIR:${target}>/resources/endpointeditor.aurora.ui"
        DEPENDS ${target} "${forms}/endpointeditor.aurora.ui" VERBATIM)
endfunction()

if(PROJECT_IS_TOP_LEVEL AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(control_preview preview.cpp)
    target_link_libraries(control_preview PRIVATE DeviceControls::controls)
    device_deploy(control_preview)
    add_custom_target(control_schema ALL
        COMMAND control_preview --export-schema
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" DEPENDS control_preview VERBATIM)
endif()
