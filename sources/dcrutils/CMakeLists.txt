cmake_minimum_required(VERSION 3.17)

project(dcrutils LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

add_executable(dcrutils
    dcrutils.cpp
    ../common/dcs_common.cpp
    ../common/dcs_tiff_tags.cpp
)
target_include_directories(dcrutils PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../common")

set(_binary_dir "${CMAKE_CURRENT_SOURCE_DIR}/../bin/${CMAKE_SYSTEM_NAME}")
add_custom_command(TARGET dcrutils POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_binary_dir}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:dcrutils>" "${_binary_dir}"
    VERBATIM)

include(GNUInstallDirs)
install(TARGETS dcrutils RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
