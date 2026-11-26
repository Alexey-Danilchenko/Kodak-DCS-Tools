// Optional integration check. Run on a temporary copy of a firmware file.
#include <ida.hpp>
#include <idp.hpp>
#include <idalib.hpp>
#include <auto.hpp>
#include <loader.hpp>
#include <segment.hpp>
#include <funcs.hpp>
#include <kernwin.hpp>
#include "ida_types.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <iostream>

static void check(bool ok, const char *message)
{
    if (!ok)
    {
        std::cerr << "FAIL: " << message << std::endl;
        std::exit(1);
    }
}

static void check_local_types()
{
    tid_t id = dcs_ida::create_named_enum("dcs_smoke_enum", dec_flag());
    check(id != BADNODE, "create enum");
    check(dcs_ida::add_enum_value(id, "dcs_smoke_value", 42) == TERR_OK, "add enum value");
    tinfo_t enumeration;
    check(enumeration.get_type_by_tid(id) && enumeration.get_size() == 4, "4-byte enum");
    enum_type_data_t values;
    check(enumeration.get_enum_details(&values) && values.size() == 1
          && values[0].value == 42, "enum value persisted");

    tinfo_t structure;
    check(dcs_ida::create_named_udt(structure, "dcs_smoke_struct"), "create fixed struct");
    check(dcs_ida::add_member(structure, "word", 2, word_flag(), nullptr, 2, "register") == TERR_OK,
          "member at explicit unaligned offset");
    opinfo_t pointer;
    pointer.ri.flags = REF_OFF32;
    pointer.ri.target = BADADDR;
    pointer.ri.base = 0;
    pointer.ri.tdelta = 0;
    check(dcs_ida::add_member(structure, "pointers", 8, off_flag() | dword_flag(), &pointer, 8) == TERR_OK,
          "array of 32-bit pointers");
    tinfo_t saved;
    check(saved.get_named_type("dcs_smoke_struct") && saved.get_size() == 16, "fixed layout persisted");
    udm_t member;
    check(saved.get_udm(&member, "word") >= 0 && member.offset == 16 && member.cmt == "register",
          "member bit offset and comment");
    check(saved.get_udm(&member, "pointers") >= 0 && member.type.is_array()
          && member.type.get_array_element().get_size() == 4, "firmware pointer size");
    opinfo_t string_info;
    string_info.strtype = STRTYPE_C;
    check(dcs_ida::add_member(structure, "text", 16, strlit_flag(), &string_info, 8) == TERR_OK,
          "character array member");
    check(saved.get_named_type("dcs_smoke_struct") && saved.get_udm(&member, "text") >= 0
          && member.repr.is_strlit(), "string representation persisted");
    tinfo_t union_type;
    check(dcs_ida::create_named_udt(union_type, "dcs_smoke_union", true), "create union");
    check(dcs_ida::add_member(union_type, "wide", 0, dword_flag(), nullptr, 4) == TERR_OK
          && dcs_ida::add_member(union_type, "small", 0, byte_flag(), nullptr, 1) == TERR_OK
          && union_type.get_size() == 4, "overlapping union members");
}

void check_tms6_analysis();

static void check_database(bool ppc)
{
    char loader[MAXSTR];
    get_loader_name(loader, sizeof(loader));
    std::printf("Loader: %s; processor: %s; segments: %d\n", loader, inf_get_procname().c_str(), get_segm_qty());
    check(std::string(loader).find(ppc ? "dcs-bin" : "dcs-dsp") != std::string::npos, "custom loader selected");
    check(PH.id == (ppc ? PLFM_PPC : PLFM_TMSC6), "processor selected");
    check(inf_is_32bit_exactly(), "32-bit firmware application");
    tinfo_t pointer_type;
    check(pointer_type.create_ptr(tinfo_t(BT_VOID)) && pointer_type.get_size() == 4,
          "default firmware pointers are 32-bit");
    check(get_segm_qty() > 0, "firmware segments created");
    for (segment_t *segment = get_first_seg(); segment != nullptr; segment = get_next_seg(segment->start_ea))
        check(segment->bitness == 1, "32-bit firmware segment");
    tinfo_t tags;
    check(tags.get_named_type("TIFF_TAGS") && tags.is_enum(), "TIFF tag enum created");
    if (ppc)
    {
        check(inf_is_be(), "big-endian PowerPC firmware");
        tinfo_t immr;
        check(immr.get_named_type("immr_t"), "IMMR register type created");
        udm_t member;
        check(immr.get_udm(&member, "SIUMCR") >= 0 && member.offset == 0 && member.size == 32,
              "IMMR register layout");
    }
    check_local_types();
    // Finish analysis before exercising the database plugins.
    auto_wait();
#ifdef DCS_TEST_TMS6
    if (!ppc)
        check_tms6_analysis();
#endif
    func_t *function = get_next_func(inf_get_min_ea());
    check(function != nullptr, "firmware functions analyzed");
    set_screen_ea(function->start_ea);
    const char *names[] = { ppc ? "ppc2c" : "offset-finder", ppc ? "ppchelper" : nullptr };
    for (const char *name : names)
    {
        if (name == nullptr)
            continue;
        plugin_t *plugin = load_plugin(name);
        check(plugin != nullptr, "load plugin");
        check((plugin->flags & PLUGIN_MULTI) != 0 && plugin->run == nullptr && plugin->term == nullptr,
              "per-database plugin interface");
        check(run_plugin(plugin, ppc ? 1 : 0), "run plugin");
        std::printf("Plugin passed: %s\n", name);
    }
}

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: ida-smoke <temporary-firmware-copy> <bin|dsp>" << std::endl;
        return 2;
    }
    check(std::string(argv[2]) == "bin" || std::string(argv[2]) == "dsp", "loader mode");
    check(init_library() == 0, "initialize IDA library");
    enable_console_messages(true);
    bool ppc = std::string(argv[2]) == "bin";
    const char *args = ppc ? "-c -T\"Kodak DCS firmware binary\"" : "-c -T\"Kodak DSP (COFF2 for TMS320C6x) binary\"";
    // Reopen a second database in the same process to exercise module teardown
    // and ensure loader/type state does not carry across database lifetimes.
    for (int pass = 0; pass < 2; ++pass)
    {
        check(open_database(argv[1], false, args) == 0, "load firmware");
        check_database(ppc);
        close_database(false);
    }
    std::puts("PASS: firmware, types, analysis, and plugins");
    return 0;
}
