cmake_minimum_required(VERSION 3.25)

project(DCS_IDA LANGUAGES CXX)

option(BUILD_TMS320C6 "Build the patched TMS320C6 processor module" OFF)

# Search path for cmake modules
list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

# Default build type release
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release")
endif()

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# IDA 9.x uses 64-bit database addresses, including for 32-bit firmware.
set(IDA_EA64 ON CACHE BOOL "Use IDA's 64-bit address ABI" FORCE)
find_package(IDA 9.5 EXACT REQUIRED)

# Add common include
include_directories(include common DSP/coff)

# BIN loader
add_ida_module(dcs-bin LOADER SOURCES
    BIN_loader/binloader.cpp
    BIN_loader/immr.h
    common/dcs_common.cpp
    common/dcs_common.h
    common/dcs_firm.cpp
    common/dcs_firm.h
    common/dcs_tiff_tags.cpp
    common/dcs_tiff_tags.h
)

# PPC helper plugins
add_ida_module(ppc2c PLUGIN SOURCES
    PPC/ppc2c.cpp
)
add_ida_module(ppchelper PLUGIN SOURCES
    PPC/ppchelper.cpp
)

# TI DSP
# TI COFF loader
add_ida_module(dcs-dsp LOADER SOURCES
    DSP/coff/dsp_coff.h
    DSP/loader/dsploader.cpp
    common/dcs_tiff_tags.cpp
    common/dcs_tiff_tags.h
)

# TI offset plugin
add_ida_module(offset-finder PLUGIN SOURCES
    DSP/offset_finder/offset_finder.cpp
)

# TI patched CPU module
if (BUILD_TMS320C6)
    add_ida_module(tms320c6 PROCESSOR SOURCES
        DSP/processor/ana.cpp
        DSP/processor/emu.cpp
        DSP/processor/merge.cpp
        DSP/processor/ins.cpp
        DSP/processor/ins.hpp
        DSP/processor/out.cpp
        DSP/processor/reg.cpp
        DSP/processor/tms6.hpp
    )
endif()

# dump TI COFF
add_executable(dump_coff
    DSP/coff/dsp_coff.h
    DSP/coff/dump_coff.cpp
)

# Stage IDA 9.5 builds separately from the checked-in IDA 7.x binaries.
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${PROJECT_SOURCE_DIR}/bin/${CMAKE_SYSTEM_NAME}"
        CACHE PATH "Installation directory" FORCE)
endif()
if(WIN32)
    install(TARGETS dcs-bin dcs-dsp
            RUNTIME
            DESTINATION loaders
    )
    install(TARGETS ppc2c ppchelper offset-finder
            RUNTIME
            DESTINATION plugins
    )
    if (BUILD_TMS320C6)
        install(TARGETS tms320c6 RUNTIME DESTINATION procs)
    endif()
else()
    install(TARGETS dcs-bin dcs-dsp
            DESTINATION loaders
    )
    install(TARGETS ppc2c ppchelper offset-finder
            DESTINATION plugins
    )
    if (BUILD_TMS320C6)
        install(TARGETS tms320c6 DESTINATION procs)
    endif()
endif()

install(TARGETS dump_coff
        DESTINATION .
)

# Requires a matching licensed IDA installation at runtime, via the OS library
# search path. IDAUSR should point at this build's ida/ module directory.
option(BUILD_IDA_SMOKE_TESTS "Build the headless IDA integration check" OFF)
if(BUILD_IDA_SMOKE_TESTS)
    ida_add_idalib(ida-smoke TYPE EXECUTABLE SOURCES tests/ida_smoke.cpp)
    if(BUILD_TMS320C6)
        target_sources(ida-smoke PRIVATE tests/tms6_analysis_smoke.cpp)
        target_compile_definitions(ida-smoke PRIVATE DCS_TEST_TMS6=1)
    endif()
endif()
