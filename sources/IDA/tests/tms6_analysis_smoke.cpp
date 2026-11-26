// Integration cases using the real IDA decoder, emulator and offset-finder.
#include <ida.hpp>
#include <idp.hpp>
#include <allins.hpp>
#include <auto.hpp>
#include <loader.hpp>
#include <idalib.hpp>
#include <kernwin.hpp>
#include "../DSP/tms6_analysis.hpp"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

static void require(bool ok, const char *message)
{
  if (!ok)
  {
    qeprintf("FAIL: TMS6 %s\n", message);
    std::exit(1);
  }
}

static uint32 mvk(uint32 value, int reg, bool high = false, bool para = false)
{
  return ((reg & 31) << 23) | ((value & 0xFFFF) << 7)
       | (high ? 0x68 : 0x28) | (reg >= 32 ? 2 : 0) | (para ? 1 : 0);
}

static void code(ea_t ea, std::initializer_list<uint32> words)
{
  ea_t pos = ea;
  for (uint32 word : words)
  {
    put_dword(pos, word);
    pos += 4;
  }
  for (; ea < pos; ea += 4)
    require(create_insn(ea) == 4, "create classic fixture instruction");
}

void check_tms6_analysis()
{
  constexpr ea_t start = 0x70000000;
  constexpr ea_t data = start + 0x800;
  require(getseg(start) == nullptr, "fixture address is free");
  require(add_segm(0, start, start + 0x1000, ".tms6_test", "CODE"), "fixture segment");
  require(set_segm_addressing(getseg(start), 1), "32-bit fixture segment");
  put_dword(data, 0); // Loaded branch destination as well as mapped data.
  // Disable queued emulation until the complete fixture is available.
  bool old_auto = enable_auto(false);
  dcs_tms6::constant_t value;
  code(start, {mvk(data + 3, 37), mvk((data + 3) >> 16, 37, true), 0});
  require(dcs_tms6::find_constant(start + 8, 37, &value)
          && value.value == data + 3 && value.pair(), "MVK/MVKH exact byte address");
  dcs_tms6::set_pair_offsets(value);
  require(is_off0(get_flags(value.low)) && is_off0(get_flags(value.high)), "both pair offsets");
  refinfo_t ri;
  require(get_refinfo(&ri, start, 0) && ri.target == data + 3, "data pointer not packet-aligned");

  // A later full MVK replaces an earlier high half.
  code(start + 0x40, {mvk(0x1234, 37, true), mvk(0xFFFF, 37), 0});
  require(dcs_tms6::find_constant(start + 0x48, 37, &value)
          && value.value == 0xFFFFFFFF && !value.pair(), "MVK sign extension and write order");
  // ADDK is an ordinary register write, not a recognized constant definition.
  code(start + 0x80, {mvk(data, 37), uint32((5 << 23) | (1 << 7) | 0x52),
                       mvk(data >> 16, 37, true), 0});
  require(!dcs_tms6::find_constant(start + 0x8C, 37, &value), "arithmetic clobber stops lookup");
  code(start + 0xC0, {mvk(data, 37), mvk(data >> 16, 37, true) | 0x20000000, 0});
  require(!dcs_tms6::find_constant(start + 0xC8, 37, &value), "predicated definition rejected");
  code(start + 0x100, {mvk(data, 37, false, true), mvk(data >> 16, 37, true), 0});
  require(!dcs_tms6::find_constant(start + 0x108, 37, &value), "parallel writes are ambiguous");
  code(start + 0x140, {mvk(data, 37), mvk(data >> 16, 37, true), 0});
  require(add_cref(start + 0x104, start + 0x144, fl_JN), "fixture join reference");
  require(!dcs_tms6::find_constant(start + 0x148, 37, &value), "control-flow join stops lookup");
  code(start + 0x180, {mvk(data, 37), mvk(data >> 16, 37, true), 0});
  require(!dcs_tms6::find_constant(start + 0x188, 37, &value, start + 0x184), "selection bound enforced");

  // The SDK decoder exposes byte-scaled DP displacements. SP uses bit 7.
  code(start + 0x200, {uint32((4 << 23) | (3 << 8) | 0x6C),
                        uint32((4 << 23) | (3 << 8) | 0xEC), 0});
  insn_t insn;
  require(decode_insn(&insn, start + 0x200) == 4 && insn.itype == TMS6_ldw,
          "decode DP load");
  require(dcs_tms6::set_dp_offset(insn, data), "DP load reference");
  require(get_refinfo(&ri, insn.ea, 0) && ri.target == data + 12, "DP scale applied once");
  decode_insn(&insn, start + 0x204);
  require(!dcs_tms6::set_dp_offset(insn, data), "SP is not DP");

  code(start + 0x220, {uint32((4 << 23) | (14 << 18) | (3 << 13) | 0xE4), 0});
  require(decode_insn(&insn, start + 0x220) == 4 && insn.itype == TMS6_ldw,
          "decode negative DP displacement");
  require(dcs_tms6::set_dp_offset(insn, data) && get_refinfo(&ri, insn.ea, 0)
          && ri.is_subtract() && calc_target(insn.ea, insn.Op1.addr, ri) == data - 12,
          "negative DP reference uses subtraction semantics");

  // Compact NOPs plus an SDK fetch-packet header.
  put_dword(start + 0x240, 0x0C6E0C6E);
  put_dword(start + 0x25C, 0xE0200000);
  require(create_insn(start + 0x240) == 2 && create_insn(start + 0x242) == 2,
          "SDK compact decoding retained");
  require(create_insn(start + 0x25C) == 4, "SDK fetch header decoding retained");

  uval_t disabled = BADADDR;
  bool extensions = processor_t::set_idp_options("TMS6_DP_BASE", IDPOPT_NUM, &disabled) == IDPOPT_OK;
  qstring stock_setting;
  bool stock_test = qgetenv("DCS_TEST_STOCK_TMS6", &stock_setting);
  require(extensions != stock_test, "expected local or stock processor selected");
  xrefblk_t xref;
  if (extensions)
  {
    // A resolved register branch is a jump unless B3 is set to its continuation.
    constexpr ea_t jump = start + 0x280;
    code(jump, {mvk(data, 37), mvk(data >> 16, 37, true), uint32((5 << 18) | 0x362),
                uint32(4 << 13), 0}); // NOP 5
    decode_insn(&insn, jump + 8);
    require(insn.itype == TMS6_b && insn.Op1.reg == 37, "decode register branch");
    decode_insn(&insn, jump + 12);
    require(PH.notify(processor_t::ev_emu_insn, &insn) > 0, "emulate delayed jump");
    require(get_first_fcref_from(jump + 8) == data, "resolved jump target");
    require(xref.first_from(jump + 8, XREF_FAR) && xref.type == fl_JN, "jump is not a call");

    constexpr ea_t call = start + 0x300;
    // ADDKPC points to call+20 (five words from the aligned fetch packet).
    code(call, {mvk(data, 37), mvk(data >> 16, 37, true),
                uint32((3 << 23) | (5 << 16) | 0x162),
                uint32((5 << 18) | 0x362), uint32(4 << 13), 0});
    decode_insn(&insn, call + 16);
    require(PH.notify(processor_t::ev_emu_insn, &insn) > 0, "emulate ADDKPC call");
    require(xref.first_from(call + 12, XREF_FAR) && xref.to == data && xref.type == fl_CN,
            "ADDKPC return setup recognizes register call");
    decode_insn(&insn, call + 8);
    PH.notify(processor_t::ev_emu_insn, &insn);
    require(get_first_fcref_from(call + 8) == BADADDR, "ADDKPC has no branch xref");

    // TI's compact call sequence: B; ADDKPC return,B3,4.
    constexpr ea_t short_call = start + 0x340;
    code(short_call, {mvk(data, 37), mvk(data >> 16, 37, true),
                      uint32((5 << 18) | 0x362),
                      uint32((3 << 23) | (4 << 16) | (4 << 13) | 0x162), 0});
    decode_insn(&insn, short_call + 12);
    require(PH.notify(processor_t::ev_emu_insn, &insn) > 0, "ADDKPC embedded delay slots");
    require(xref.first_from(short_call + 8, XREF_FAR) && xref.to == data && xref.type == fl_CN,
            "ADDKPC four NOP cycles complete the call delay");

  }

  // Compact MVK B5,7; compact NOP; classic MVKH B5.
  put_dword(start + 0x440, 0x0C6EE293);
  put_dword(start + 0x45C, 0xE0200000);
  require(create_insn(start + 0x440) == 2 && create_insn(start + 0x442) == 2,
          "compact constant fixture");
  code(start + 0x444, {mvk(start >> 16, 37, true), 0});
  require(dcs_tms6::find_constant(start + 0x448, 37, &value)
          && value.value == start + 7 && value.pair(), "compact MVK constant recovery");
  code(start + 0x49C, {mvk(1, 2, false, true), 0});
  require(dcs_tms6::packet_start(start + 0x4A0) == start + 0x49C,
          "execute packet crosses fetch boundary");
  code(start + 0x4C0, {mvk(data, 37), mvk(data >> 16, 37, true),
                       mvk(42, 37, false, true), uint32((5 << 18) | 0x362), 0});
  require(dcs_tms6::find_constant(start + 0x4CC, 37, &value) && value.value == data,
          "branch reads old register value before parallel write");

  // The separate plugin uses the same matcher and preserves manual overrides.
  constexpr ea_t plugin_case = start + 0x380;
  code(plugin_case, {mvk(data + 7, 37), mvk(data >> 16, 37, true), 0});
  op_num(plugin_case, 0);
  op_num(plugin_case + 4, 0);
  require(add_func(plugin_case, plugin_case + 12), "plugin fixture function");
  set_screen_ea(plugin_case);
  plugin_t *plugin = load_plugin("offset-finder");
  require(plugin != nullptr && run_plugin(plugin, 0), "standalone offset finder");
  require(get_refinfo(&ri, plugin_case, 0) && ri.target == data + 7,
          "plugin sets exact low-half reference");
  require(get_refinfo(&ri, plugin_case + 4, 0) && ri.target == data + 7,
          "plugin sets high-half reference");
  // Pointer definitions in the branch execute packet remain useful.
  constexpr ea_t parallel_pair = start + 0x500;
  code(parallel_pair, {mvk(data + 5, 36), mvk(data >> 16, 36, true, true),
                       uint32((5 << 18) | 0x362), uint32(4 << 13), 0});
  op_num(parallel_pair, 0);
  op_num(parallel_pair + 4, 0);
  require(add_func(parallel_pair, parallel_pair + 20), "parallel pair function");
  set_screen_ea(parallel_pair);
  require(run_plugin(plugin, 0) && get_refinfo(&ri, parallel_pair, 0)
          && ri.target == data + 5, "pointer defined alongside branch");
  set_screen_ea(plugin_case);

  // Existing reference targets survive automatic mode.
  require(op_offset(plugin_case, 0, REF_LOW16, data + 11, 0), "user offset fixture");
  require(run_plugin(plugin, 0) && get_refinfo(&ri, plugin_case, 0) && ri.target == data + 11,
          "automatic mode preserves existing offsets");
  // Manual mode permits explicit pairing across different registers, in either order.
  constexpr ea_t manual_case = start + 0x3C0;
  code(manual_case, {mvk(data + 9, 36), mvk(data >> 16, 37, true), 0});
  set_screen_ea(manual_case + 4);
  require(run_plugin(plugin, 1), "manual high half");
  set_screen_ea(manual_case);
  require(run_plugin(plugin, 1), "manual low half");
  require(get_refinfo(&ri, manual_case, 0) && ri.target == data + 9
          && get_refinfo(&ri, manual_case + 4, 0) && ri.target == data + 9,
          "manual pair updates both halves");
  // DP mode excludes SP even when the loader supplies a BSS fallback.
  set_screen_ea(start + 0x204);
  require(run_plugin(plugin, 2) && !is_off0(get_flags(start + 0x204)), "plugin excludes SP");

  if (extensions)
  {
    // An explicit base is persisted independently of the optional BSS fallback.
    uval_t explicit_base = data;
    require(processor_t::set_idp_options("TMS6_DP_BASE", IDPOPT_NUM, &explicit_base) == IDPOPT_OK,
            "configure explicit DP base");
    netnode helper("$ tms");
    require(helper.altval(-2) == data && (helper.altval(-1) & 4) != 0,
            "DP configuration persisted");
    explicit_base = BADADDR;
    require(processor_t::set_idp_options("TMS6_DP_BASE", IDPOPT_NUM, &explicit_base) == IDPOPT_OK,
            "disable explicit DP base");
    require((helper.altval(-1) & 4) == 0, "DP base disabled persistently");
  }
  enable_auto(old_auto);
  std::puts(extensions
          ? "PASS: TMS6 constants, clobbers, predicates, packets, DP/SP, compact decoding, branches, ADDKPC, plugin"
          : "PASS: standalone plugin and shared analysis with stock TMS6 processor");
}
