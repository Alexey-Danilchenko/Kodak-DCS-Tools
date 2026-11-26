## IDA 9.5 base

This module is based on `src/module/tms320c6` from the IDA 9.5 SDK. The decoder,
instruction table, output infrastructure, processor options, legacy database
migration, undo support and database merge handlers come from that version.
Compact 16-bit instructions, fetch-packet headers and C66x instructions are
retained. SDK support headers are included through the SDK module include path.

The historical `tms320c6.diff` records the IDA 7.x changes. It is retained for
reference and must not be applied to these sources.

## Local analysis improvements

The original analysis improvements by Alexey Danilchenko have been adapted to
the 9.5 decoded operands and packet model:

- Resolve register branch destinations from MVK/MVKH constants, retaining the
  distinction between calls and jumps and storing results using SDK `tgtinfo_t`.
- Recognize B3 return addresses established with ADDKPC or MVK/MVKH. ADDKPC's
  embedded NOP cycles participate in branch-delay analysis. ADDKPC produces a
  data reference to the return address rather than a spurious branch reference.
- Identify mapped MVK/MVKH pointer pairs, including compact MVK instructions.
  Data pointers retain their exact byte address; only branch destinations are
  normalized to an execute-packet boundary.
- Analyze B14-relative loads/stores throughout execute packets, excluding SP
  and register-modifying addressing modes. SDK byte-scaled offsets are used
  without applying the scale a second time.
- Display B14/B15 as DP/SP and document these aliases in assembly headers.

Constant tracking is shared with the standalone `offset-finder` plugin in
`../tms6_analysis.hpp`. It stops at unknown or conditional register writes,
conflicting parallel writes, control transfers, flow joins, gaps and function
boundaries. Writes in the branch's own execute packet do not change the value
read by that branch. MVK is treated as a full sign-extended register assignment;
an older MVKH cannot supply its upper half. This is bounded straight-line
analysis, not a general register-value or control-flow solver.

The processor searches up to 40 execute packets. The plugin's automatic mode
searches up to 256 packets within the selected range or each function chunk.
Existing offsets, enum/structure representations and forced operands are
preserved; plain numeric operands may be converted to references. The plugin
also works with IDA 9.5's bundled processor. Its explicit manual mode permits
pairing halves in different registers and updates both operand references.

## DP settings

The processor first uses an explicit DP base, otherwise a locally tracked B14
value. Open the processor-specific options to configure:

- **Explicit DP base:** a 32-bit linear address. `BADADDR` (all hexadecimal Fs)
  disables the override. Address zero is valid.
- **Use .bss as DP fallback:** assumes DP points to `.bss` or `.bss_` when no
  register value is known. This Kodak-specific assumption is disabled by default.
- **Scale offsets:** the original SDK display option.

The corresponding option keys are `TMS6_DP_BASE`, `TMS6_DP_BSS` and
`TMS6_SCALE_OFFSETS`. Settings are stored per database and included in database
merge handling. The plugin's explicitly invoked DP mode uses a tracked B14
value, falling back to `.bss`/`.bss_`, without caching state across databases.

## Building and validation

From the top-level IDA tools directory:

```sh
cmake -S . -B build-9.5 -DIDA_ROOT_DIR="$HOME/Development/ida-sdk-9.5" -DBUILD_TMS320C6=ON
cmake --build build-9.5 --config Release --parallel
cmake --install build-9.5 --config Release
```

The processor is staged as `procs/tms320c6` with the platform library extension,
without a `64` suffix. Use a separate IDA user profile to switch between this
module and the bundled processor. Reanalyze existing firmware databases to
recompute references and branch metadata with the new analysis.

With `BUILD_IDA_SMOKE_TESTS=ON`, the DSP integration check also exercises
synthetic instructions using the actual IDA decoder/emulator: constants,
clobbers, predicates, parallel packets, selection bounds, DP/SP, compact
instructions, cross-fetch packets, register branches, ADDKPC calls, plugin
manual/automatic modes and persistent options. Run on a temporary firmware
copy as described in the top-level README. To check the plugin against the
bundled processor, use an IDAUSR profile containing the loaders/plugins but no
processor override, and set `DCS_TEST_STOCK_TMS6=1` when running the same test.

ADDKPC timing follows the [TI C64x/C64x+ reference guide](https://www.ti.com/lit/ug/spru732j/spru732j.pdf):
the instruction inserts the specified NOP cycles after its own execution cycle.
