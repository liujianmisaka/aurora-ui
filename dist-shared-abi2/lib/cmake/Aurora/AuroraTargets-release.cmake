#----------------------------------------------------------------
# Generated CMake target import file for configuration "Release".
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "Aurora::aurora" for configuration "Release"
set_property(TARGET Aurora::aurora APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(Aurora::aurora PROPERTIES
  IMPORTED_IMPLIB_RELEASE "${_IMPORT_PREFIX}/lib/aurora.lib"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/bin/aurora.dll"
  )

list(APPEND _cmake_import_check_targets Aurora::aurora )
list(APPEND _cmake_import_check_files_for_Aurora::aurora "${_IMPORT_PREFIX}/lib/aurora.lib" "${_IMPORT_PREFIX}/bin/aurora.dll" )

# Import target "Aurora::aurora_abi" for configuration "Release"
set_property(TARGET Aurora::aurora_abi APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(Aurora::aurora_abi PROPERTIES
  IMPORTED_IMPLIB_RELEASE "${_IMPORT_PREFIX}/lib/aurora_abi.lib"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/bin/aurora_abi.dll"
  )

list(APPEND _cmake_import_check_targets Aurora::aurora_abi )
list(APPEND _cmake_import_check_files_for_Aurora::aurora_abi "${_IMPORT_PREFIX}/lib/aurora_abi.lib" "${_IMPORT_PREFIX}/bin/aurora_abi.dll" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
