# Locate either an extracted SDK or a Git checkout (which has a src/ directory).
# Keep IDA_ROOT_DIR and CMAKE_PREFIX_PATH compatible with older build commands.
find_path(IDA_ROOT_DIR NAMES include/ida.hpp src/include/ida.hpp
    HINTS "${IDASDK}" ENV IDASDK
    DOC "IDA SDK root (extracted SDK or Git checkout)")
if(IDA_ROOT_DIR)
    set(IDASDK "${IDA_ROOT_DIR}")
    if(EXISTS "${IDASDK}/src/include/ida.hpp")
        string(APPEND IDASDK "/src")
    endif()
    file(STRINGS "${IDASDK}/include/pro.h" _ida_version
        REGEX "^#define +IDA_SDK_VERSION +[0-9]+" LIMIT_COUNT 1)
    if(_ida_version MATCHES "IDA_SDK_VERSION +([0-9]+)")
        math(EXPR _ida_major "${CMAKE_MATCH_1} / 100")
        math(EXPR _ida_minor "${CMAKE_MATCH_1} % 100")
        math(EXPR _ida_minor "${_ida_minor} / 10")
        set(IDA_VERSION "${_ida_major}.${_ida_minor}")
    endif()
endif()
include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(IDA REQUIRED_VARS IDA_ROOT_DIR VERSION_VAR IDA_VERSION)

if(IDA_FOUND)
    # Use SDK-supplied platform/architecture settings and linker stubs.
    # Keep outputs in this build tree, without writing to the SDK checkout.
    set(IDABIN "${CMAKE_BINARY_DIR}/ida" CACHE PATH "IDA module output directory")
    find_package(idasdk CONFIG REQUIRED PATHS "${IDASDK}/cmake" NO_DEFAULT_PATH)
endif()

function(add_ida_module module_name)
    cmake_parse_arguments(module "PLUGIN;LOADER;PROCESSOR" "" "SOURCES" ${ARGN})
    if(module_PLUGIN AND NOT (module_LOADER OR module_PROCESSOR))
        ida_add_plugin(${module_name} SOURCES ${module_SOURCES})
        set(_export PLUGIN)
    elseif(module_LOADER AND NOT (module_PLUGIN OR module_PROCESSOR))
        ida_add_loader(${module_name} SOURCES ${module_SOURCES})
        set(_export LDSC)
    elseif(module_PROCESSOR AND NOT (module_PLUGIN OR module_LOADER))
        ida_add_procmod(${module_name} SOURCES ${module_SOURCES})
        set(_export LPH)
    else()
        message(FATAL_ERROR "Specify exactly one of PLUGIN, LOADER, PROCESSOR")
    endif()
    if(MSVC)
        target_link_options(${module_name} PRIVATE "/EXPORT:${_export},@1,DATA")
    endif()
endfunction()
