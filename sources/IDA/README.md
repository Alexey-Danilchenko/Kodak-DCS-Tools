# Reversing tools and plugins for [IDA disassembler](https://www.hex-rays.com/products/ida/index.shtml)

These sources target **IDA 9.5** and its C++17 SDK. The two firmware loaders,
three plugins, and patched TMS320C6 processor module use the 64-bit
IDA database ABI, while the loaded firmware segments remain 32-bit.
Both loaders explicitly select a 32-bit firmware application with 4-byte
pointers, independently of the IDA module ABI.
The binaries in the existing `bin/Darwin` and `bin/Windows` directories are
legacy IDA 7.x builds; rebuild for IDA 9.5 using the instructions below.

Firmwares for ProBacks and last generation of Kodak SLRs also contain DSP code for co-processor (Texas Instruments TMS320C6xxx series DSP). This is separate firmware and is stored in a TI specific COFF file.

The list of all the tools:

* [BIN_loader](BIN_loader) - IDA loader plugin for firmware .BIN files. This loads up PowerPC main firmware code, parses included symbols and known data
* [PPC](PPC) - PPCHelper and PPC2C plugins (not mine) with a few bugs fixed
* [dump_coff](DSP/coff) - utility that is capable of handling and extracting data from Texas Instruments specific COFF files. Besides standard dumping capabilities it can also extract symbolic information and rebuild skeletons of source files including .H files with types and definitions. Kodak firmwares contain DSP COFF files with full symbol information in them so this proves to be extremely useful. A set of reversed sources could be found in [Firmwares](/Firmwares/Reversed_Sources/DSP) section of this site
* [DSP loader](DSP/loader) - alternative COFF loader. This loader (unlike IDA built in one) can load TI COFF files properly not ignoring alignements and, most importantly, use symbol information. It can also rebuild function signatures if they are present with parameter to register mappings.
* [DSP offset_finder](DSP/offset_finder) - plugin to fill in TI DSP offset references (these usually are done by two commands MVK/MVKH). It allows to correctly reference links that were missed by processor module. It can also decode references to initialised static data (via DP register). All this making code more readable.
* [DSP processor](DSP/processor) - patch to IDA SDK tms320c6 module to improve parsing the code as well as detect references and jumps done via MVK/MVKH pairs that IDA original plugin does not do. It is not perfect so above offset fnder plugin helps to plug the missed gaps. IDA's tms320C6 processor module got better in versions 7.x but still missing a few bits - no ADDKPC support for delayed slots, no offset calculation for MVK/MVKH pairs loading function name or referencing data, improper delay calculation leading sometimes to "detecting" function end way too early.

## Building from sources

Requirements: CMake 3.25 or later, a C++17 compiler, and the IDA 9.5 SDK.
`IDA_ROOT_DIR` accepts either an SDK Git checkout (containing `src/include`)
or an extracted SDK (containing `include`). `CMAKE_PREFIX_PATH` and `IDASDK`
can also be used to locate it.

```sh
cmake -S . -B build-9.5 -DIDA_ROOT_DIR="$HOME/Development/ida-sdk-9.5"
cmake --build build-9.5 --config Release --parallel
cmake --install build-9.5 --config Release
```

On this Mac, CMake is available at `/Applications/CMake.app/Contents/bin/cmake`
if it is not on `PATH`.

The patched DSP processor module is built and installed by default. For an
existing build configured with it disabled, add `-DBUILD_TMS320C6=ON` to the
configure command once to update the CMake cache. To exclude it, use
`-DBUILD_TMS320C6=OFF`. No SDK patching is needed.
See [the processor notes](DSP/processor/README.md).

The default macOS build uses the host architecture. To build for both Apple
Silicon and Intel, add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` using a separate
build directory. Windows builds require MSVC 2022 or later, and Linux builds
require GCC or Clang. Match the module architecture to the IDA application.

Build outputs are under `build-9.5/ida/{loaders,plugins,procs}`. Installation
stages the modules and `dump_coff` under `bin/<platform>` (for example,
`bin/Darwin`). Override this with `cmake --install ... --prefix <directory>`.
IDA 9.5 module names have no `64` suffix.

Copy the `loaders`, `plugins`, and optionally `procs` contents into the matching
folders in your IDA user directory, or set `IDAUSR` to the staged directory.
On macOS/Linux the default user directory is `~/.idapro`; on Windows it is
`%APPDATA%/Hex-Rays/IDA Pro`. The optional processor replaces the built-in
TMS320C6 module for that user profile. Merge the entries from [plugins.cfg](plugins.cfg)
into your plugin configuration to enable the additional execution modes.

## Runtime validation

An optional native integration check uses a matching IDA 9.5
installation and temporary firmware copies. It checks the custom loader,
32-bit application and segment bitness, default pointer size, enum values and
widths, fixed structure offsets and comments,
32-bit pointer arrays, unions, autoanalysis, plugin execution, and reopening
a second database in the same process. With the local TMS320C6 processor enabled,
the DSP check also covers the shared processor/plugin constant matcher, compact
instructions, register clobbers, predicates, packet boundaries, DP/SP references,
register call/jump references, ADDKPC delay slots and plugin execution modes.

```sh
cmake -S . -B build-9.5 -DBUILD_IDA_SMOKE_TESTS=ON -DBUILD_TMS320C6=ON \
  -DIDA_ROOT_DIR="$HOME/Development/ida-sdk-9.5"
cmake --build build-9.5 --config Release --parallel
```

The executable is `build-9.5/ida/ida-smoke` (`.exe` on Windows). It takes a
**temporary copy** of an input file and a loader mode (`bin` or `dsp`). It
recreates the database beside the input and the DSP loader writes an extracted
header there. Do not pass an existing working database or an original firmware
file to this test.

On macOS, point `DYLD_LIBRARY_PATH` and `IDADIR` at the IDA installation's
`Contents/MacOS` directory, and point `IDAUSR` at the build's `ida` directory.
The test profile must have an accepted IDA license; an existing `ida.reg` from
your user profile can be copied into it. Use a runtime profile without unrelated
plugins when isolating integration failures. On Linux use `LD_LIBRARY_PATH`;
on Windows put the IDA installation directory on `PATH`.

Validation performed on macOS Apple Silicon with IDA 9.5: ProBack 3.2.9
`PROBACK.BIN`, SLR DSP `dcs8xx.cof`, both loaders, all three plugins, the patched
DSP processor, and the local-type checks. Windows and Linux runtime validation
has not been performed.
