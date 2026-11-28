cmake_minimum_required(VERSION 3.17)

project(dcrprofile LANGUAGES CXX)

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

add_executable(dcrprofile
    dcrprofile.cpp
    ../common/dcs_common.cpp
    ../common/dcp_profile.cpp
    ../common/dcp_color.cpp
)
target_include_directories(dcrprofile PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../common")

# Little CMS is this utility's only external library dependency.
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
find_package(LCMS2 REQUIRED)
target_link_libraries(dcrprofile PRIVATE LCMS2::LCMS2)

set(_binary_dir "${CMAKE_CURRENT_SOURCE_DIR}/../bin/${CMAKE_SYSTEM_NAME}")
add_custom_command(TARGET dcrprofile POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_binary_dir}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:dcrprofile>" "${_binary_dir}"
    VERBATIM)

include(GNUInstallDirs)
install(TARGETS dcrprofile RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

