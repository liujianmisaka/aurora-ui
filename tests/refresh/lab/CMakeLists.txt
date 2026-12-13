cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(RequestLab LANGUAGES CXX)
set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED COMPONENTS aurora network)
add_executable(client profile.cpp)
target_link_libraries(client PRIVATE Aurora::network)
add_executable(pages profile.cpp)
target_compile_definitions(pages PRIVATE WITH_PAGES)
target_link_libraries(pages PRIVATE Aurora::aurora)
set(_device "${CMAKE_CURRENT_SOURCE_DIR}/../../../samples/apps/device_manager")
target_sources(pages PRIVATE FILE_SET CXX_MODULES BASE_DIRS "${_device}" FILES
    "${_device}/fleet.ixx" "${_device}/reads.ixx"
    "${_device}/refresh.ixx" "${_device}/alerts.ixx"
    "${_device}/panel.ixx")
