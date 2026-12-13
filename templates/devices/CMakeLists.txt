cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(DeviceDirectory LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora 0.8.0 CONFIG REQUIRED COMPONENTS core ui)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/controls/CMakeLists.txt")
    add_subdirectory(controls)
else()
    add_subdirectory(../controls controls)
endif()
add_executable(devices main.cpp)
target_link_libraries(devices PRIVATE device_controls)
foreach(name IN ITEMS main edit)
    set(form "${CMAKE_CURRENT_SOURCE_DIR}/${name}.aurora.ui")
    set(validation "")
    if(AURORA_RESOURCE_COMPILER)
        set(validation COMMAND "${AURORA_RESOURCE_COMPILER}" --validate "${form}")
    endif()
    add_custom_target(deploy_${name} ALL
        ${validation}
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:devices>/resources"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${form}" "$<TARGET_FILE_DIR:devices>/resources/${name}.aurora.ui"
        DEPENDS devices VERBATIM)
endforeach()
