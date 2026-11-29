cmake_minimum_required(VERSION 3.17)

# For MacOS only
set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "Minimum OS X deployment version")

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" DCSREMAP_VERSION LIMIT_COUNT 1)
project(DCSRemap VERSION "${DCSREMAP_VERSION}" LANGUAGES CXX)

# Search path for cmake modules
list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake/modules")

# Default build type release
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release")
endif()

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# Usage of TBB clashes with QT internal emit keyword
ADD_DEFINITIONS(-DQT_NO_KEYWORDS)

message("Looking for Qt...")
# Qt modules (https://doc.qt.io/qt-6/qtmodules.html) you're using in your application
find_package(Qt6 REQUIRED Core Gui Widgets Network Xml)
if (${Qt6_FOUND})
    message("Found Qt " ${Qt6_VERSION})
else()
    message("Couldn't find Qt")
endif()

# Static LibRaw builds can require zlib linked by the application.
option(DCSREMAP_LINK_ZLIB "Link zlib for LibRaw" ON)
if(DCSREMAP_LINK_ZLIB)
    find_package(ZLIB REQUIRED)
    set(libraw_dependencies ZLIB::ZLIB)
endif()

# LibRaw
find_package(LibRaw REQUIRED)
if (${LibRaw_FOUND})
    message("Found LibRaw " ${LibRaw_VERSION})
else()
    message("Couldn't find LibRaw")
endif()

# TBB - until QT/TBB is sorted
find_package(TBB REQUIRED tbb)
if (${TBB_FOUND})
    message("Found TBB " ${TBB_VERSION})
else()
    message("Couldn't find TBB")
endif()

# Main executable - no version for new macOS
add_executable(DCSRemap)
target_compile_definitions(DCSRemap PRIVATE DCSREMAP_VERSION="${PROJECT_VERSION}")

# Add common include
include_directories(common)

target_link_libraries(DCSRemap
                      Qt::Core
                      Qt::Gui
                      Qt::Widgets
                      Qt::Network
                      Qt::Xml
                      TBB::tbb
                      ${libraw_dependencies}
                      LibRaw::LibRaw)

add_subdirectory(common)

if (APPLE)
    add_subdirectory(mac)
elseif(WIN32)
    add_subdirectory(win)
else()
    message("Platform not supported!")
endif()

# Post build steps - copy libraries and other dependencies
copy_libraries(DCSRemap
               Qt::Core
               Qt::Gui
               Qt::Widgets
               Qt::Network
               Qt::Xml
               TBB::tbb
               LibRaw::LibRaw
               ${libraw_dependencies})

copy_qt_plugins(DCSRemap)

copy_extras(DCSRemap
            common/firmware
            common/help)
