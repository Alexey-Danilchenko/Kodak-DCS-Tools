
## IDA 9.5 port

The included sources build directly against the IDA 9.5 SDK. The module uses a
`procmod_t` object with database-owned node state, current output callbacks, and
the 64-bit database address ABI. Firmware instructions and segments stay 32-bit.
The historical `tms320c6.diff` documents the original IDA 7.x patch; do not apply
it to the IDA 9.5 SDK or overwrite these sources with SDK sources.

## Original analysis improvements
The patch have been fully updated to IDA 7.x. IDA 7.x finally added BNOP support to the TMS320C6 module so patch bits dealing with it were scrapped. IDA still lacking ADDKPC support when emulating as well as no support whatsoever for register branching. Without the latter function calls are not really recognised at all because typical TI call pattern is:

```
    MVK     .S2    (patternOffsetMeasure & 0FFFFh), B5
    ...

    MVKH    .S2    (patternOffsetMeasure >> 16), B5
    ...

    B       .S2    B5
    NOP            5
    ; BRANCH  OCCURS
```

TI compiler by the looks of it only uses static branching for local jumps within the function, for everything else it uses registers which are quite frequently populated earlier in the code. So this patch attempts to evaluate jump address at the branching point occurence by walking backwards and examining the branch register population. It does not always succeeds since IDA CPU module follows the branching so not all the function boundaries have been calculated whilst the emulation is ongoing. This could be catered by invoking auto mode for offset finder plugin that does exactly the same but within function boundaries and has no limitations. Still it is nice to start with better looking sources.

## Building from sources

From the top-level IDA tools directory:

```sh
cmake -S . -B build-9.5 -DIDA_ROOT_DIR="$HOME/Development/ida-sdk-9.5" -DBUILD_TMS320C6=ON
cmake --build build-9.5 --config Release --parallel
cmake --install build-9.5 --config Release
```

The processor is staged as `procs/tms320c6` with the platform library extension,
without a `64` suffix. This remains an optional replacement for IDA's bundled
processor. Keep it in a separate IDA user profile if you want to switch between
the bundled module and this version.
