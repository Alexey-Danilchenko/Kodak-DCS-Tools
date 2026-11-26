#pragma once

#include <bytes.hpp>
#include <typeinf.hpp>

// Shared local-type operations for the two firmware loaders. Offsets and sizes
// at this boundary are bytes; the IDA 9 UDT API uses bits.
namespace dcs_ida
{
inline tid_t create_named_enum(const char *name, flags64_t flags)
{
    tinfo_t type;
    if (type.get_named_type(name))
        return type.is_enum() ? type.get_tid() : BADNODE;
    enum_type_data_t data;
    data.bte |= 3; // 4-byte firmware enum, independent of the host ABI.
    data.set_enum_radix(flags == hex_flag() ? 16 : 10, false);
    if (!type.create_enum(data) || type.set_named_type(nullptr, name) != TERR_OK)
        return BADNODE;
    return type.get_tid();
}

inline tinfo_code_t add_enum_value(tid_t id, const char *name, uint64 value)
{
    tinfo_t type;
    if (!type.get_type_by_tid(id))
        return TERR_BAD_TYPE;
    return type.add_edm(name, value);
}

inline bool create_named_udt(tinfo_t &type, const char *name, bool is_union = false)
{
    udt_type_data_t data;
    data.is_union = is_union;
    data.taudt_bits = is_union ? 0 : TAUDT_FIXED;
    if (!type.create_udt(data) || type.set_named_type(nullptr, name) != TERR_OK)
        return false;
    // Reopen as a reference so member edits are saved in the database.
    return type.get_named_type(name);
}

inline tinfo_code_t add_member(tinfo_t &structure, const char *name,
                               uint64 offset, flags64_t flags,
                               const opinfo_t *info, uint64 size,
                               const char *comment = nullptr)
{
    tinfo_t type;
    if (info != nullptr && is_struct(flags))
        type.get_type_by_tid(info->tid);
    else if (info != nullptr && is_enum0(flags))
        type.get_type_by_tid(info->ec.tid);
    else if (is_off0(flags))
    {
        ptr_type_data_t pointer;
        pointer.obj_type = tinfo_t(BT_VOID);
        pointer.taptr_bits = TAPTR_PTR32;
        type.create_ptr(pointer);
    }
    else
        get_tinfo_by_flags(&type, flags);
    if (type.empty())
        type = tinfo_t(BTF_UINT8);
    size_t element_size = type.get_size();
    if (element_size == 0 || element_size == BADSIZE || size == 0)
        return TERR_BAD_SIZE;
    if (size != element_size)
    {
        if (size % element_size != 0)
            return TERR_BAD_SIZE;
        tinfo_t array;
        if (!array.create_array(type, size / element_size))
            return TERR_BAD_TYPE;
        type = array;
    }
    udm_t member(name, type, offset * 8);
    member.repr.from_opinfo(flags, 0, info, nullptr);
    if (comment != nullptr)
        member.cmt = comment;
    return structure.add_udm(member);
}
}
