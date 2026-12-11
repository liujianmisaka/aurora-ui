cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(AuroraConsumerComponents LANGUAGES CXX)

set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED COMPONENTS core ui)

add_executable(consumer_components main.cpp)
target_link_libraries(consumer_components PRIVATE Aurora::core Aurora::ui)
