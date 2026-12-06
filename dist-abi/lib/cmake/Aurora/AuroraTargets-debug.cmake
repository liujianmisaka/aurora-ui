#----------------------------------------------------------------
# Generated CMake target import file for configuration "Debug".
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "Aurora::aurora" for configuration "Debug"
set_property(TARGET Aurora::aurora APPEND PROPERTY IMPORTED_CONFIGURATIONS DEBUG)
set_target_properties(Aurora::aurora PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_DEBUG "CXX"
  IMPORTED_LOCATION_DEBUG "${_IMPORT_PREFIX}/lib/aurora.lib"
  )

list(APPEND _cmake_import_check_targets Aurora::aurora )
list(APPEND _cmake_import_check_files_for_Aurora::aurora "${_IMPORT_PREFIX}/lib/aurora.lib" )

# Import target "Aurora::aurora_abi" for configuration "Debug"
set_property(TARGET Aurora::aurora_abi APPEND PROPERTY IMPORTED_CONFIGURATIONS DEBUG)
set_target_properties(Aurora::aurora_abi PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_DEBUG "CXX"
  IMPORTED_LOCATION_DEBUG "${_IMPORT_PREFIX}/lib/aurora_abi.lib"
  )

list(APPEND _cmake_import_check_targets Aurora::aurora_abi )
list(APPEND _cmake_import_check_files_for_Aurora::aurora_abi "${_IMPORT_PREFIX}/lib/aurora_abi.lib" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
