# Locate an already built static Little CMS library. This module never builds it.
# LCMS2_ROOT may name an installation prefix or a separately built source tree.
set(_lcms_default_root "")
foreach(_version IN ITEMS 2.20 2.12)
    if(EXISTS "$ENV{HOME}/Development/lcms2-${_version}/include/lcms2.h")
        set(_lcms_default_root "$ENV{HOME}/Development/lcms2-${_version}")
        break()
    endif()
endforeach()
set(LCMS2_ROOT "${_lcms_default_root}" CACHE PATH "Little CMS installation or separately built source directory")

find_path(LCMS2_INCLUDE_DIR NAMES lcms2.h
    HINTS "${LCMS2_ROOT}" PATH_SUFFIXES include)
# Keep the suffix restriction local to this search.
function(_lcms2_find_static_library)
    set(CMAKE_FIND_LIBRARY_SUFFIXES "${CMAKE_STATIC_LIBRARY_SUFFIX}")
    if(WIN32)
        # lcms2.lib may be a DLL import library. Other static library names can
        # be supplied explicitly through LCMS2_LIBRARY.
        set(_names lcms2_static liblcms2_static)
    else()
        set(_names lcms2 lcms2_static liblcms2)
    endif()
    find_library(LCMS2_LIBRARY NAMES ${_names}
        HINTS "${LCMS2_ROOT}"
        PATH_SUFFIXES lib lib64 Lib build build/Release build/Debug)
endfunction()
_lcms2_find_static_library()

if(LCMS2_LIBRARY AND (LCMS2_LIBRARY MATCHES "\\.(dylib|so)(\\.[0-9.]+)?$" OR
                      LCMS2_LIBRARY MATCHES "\\.dll(\\.a)?$"))
    message(FATAL_ERROR "LCMS2_LIBRARY must be a static library. Clear the cached LCMS2_LIBRARY or point it to a static archive.")
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(LCMS2
    REQUIRED_VARS LCMS2_INCLUDE_DIR LCMS2_LIBRARY
    REASON_FAILURE_MESSAGE "Build static Little CMS separately, then set LCMS2_ROOT or LCMS2_INCLUDE_DIR and LCMS2_LIBRARY (not a DLL import library).")

if(LCMS2_FOUND AND NOT TARGET LCMS2::LCMS2)
    add_library(LCMS2::LCMS2 STATIC IMPORTED)
    set_target_properties(LCMS2::LCMS2 PROPERTIES
        IMPORTED_LOCATION "${LCMS2_LIBRARY}"
        INTERFACE_COMPILE_DEFINITIONS CMS_NO_REGISTER_KEYWORD
        INTERFACE_INCLUDE_DIRECTORIES "${LCMS2_INCLUDE_DIR}")
    if(UNIX)
        find_package(Threads REQUIRED)
        set_property(TARGET LCMS2::LCMS2 PROPERTY
            INTERFACE_LINK_LIBRARIES "Threads::Threads;m")
    endif()
endif()

mark_as_advanced(LCMS2_INCLUDE_DIR LCMS2_LIBRARY)
