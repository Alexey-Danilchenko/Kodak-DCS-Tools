/*
    offset_finder.cpp - Main file for MVK/MVKH offset finder plugin (for TI TMS320C6414 DSP)
                        This will scan the selected area (or a function if one line is
                        selected) and scan MVK/MVKH pairs populating the same 32 bit register.
                        It then calculates the combined value and sets offsets for MVK/MVKH
                        referencing this 32 bit value.

    Copyright 2013-2014 Alexey Danilchenko
    Written by Alexey Danilchenko

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3, or (at your option)
    any later version with ADDITION (see below).

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, 51 Franklin Street - Fifth Floor, Boston,
    MA 02110-1301, USA.
*/

#include <ida.hpp>
#include <idp.hpp>
#include <kernwin.hpp>
#include <bytes.hpp>
#include <offset.hpp>
#include <funcs.hpp>
#include <loader.hpp>
#include <segment.hpp>

#include <allins.hpp>
#include "../tms6_analysis.hpp"

struct offset_finder_plugin_t : public plugmod_t
{
    dcs_tms6::constant_t manual;
    void run_manual();
    bool idaapi run(size_t param) override;
};

plugmod_t *idaapi init()
{
    return PH.id == PLFM_TMSC6 ? new offset_finder_plugin_t : nullptr;
}

//--------------------------------------------------------------------------
void offset_finder_plugin_t::run_manual()
{
    ea_t ea = get_screen_ea();
    insn_t insn;
    if (!is_code(get_flags(ea)) || decode_insn(&insn, ea) <= 0
        || insn.Op1.type != o_imm
        || (insn.itype != TMS6_mvk && insn.itype != TMS6_mvkh))
    {
        manual = dcs_tms6::constant_t();
        msg("Select an MVK or MVKH instruction; saved pair reset.\n");
        return;
    }

    // Manual mode intentionally permits different registers and predicates:
    // selecting the two halves is an explicit user request.
    if (insn.itype == TMS6_mvk)
    {
        if (manual.low != BADADDR)
            manual = dcs_tms6::constant_t();
        manual.low = ea;
        manual.value = (manual.value & 0xFFFF0000) | (uint32(insn.Op1.value) & 0xFFFF);
    }
    else
    {
        if (manual.high != BADADDR)
            manual = dcs_tms6::constant_t();
        manual.high = ea;
        manual.value = (manual.value & 0xFFFF) | (uint32(insn.Op1.value) & 0xFFFF0000);
    }
    if (manual.pair())
    {
        if (dcs_tms6::set_pair_offsets(manual, true))
            msg("Set MVK/MVKH references to %a.\n", ea_t(manual.value));
        else
            msg("Cannot set pair references: target %a is unmapped or invalid.\n", ea_t(manual.value));
        manual = dcs_tms6::constant_t();
    }
    else
    {
        msg("Saved %s half at %a; select the matching %s instruction.\n",
            manual.low == BADADDR ? "high" : "low", ea,
            manual.low == BADADDR ? "MVK" : "MVKH");
    }
}

//--------------------------------------------------------------------------
void run_auto()
{
    ea_t start, finish;
    rangeset_t ranges;
    if (read_range_selection(nullptr, &start, &finish))
    {
        ranges.add(start, finish);
    }
    else if (get_func_ranges_ea(&ranges, get_screen_ea()) == BADADDR)
    {
        msg("No function found at %a.\n", get_screen_ea());
        return;
    }

    size_t pairs = 0;
    for (const range_t &range : ranges)
    {
        start = range.start_ea;
        finish = range.end_ea;
        for (ea_t ea = start; ea != BADADDR && ea < finish; ea = next_head(ea, finish))
        {
            if (user_cancelled())
                return;
            insn_t insn;
            if (!is_code(get_flags(ea)) || decode_insn(&insn, ea) <= 0
                || insn.itype != TMS6_mvkh || insn.Op2.type != o_reg)
                continue;
            qvector<insn_t> packet;
            if (!dcs_tms6::read_packet(dcs_tms6::packet_start(ea), &packet))
                continue;
            ea_t end = packet.back().ea + packet.back().size;
            if (end > finish)
                continue;
            dcs_tms6::constant_t value;
            // The selection/function bounds are hard limits. No raw 32-bit opcode
            // assumptions: this also supports the SDK's compact instruction forms.
            if (dcs_tms6::find_constant(end, insn.Op2.reg, &value, start, 256,
                                        dcs_tms6::packet_branch(packet), ea)
                && value.high == ea && dcs_tms6::set_pair_offsets(value))
                ++pairs;
        }
    }
    msg("MVK/MVKH analysis: updated %" FMT_Z " pairs.\n", pairs);
}

//--------------------------------------------------------------------------
void run_dp_mode()
{
    ea_t ea = get_screen_ea();
    insn_t insn;
    if (!is_code(get_flags(ea)) || decode_insn(&insn, ea) <= 0)
    {
        msg("No code found at %a.\n", ea);
        return;
    }
    dcs_tms6::constant_t value;
    ea_t base = dcs_tms6::find_constant(ea, dcs_tms6::b14, &value)
              ? ea_t(value.value) : dcs_tms6::bss_base();
    if (base == BADADDR)
    {
        msg("No B14 value or .bss/.bss_ segment found.\n");
        return;
    }
    bool changed;
    if (insn.itype == TMS6_mvk && insn.Op1.type == o_imm)
    {
        ea_t target = uint32(base + insn.Op1.value);
        changed = is_mapped(target) && op_offset(ea, 0, REF_LOW16, target, base);
    }
    else
    {
        changed = dcs_tms6::set_dp_offset(insn, base, true);
    }
    msg(changed ? "Set DP reference at %a.\n"
                : "No supported B14 displacement or mapped target at %a.\n", ea);
}

//--------------------------------------------------------------------------
bool idaapi offset_finder_plugin_t::run(size_t param)
{
    switch (param)
    {
        case 0: run_auto(); break;
        case 1: run_manual(); break;
        case 2: run_dp_mode(); break;
        default: return false;
    }
    return true;
}

char comment[] = "MVK/MVKH address finder";
char help[] =
        "C6000 MVK/MVKH reference finder.\n"
        "Mode 0 scans the selection or all function chunks. It uses decoded\n"
        "instructions and stops at clobbers, ambiguous writes and flow joins.\n"
        "Existing offsets, enums and forced operands are preserved.\n"
        "Mode 1 explicitly selects two halves (registers may differ).\n"
        "Mode 2 sets a selected DP-relative reference using a tracked B14\n"
        "value, falling back to .bss/.bss_ for Kodak firmware. SP is excluded.\n";

char name[] = "MVK/MVKH address finder";
char hotkey[] = "F10";

//--------------------------------------------------------------------------
static char wanted_name[] = "C6000: Fill in MVK/MVKH references";
static char wanted_hotkey[] = "F10";

//--------------------------------------------------------------------------
//
//      PLUGIN DESCRIPTION BLOCK
//
//--------------------------------------------------------------------------
idaman plugin_t PLUGIN =
{
  IDP_INTERFACE_VERSION,
  PLUGIN_MULTI | PLUGIN_MOD, // plugin flags
  init,                 // initialize

  NULL,                 // terminate. this pointer may be NULL.

  nullptr,              // invoke through plugmod_t

  comment,              // long comment about the plugin
                        // it could appear in the status line
                        // or as a hint

  help,                 // multiline help about the plugin

  wanted_name,          // the preferred short name of the plugin
  wanted_hotkey         // the preferred hotkey to run the plugin
};

