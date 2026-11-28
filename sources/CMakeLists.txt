cmake_minimum_required(VERSION 3.17)

project(KodakDCSTools LANGUAGES NONE)

if(POLICY CMP0225)
    cmake_policy(SET CMP0225 NEW)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(BUILD_UTILS "Build the command-line utilities" OFF)
option(BUILD_DCSREMAP "Build DCSRemap (requires Qt, LibRaw and TBB)" OFF)
option(BUILD_WCX "Build the Bin_wcx plugin" OFF)
option(BUILD_IDA "Build IDA plugins and tools (requires the IDA 9.5 SDK)" OFF)

set(_build_all OFF)
if(NOT (BUILD_UTILS OR BUILD_DCSREMAP OR BUILD_WCX OR BUILD_IDA))
    set(_build_all ON)
endif()

include(ExternalProject)

# Forward settings to each project's own configure step.
set(_project_args "")
foreach(_variable IN ITEMS
    CMAKE_BUILD_TYPE CMAKE_CONFIGURATION_TYPES CMAKE_TOOLCHAIN_FILE
    CMAKE_C_COMPILER CMAKE_CXX_COMPILER CMAKE_MAKE_PROGRAM
    CMAKE_GENERATOR_INSTANCE CMAKE_PREFIX_PATH
    CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT
    CMAKE_MSVC_RUNTIME_LIBRARY
    LCMS2_ROOT LCMS2_INCLUDE_DIR LCMS2_LIBRARY
    Qt6_DIR LibRaw_INCLUDE_DIR LibRaw_LIBRARY TBB_DIR
    ZLIB_INCLUDE_DIR ZLIB_LIBRARY
    IDA_ROOT_DIR IDASDK BUILD_TMS320C6
)
    if(DEFINED ${_variable} AND NOT "${${_variable}}" STREQUAL "")
        string(REPLACE ";" "|" _value "${${_variable}}")
        list(APPEND _project_args "-D${_variable}:STRING=${_value}")
    endif()
endforeach()

set(_projects "")
if(_build_all OR BUILD_UTILS)
    list(APPEND _projects dcrdcpwb dcrprofile dcrutils icc2dcp ifutils)
endif()
if(_build_all OR BUILD_WCX)
    list(APPEND _projects Bin_wcx)
endif()
if(_build_all OR BUILD_DCSREMAP)
    list(APPEND _projects DCSRemap)
endif()
if(_build_all OR BUILD_IDA)
    list(APPEND _projects IDA)
endif()

foreach(_project IN LISTS _projects)
    ExternalProject_Add(${_project}
        SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${_project}"
        BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/${_project}"
        CMAKE_GENERATOR "${CMAKE_GENERATOR}"
        CMAKE_GENERATOR_PLATFORM "${CMAKE_GENERATOR_PLATFORM}"
        CMAKE_GENERATOR_TOOLSET "${CMAKE_GENERATOR_TOOLSET}"
        LIST_SEPARATOR "|"
        CMAKE_CACHE_ARGS ${_project_args}
        DOWNLOAD_COMMAND ""
        UPDATE_COMMAND ""
        INSTALL_COMMAND ""
        BUILD_ALWAYS TRUE
    )
endforeach()
