cmake_minimum_required(VERSION 3.17)

project(ifutils LANGUAGES CXX)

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

add_executable(ifutils
    ifutils.cpp
    ../common/dcs_common.cpp
    ../common/dcs_tiff_tags.cpp
)
target_include_directories(ifutils PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../common")

set(_binary_dir "${CMAKE_CURRENT_SOURCE_DIR}/../bin/${CMAKE_SYSTEM_NAME}")
add_custom_command(TARGET ifutils POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_binary_dir}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:ifutils>" "${_binary_dir}"
    VERBATIM)

include(GNUInstallDirs)
install(TARGETS ifutils RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
