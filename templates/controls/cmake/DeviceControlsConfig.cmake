if(NOT TARGET DeviceControls::controls)
    add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/.." "${CMAKE_CURRENT_BINARY_DIR}/device-controls")
endif()
