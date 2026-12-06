
####### Expanded from @PACKAGE_INIT@ by configure_package_config_file() #######
####### Any changes to this file will be overwritten by the next CMake run ####
####### The input file was AuroraConfig.cmake.in                            ########

get_filename_component(PACKAGE_PREFIX_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../" ABSOLUTE)

macro(set_and_check _var _file)
  set(${_var} "${_file}")
  if(NOT EXISTS "${_file}")
    message(FATAL_ERROR "File or directory ${_file} referenced by variable ${_var} does not exist !")
  endif()
endmacro()

macro(check_required_components _NAME)
  foreach(comp ${${_NAME}_FIND_COMPONENTS})
    if(NOT ${_NAME}_${comp}_FOUND)
      if(${_NAME}_FIND_REQUIRED_${comp})
        set(${_NAME}_FOUND FALSE)
      endif()
    endif()
  endforeach()
endmacro()

####################################################################################

# Consumers of Aurora build C++23 modules and `import std;`. CMake still gates
# `import std` behind an experimental feature UUID; the consuming project must
# set CMAKE_EXPERIMENTAL_CXX_IMPORT_STD before project() on CMake versions that
# require it (see docs/06-MSVC-工具链.md).
set(CMAKE_CXX_MODULE_STD ON)

include("${CMAKE_CURRENT_LIST_DIR}/AuroraTargets.cmake")

check_required_components(Aurora)
