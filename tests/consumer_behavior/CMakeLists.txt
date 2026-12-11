cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(AuroraConsumerBehavior LANGUAGES CXX)

set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED)

add_executable(consumer_behavior main.cpp)
target_link_libraries(consumer_behavior PRIVATE Aurora::aurora Aurora::aurora_abi)
