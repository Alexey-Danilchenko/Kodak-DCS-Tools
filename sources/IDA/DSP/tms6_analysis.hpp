// Shared C6000 constant analysis for the processor and offset-finder plugin.
// Include the SDK instruction enum (ins.hpp or allins.hpp) before this file.
#ifndef DCS_TMS6_ANALYSIS_HPP
#define DCS_TMS6_ANALYSIS_HPP

#include <ida.hpp>
#include <idp.hpp>
#include <ua.hpp>
#include <bytes.hpp>
#include <funcs.hpp>
#include <offset.hpp>
#include <segment.hpp>

namespace dcs_tms6
{
constexpr int b3 = 35;
constexpr int b14 = 46;

inline bool parallel(const insn_t &insn) { return (insn.auxpref_u8[1] & 1) != 0; }
inline bool unconditional(const insn_t &insn) { return insn.auxpref_u8[0] == 0; }
inline bool branch(const insn_t &insn)
{
  return insn.itype == TMS6_b || insn.itype == TMS6_bnop
      || insn.itype == TMS6_bdec || insn.itype == TMS6_bpos
      || insn.itype == TMS6_callp || insn.itype == TMS6_swe
      || insn.itype == TMS6_swenr || insn.itype == TMS6_idle;
}

// Skip fetch-packet headers, but never skip unknown bytes or segment gaps.
inline bool previous(ea_t ea, insn_t *insn)
{
  for ( int i = 0; i < 2; ++i )
  {
    ea_t prev = prev_not_tail(ea);
    if ( prev == BADADDR || !is_code(get_flags32(prev))
      || decode_insn(insn, prev) <= 0 || prev + insn->size != ea )
      return false;
    if ( insn->itype != TMS6_fphead )
      return true;
    ea = prev;
  }
  return false;
}

inline ea_t packet_start(ea_t ea)
{
  insn_t prev;
  for ( int i = 0; i < 7 && previous(ea, &prev) && parallel(prev); ++i )
    ea = prev.ea;
  return ea;
}

inline bool read_packet(ea_t ea, qvector<insn_t> *packet)
{
  packet->clear();
  for ( int i = 0; i < 10; ++i )
  {
    insn_t insn;
    if ( !is_code(get_flags32(ea)) || decode_insn(&insn, ea) <= 0 )
      return false;
    ea += insn.size;
    if ( insn.itype == TMS6_fphead )
      continue;
    packet->push_back(insn);
    if ( packet->size() > 8 )
      return false;
    if ( !parallel(insn) )
      return true;
  }
  return false;
}

// A pointer defined alongside a branch is still a valid definition. Permit
// that branch only while examining the value produced by this packet.
inline ea_t packet_branch(const qvector<insn_t> &packet)
{
  ea_t ea = BADADDR;
  for ( const insn_t &insn : packet )
    if ( branch(insn) )
    {
      if ( ea != BADADDR )
        return BADADDR;
      ea = insn.ea;
    }
  return ea;
}

inline bool writes_register(const insn_t &insn, int reg)
{
  uint32 feature = insn.get_canon_feature(PH);
  for ( int i = 0; i < UA_MAXOP; ++i )
  {
    const op_t &op = insn.ops[i];
    if ( has_cf_chg(feature, i) )
    {
      if ( op.type == o_reg && op.reg == reg )
        return true;
      if ( op.type == o_idpspec0 && reg >= op.reg
        && reg < op.reg + (op.specflag3 != 0 ? 4 : 2) )
        return true;
    }
    // Pre/post increment modifies the address register, even on a load.
    if ( (op.type == o_displ || op.type == o_phrase)
      && op.specflag2 >= 8 && op.reg == reg )
      return true;
  }
  return false;
}

struct constant_t
{
  uint32 value = 0;
  ea_t low = BADADDR;
  ea_t high = BADADDR;
  ea_t pc = BADADDR;
  bool pair() const { return low != BADADDR && high != BADADDR; }
};

// Resolve the value read at the START of an execute packet. All writes in
// that packet are deliberately excluded. Conflicting parallel writes,
// conditional writes, unknown definitions and control-flow joins stop lookup.
// For an exclusive packet-end boundary, context identifies the last real
// instruction so function/segment limits do not come from the next packet.
inline bool find_constant(
        ea_t use, int reg, constant_t *result, ea_t lower = 0,
        int max_packets = 40, ea_t allowed_branch = BADADDR, ea_t context = BADADDR)
{
  *result = constant_t();
  ea_t boundary = packet_start(use);
  if ( context == BADADDR )
    context = use;
  ea_t function = get_func_start(context);
  ea_t segment = get_segment_ea(context);
  bool have_high = false;
  qvector<insn_t> packet;
  for ( int n = 0; n < max_packets; ++n )
  {
    if ( get_first_fcref_to(boundary) != BADADDR )
      return false;
    insn_t prev;
    if ( !previous(boundary, &prev) )
      return false;
    ea_t start = packet_start(prev.ea);
    if ( start < lower || get_segment_ea(start) != segment
      || (function != BADADDR && !function_contains(function, start))
      || !read_packet(start, &packet) )
      return false;
    const insn_t *writer = nullptr;
    bool join = false;
    for ( const insn_t &insn : packet )
    {
      if ( branch(insn) && insn.ea != allowed_branch )
        return false;
      join |= get_first_fcref_to(insn.ea) != BADADDR;
      if ( writes_register(insn, reg) )
      {
        if ( writer != nullptr )
          return false;
        writer = &insn;
      }
    }
    if ( writer != nullptr )
    {
      const insn_t &insn = *writer;
      if ( !unconditional(insn) || insn.Op2.type != o_reg || insn.Op2.reg != reg )
        return false;
      if ( insn.itype == TMS6_mvkh && insn.Op1.type == o_imm )
      {
        if ( !have_high )
        {
          result->value = uint32(insn.Op1.value) & 0xFFFF0000;
          result->high = insn.ea;
          have_high = true;
        }
      }
      else if ( insn.itype == TMS6_mvk && insn.Op1.type == o_imm )
      {
        // MVK writes the WHOLE sign-extended register. An older MVKH must
        // never be paired with a newer MVK.
        result->value |= uint32(insn.Op1.value) & (have_high ? 0xFFFF : 0xFFFFFFFF);
        result->low = insn.ea;
        return true;
      }
      else if ( insn.itype == TMS6_addkpc && insn.Op1.type == o_near && !have_high )
      {
        result->value = uint32(to_ea(insn.cs, insn.Op1.addr));
        result->pc = insn.ea;
        return true;
      }
      else
      {
        return false;
      }
    }
    if ( join )
      return false;
    boundary = start;
  }
  return false;
}

inline bool can_set_offset(ea_t ea, int operand)
{
  flags64_t flags = get_flags(ea);
  return !is_forced_operand(ea, operand)
      && (!is_defarg(flags, operand) || is_numop(flags, operand));
}

inline bool set_pair_offsets(const constant_t &value, bool force = false)
{
  if ( !value.pair() || !is_mapped(value.value) )
    return false;
  // Preserve byte-accurate data pointers; packet normalization is for code
  // branch destinations only. Preserve offsets, enums, struct offsets and
  // forced operands.
  bool changed = false;
  if ( force || can_set_offset(value.low, 0) )
    changed |= op_offset(value.low, 0, REF_LOW16, value.value, 0);
  if ( force || can_set_offset(value.high, 0) )
    changed |= op_offset(value.high, 0, REF_HIGH16, value.value, 0);
  return changed;
}

inline ea_t bss_base()
{
  ea_t ea = get_segment_ea_by_name(".bss");
  return ea != BADADDR ? ea : get_segment_ea_by_name(".bss_");
}

inline bool dp_displacement(const op_t &op)
{
  return op.type == o_displ && op.reg == b14
      && (op.specflag2 == 0 || op.specflag2 == 1
       || op.specflag2 == 4 || op.specflag2 == 5);
}

inline bool set_dp_offset(const insn_t &insn, ea_t base, bool force = false)
{
  if ( base == BADADDR )
    return false;
  for ( int i = 0; i < UA_MAXOP; ++i )
  {
    const op_t &op = insn.ops[i];
    // Exclude SP, register offsets and register-modifying address modes.
    if ( !dp_displacement(op) )
      continue;
    // 9.5 operands are already byte-scaled; modes 0/4 subtract.
    bool subtract = op.specflag2 == 0 || op.specflag2 == 4;
    ea_t target = uint32(subtract ? base - op.addr : base + op.addr);
    if ( !is_mapped(target) || (!force && !can_set_offset(insn.ea, i)) )
      return false;
    uint32 flags = REF_OFF32 | (subtract ? REFINFO_SUBTRACT : 0);
    return op_offset(insn.ea, i, flags, target, base);
  }
  return false;
}
} // namespace dcs_tms6
#endif
