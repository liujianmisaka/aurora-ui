cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(AuroraConsumerAbi LANGUAGES CXX)

set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED COMPONENTS aurora_abi)

add_executable(consumer_abi main.cpp)
target_link_libraries(consumer_abi PRIVATE Aurora::aurora_abi)
