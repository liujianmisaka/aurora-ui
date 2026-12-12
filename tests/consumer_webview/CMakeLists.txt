cmake_minimum_required(VERSION 4.2)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
project(AuroraConsumerWebView LANGUAGES CXX)

set(CMAKE_CXX_MODULE_STD ON)
find_package(Aurora CONFIG REQUIRED COMPONENTS webview)
add_executable(consumer_webview main.cpp)
target_link_libraries(consumer_webview PRIVATE Aurora::webview)
if(Aurora_WEBVIEW2_ENABLED)
    add_custom_command(TARGET consumer_webview POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${Aurora_WEBVIEW2_LOADER}" "$<TARGET_FILE_DIR:consumer_webview>"
        VERBATIM)
endif()
