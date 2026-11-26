//
// PPC Helper
//
// helps by automatically setting up common stack variables and such
// in a function. This makes it easier to see the stack variables
// used inside a function as well as the arguements passed to that function
//

#include <ida.hpp>
#include <idp.hpp>
#include <auto.hpp>
#include <name.hpp>
#include <bytes.hpp>
#include <loader.hpp>
#include <kernwin.hpp>
#include <frame.hpp>
#include <typeinf.hpp>

#include <allins.hpp>

#define PPC_HELPER_VERSION    "v1.0"


int PPCHelper_ConvertFunction(func_t* pFunc)
{
    ea_t start = pFunc->start_ea;
    ea_t end = pFunc->end_ea;
//    struc_t* p_frame = get_frame(pFunc);

    const int MAX_REGS = 32;
    bool is_reg_saved[MAX_REGS];    // r0 - r31
    for (int i=0; i<MAX_REGS; i++)
        is_reg_saved[i] = false;
    bool is_arg_saved[MAX_REGS];    // r0 - r31
    for (int i=0; i<MAX_REGS; i++)
        is_arg_saved[i] = false;

    // process function from start to end
    for (ea_t ea=start; ea<end; ea+=4)
    {
        // get mnemonic
        qstring mnem, tmp;
        if (!print_insn_mnem(&tmp, ea))
            return false;
        tag_remove(&mnem, tmp.c_str());
        if (auto pos=mnem.find('.'); pos != qstring::npos)
            mnem.resize(pos);

        // prepare cmd struct for this address
        insn_t cmd;
        decode_insn(&cmd, ea);

        // fix mnemonic for "bl"
        if (cmd.itype == PPC_b && (cmd.auxpref & 8))
            mnem = "bl";
        // fix mnemonic for "blr"
        else if (cmd.itype == PPC_balways && cmd.auxpref == 0x500)
            mnem = "blr";


        // handle register saving
        if ((mnem == "stdu" || mnem == "std") &&
            cmd.Op1.type == o_reg &&
            cmd.Op2.type == o_displ &&
            cmd.Op1.reg < MAX_REGS &&
            !is_reg_saved[cmd.Op1.reg] &&
            cmd.Op2.reg == 1) // 1 == "sp"
        {
            int src_reg = cmd.Op1.reg;
            ea_t offset  = cmd.Op2.addr;
            char name[256];
            if (src_reg == 0)
                qsnprintf(name, sizeof(name), "save_lr");
            else if (src_reg == 1)
                qsnprintf(name, sizeof(name), "save_sp");
            else
                qsnprintf(name, sizeof(name), "save_r%d", src_reg);
            define_stkvar_ea(start, name, sval_t(int32(offset)), tinfo_t(BTF_UINT64));
            is_reg_saved[cmd.Op1.reg] = true;
            //msg("%08X : stdu %%r%d, %d(%%r%d)\n", (unsigned int)ea, src_reg, offset, dst_reg);
        }

        // handle arg saving
        else if (mnem == "mr" &&
                 cmd.Op1.type == o_reg &&
                 cmd.Op2.type == o_reg &&
                 cmd.Op2.reg < MAX_REGS &&
                 !is_arg_saved[cmd.Op2.reg] &&
                 cmd.Op2.reg >= 3)    // args begin at r3
        {
            int dst_reg = cmd.Op1.reg;
            int src_reg = cmd.Op2.reg;
            char canon[256];
            qsnprintf(canon, sizeof(canon), "%%r%d", dst_reg);
            char name[256];
            qsnprintf(name, sizeof(name), "arg%d", src_reg-3);
            add_regvar(pFunc, start, end, canon, name, NULL);
            is_arg_saved[cmd.Op2.reg] = true;
            //msg("%08X : mr   %%r%d, %%r%d\n", (unsigned int)ea, dst_reg, src_reg);
        }

        // if a function is called, then no more args can be saved
        else if (mnem == "bl")
        {
            break;
        }
    }

    // process function from start to end
    bool is_in_return_point = false;
    for (ea_t ea=end-4; ea>start; ea-=4)
    {
        // get mnemonic
        qstring mnem, tmp;
        if (!print_insn_mnem(&tmp, ea))
            return false;
        tag_remove(&mnem, tmp.c_str());
        if (auto pos=mnem.find('.'); pos != qstring::npos)
            mnem.resize(pos);

        // prepare cmd struct for this address
        insn_t cmd;
        decode_insn(&cmd, ea);

        // fix mnemonic for "bl"
        if (cmd.itype == PPC_b && (cmd.auxpref & 8))
            mnem = "bl";
        // fix mnemonic for "blr"
        else if (cmd.itype == PPC_balways && cmd.auxpref == 0x500)
        {
            mnem = "blr";
            is_in_return_point = true;
        }

        // look for possible return register
        else if (is_in_return_point &&
                 mnem == "mr" &&
                 cmd.Op1.type == o_reg &&
                 cmd.Op2.type == o_reg &&
                 cmd.Op1.reg == 3)    // return value is in r3
        {
            int src_reg = cmd.Op2.reg;
            char canon[256];
            qsnprintf(canon, sizeof(canon), "%%r%d", src_reg);
            add_regvar(pFunc, start, end, canon, "ret", NULL);
        }
    }

    // analyse area to refresh any changes
    plan_and_wait(start, end);

    return 0;
}



struct ppchelper_plugin_t : public plugmod_t
{
    bool idaapi run(size_t param) override;
};

plugmod_t *idaapi PluginStartup()
{
    return PH.id == PLFM_PPC ? new ppchelper_plugin_t : nullptr;
}

bool idaapi ppchelper_plugin_t::run(size_t param)
{
    if (param == 0)
    {
        // convert the current function
        func_t* p_func = get_func(get_screen_ea());
        if (p_func == NULL)
        {
            msg("Not in a function, so can't run PPC Helper!\n");
            return false;
        }
        PPCHelper_ConvertFunction(p_func);
    }
    else if (param == 1)
    {
        // convert all functions in the database

        // get address of first function
        func_t* p_func;
        ea_t ea = inf_get_min_ea();
        p_func = get_func(ea);
        if (!p_func)
            p_func = get_next_func(ea);

        // process all function
        while( p_func)
        {
            // Analysis can invalidate the func_t pointer. Keep the address.
            ea_t start = p_func->start_ea;
            PPCHelper_ConvertFunction(p_func);

            // get next function
            p_func = get_next_func(start);
        }
    }
    else
    {
        msg("Unknown mode - Please set the mode of execution in the plugins.cfg file\n");
        return false;
    }

    return true;
}



/***************************************************************************************************
*
*    Strings required for IDA Pro's PLUGIN descriptor block
*
***************************************************************************************************/

const char G_PLUGIN_COMMENT[]   =    "PPC Helper";
const char G_PLUGIN_HELP[]      =    "This plugin assists in setting up common stack variables andf arguements for a function\n";
const char G_PLUGIN_NAME[]      =    "PPC Helper: Current Function";
const char G_PLUGIN_HOTKEY[]    =    "F11";



/***************************************************************************************************
*
*    This 'PLUGIN' data block is how IDA Pro interfaces with this plugin.
*
***************************************************************************************************/
idaman plugin_t PLUGIN =
{
    // values
    IDP_INTERFACE_VERSION,
    PLUGIN_MULTI | PLUGIN_MOD, // plugin flags

    // functions
    PluginStartup,            // initialize
    nullptr,           // terminate. this pointer may be NULL.
    nullptr,               // invoke plugin

    // strings
    (char*)G_PLUGIN_COMMENT,  // long comment about the plugin (may appear on status line or as a hint)
    (char*)G_PLUGIN_HELP,     // multiline help about the plugin
    (char*)G_PLUGIN_NAME,     // the preferred short name of the plugin, used by menu system
    (char*)G_PLUGIN_HOTKEY    // the preferred hotkey to run the plugin
};

