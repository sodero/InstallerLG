//------------------------------------------------------------------------------
// util.c:
//
// Misc utility functions primarily used by the 'native' methods.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "debug.h"
#include "error.h"
#include "eval.h"
#include "exit.h"
#include "procedure.h"
#include "symbol.h"
#include "util.h"
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

//------------------------------------------------------------------------------
// Name:        ror
// Description: Rotate array of entries to the right.
// Input:       entry_p *e: Array of entries.
// Return:      -
//------------------------------------------------------------------------------
void ror(entry_p *entry)
{
    // Something to rotate?
    if(!DBG_ADDR(entry))
    {
        // Nope.
        return;
    }

    size_t lst = 0;

    // Let 'lst' be the index of the last entry.
    while(exists(entry[lst]))
    {
        lst++;
    }

    // Nothing to do if we have < 2 entries.
    if(--lst > 0)
    {
        // Save the last entry.
        entry_p last = entry[lst];

        // Shift the rest to the right.
        while(lst)
        {
            entry[lst] = entry[lst - 1];
            lst--;
        }

        // Put the saved entry first.
        entry[0] = last;
    }
}

//------------------------------------------------------------------------------
// Name:        local
// Description: Find the next context going upwards in the tree.
// Input:       entry_p entry:  The starting point.
// Return:      entry_p:        The closest context found, or
//                              NULL if no context was found.
//------------------------------------------------------------------------------
entry_p local(entry_p entry)
{
    // Go upwards until we find what we're looking for, or hit the (broken) top.
    for(entry_p contxt = DBG_ADDR(entry); contxt; contxt = contxt->parent)
    {
        if(contxt->type == CONTXT || contxt->type == CUSTOM)
        {
            return contxt;
        }

        if(contxt->parent == contxt)
        {
            dump(contxt);
            break;
        }
    }

    // Nothing:
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        global
// Description: Find the root context.
// Input:       entry_p entry:  The starting point.
// Return:      entry_p:        The root context, or NULL
//                              if no context was found.
//------------------------------------------------------------------------------
entry_p global(entry_p entry)
{
    // Go all the way up.
    for(entry_p contxt = local(entry); contxt;)
    {
        // Find the next context.
        entry_p next = local(contxt->parent);

        // If there is no higher context, we're at the global level.
        if(!next)
        {
            return contxt;
        }

        // Next level.
        contxt = next;
    }

    // Nothing:
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        parent
// Description: Find parent of a given type if such exists.
// Input:       entry_p entry:  The starting point.
//              type_t type:    The parent type.
// Return:      entry_p:        The parent, or NULL if no parent of the given
//                              type was found.
//------------------------------------------------------------------------------
static entry_p parent(entry_p entry, type_t type)
{
    // Check current level then go all the way up.
    for(entry_p cur = DBG_ADDR(entry); cur; cur = cur->parent)
    {
        // Is this parent of the correct type?
        if(cur->type == type)
        {
            // Found it.
            return cur;
        }
    }

    // Parent not found.
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        custom
// Description: Find CUSTOM parent if such exists.
// Input:       entry_p entry:  The starting point.
// Return:      entry_p:        The CUSTOM entry, or NULL
//                              if no CUSTOM was found.
//------------------------------------------------------------------------------
entry_p custom(entry_p entry)
{
    return parent(entry, CUSTOM);
}

//------------------------------------------------------------------------------
// Name:        native
// Description: Find NATIVE parent if such exists.
// Input:       entry_p entry:  The starting point.
// Return:      entry_p:        The NATIVE entry, or NULL
//                              if no NATIVE was found.
//------------------------------------------------------------------------------
entry_p native(entry_p entry)
{
    return parent(entry, NATIVE);
}

//------------------------------------------------------------------------------
// The options set by (delopts) for the rest of the script. Like in the CBM
// installer, (delopts) sets the options it names as the default options of all
// statements that follow, in place of those set by an earlier (delopts).
//------------------------------------------------------------------------------
static bool opt_dflt[OPT_LAST];

//------------------------------------------------------------------------------
// Name:        get_fake_opt
// Description: Populate option cache using fake option.
// Input:       entry_p fake:   OPT_OPTIONAL or OPT_DELOPTS.
//              entry_p *cache: Option cache.
// Return:      -
//------------------------------------------------------------------------------
static void get_fake_opt(entry_p fake, entry_p *cache)
{
    // The parser gives (optional) and (delopts) without arguments the argument
    // @null.
    entry_p arg = fake->children ? fake->children[0] : NULL;
    bool bare = !exists(arg) || (arg->type == SYMREF && arg->name &&
                !strcmp(arg->name, "@null") && !exists(fake->children[1]));

    // Like in the CBM installer, (delopts) without arguments does nothing.
    if(bare && fake->id == OPT_DELOPTS)
    {
        return;
    }

    // Like in the CBM installer, (optional) and (delopts) replace the options
    // of the statement, the default options included, and (delopts) also
    // replaces the default options of the statements that follow.
    for(size_t i = OPT_ASKUSER; i <= OPT_OKNODELETE; i++)
    {
        cache[i] = NULL;
        opt_dflt[i] = fake->id == OPT_DELOPTS ? false : opt_dflt[i];
    }

    // Without arguments, (optional) is (optional "nofail") in the CBM
    // installer.
    if(bare)
    {
        cache[OPT_NOFAIL] = fake;
        return;
    }

    static const struct { const char *name; opt_t type; } fakes[] =
    {
        { "fail", OPT_FAIL }, { "force", OPT_FORCE }, { "nofail", OPT_NOFAIL },
        { "askuser", OPT_ASKUSER }, { "oknodelete", OPT_OKNODELETE }
    };

    // Translate strings to options.
    for(size_t i = 0; exists(fake->children[i]); i++)
    {
        static entry_p save[OPT_LAST];

        // Cache may be invalidated by str().
        memcpy(save, cache, sizeof(entry_p) * OPT_LAST);
        char *name = str(fake->children[i]);
        memcpy(cache, save, sizeof(entry_p) * OPT_LAST);

        bool rm = fake->children[i]->parent->id == OPT_DELOPTS;

        for(size_t j = 0; j < sizeof(fakes) / sizeof(fakes[0]); j++)
        {
            if(!strcasecmp(name, fakes[j].name))
            {
                // Set for the rest of the script or for the statement.
                cache[fakes[j].type] = rm ? end() : fake->children[i];
                opt_dflt[fakes[j].type] = opt_dflt[fakes[j].type] || rm;
                break;
            }
        }
    }
}

//------------------------------------------------------------------------------
// Name:        prune_opt
// Description: Delete non applicable options.
// Input:       entry_p contxt: Execution context.
//              entry_p *cache: Option cache.
// Return:      -
//------------------------------------------------------------------------------
static void prune_opt(entry_p contxt, entry_p *cache)
{
    if(cache[OPT_CONFIRM])
    {
        // Make sure that we a prompt and help string.
        if(!cache[OPT_PROMPT] || !cache[OPT_HELP])
        {
            const char * msg = cache[OPT_PROMPT] ? "help" : "prompt";
            ERR_C(native(contxt), ERR_MISSING_OPTION, msg);
        }

        // The default threshold is expert.
        int32_t level = get_level(contxt), thres = LG_EXPERT;

        // Evaluate (confirm) if children exist.
        if(cache[OPT_CONFIRM]->children &&
           exists(cache[OPT_CONFIRM]->children[0]))
        {
            // Set new user threshold value.
            thres = num(cache[OPT_CONFIRM]);
        }

        // Clear cache[OPT_CONFIRM] if below threshold or fake 'yes' is set.
        if(level < thres || get_num(contxt, "@yes"))
        {
            cache[OPT_CONFIRM] = NULL;
        }
    }

    if(cache[OPT_ALL] && !cache[OPT_CONFIRM])
    {
        // Like the CBM installer (0x20ac), (all) copies the whole source,
        // (files) or not, unless (confirm) applies: then the entries are
        // picked from a list, from which (files) leaves the drawers out.
        cache[OPT_FILES] = NULL;
    }
}

//------------------------------------------------------------------------------
static void opt_fill_cache(entry_p contxt, entry_p *cache);
static void opt_fill_nested(entry_p entry, entry_p *cache);

//------------------------------------------------------------------------------
// Conditional options and what they resolved to in the current call of their
// command. Like in the CBM installer, the options of a command are decided
// once, when it's called, not again each time the option cache is filled.
//------------------------------------------------------------------------------
#define OPT_DYN 32
static struct { entry_p opt, res; } opt_dyn[OPT_DYN];
static size_t opt_dyn_nxt, opt_dyn_cnt;

// The command whose options are in the cache of opt().
static entry_p opt_last;

//------------------------------------------------------------------------------
// Options nested in a branch of an (if) or an item of a (select), refer to
// hoist(), and whether another branch ran in the current call of their
// command. Like in the CBM installer 44.10, they are not for the command then
// (#203). Until their (if) or (select) has run in the call, they are, as
// before: most commands read their options before they resolve the values
// that hold them, refer to opt_ran().
//------------------------------------------------------------------------------
#define OPT_BRN 64
static struct { entry_p opt, branch; bool off; } opt_brn[OPT_BRN];
static size_t opt_brn_cnt;

//------------------------------------------------------------------------------
// Name:        opt_branch
// Description: Note the options nested in a branch, refer to hoist().
// Input:       entry_p option:  The OPT_BRANCH option holding them.
//              entry_p branch:  The branch.
// Return:      bool:            'true' if noted, 'false' if there are too many,
//                               then they are for the command in any case.
//------------------------------------------------------------------------------
bool opt_branch(entry_p option, entry_p branch)
{
    if(opt_brn_cnt >= OPT_BRN || !option || !branch)
    {
        return false;
    }

    opt_brn[opt_brn_cnt].opt = option;
    opt_brn[opt_brn_cnt].branch = branch;
    opt_brn[opt_brn_cnt++].off = false;
    return true;
}

//------------------------------------------------------------------------------
// Name:        opt_ran
// Description: An (if) or a (select) has run: the options nested in the branch
//              it took, at any depth, are for their command until an inner
//              (if) or (select) runs, and those in its other branches no
//              longer, in this call of the command.
// Input:       entry_p par:     The parent of the branches: the (if), or the
//                               CONTXT of the items of the (select).
//              entry_p branch:  The branch taken, or NULL if none was.
// Return:      -
//------------------------------------------------------------------------------
void opt_ran(entry_p par, entry_p branch)
{
    for(size_t i = 0; par && i < opt_brn_cnt; i++)
    {
        // The branch of par that the options are in, if any, up to their
        // command.
        entry_p own = opt_brn[i].opt->parent, sub = opt_brn[i].branch;

        while(sub && sub != own && sub->parent != par)
        {
            sub = sub->parent;
        }

        bool off = sub && sub != own && sub->parent == par ? sub != branch :
                   opt_brn[i].off;

        // The options of the command change.
        if(off != opt_brn[i].off)
        {
            opt_brn[i].off = off;
            opt_last = NULL;
        }
    }
}

//------------------------------------------------------------------------------
// Name:        opt_on
// Description: Tell whether the options of an OPT_BRANCH option are for its
//              command: not if another branch ran in the current call.
// Input:       entry_p option:  The OPT_BRANCH option.
// Return:      bool:            'true' if they are, 'false' otherwise.
//------------------------------------------------------------------------------
static bool opt_on(entry_p option)
{
    for(size_t i = 0; i < opt_brn_cnt; i++)
    {
        if(opt_brn[i].opt == option)
        {
            return !opt_brn[i].off;
        }
    }

    return true;
}

//------------------------------------------------------------------------------
// Name:        opt_new_call
// Description: Forget the options of a command, and what its conditional
//              options resolved to, before the command is called (again).
// Input:       entry_p cmd:     The command.
// Return:      -
//------------------------------------------------------------------------------
void opt_new_call(entry_p cmd)
{
    // The options of the last call must not be used.
    opt_last = opt_last == cmd ? NULL : opt_last;

    // Nor the branches that weren't taken in it.
    for(size_t i = 0; i < opt_brn_cnt; i++)
    {
        entry_p own = opt_brn[i].off ? opt_brn[i].opt->parent : NULL;

        // In the CONTXT of the options of (run), (execute) and (rexx).
        own = own && own->type == CONTXT && own->id == LG_OPTCTX ?
              own->parent : own;

        opt_brn[i].off = own == cmd ? false : opt_brn[i].off;
    }

    for(size_t i = 0; opt_dyn_cnt && i < OPT_DYN; i++)
    {
        entry_p own = opt_dyn[i].opt;

        // The command an option belongs to, options may be nested.
        while(own && own->type == OPTION)
        {
            own = own->parent;
        }

        if(opt_dyn[i].opt && own == cmd)
        {
            opt_dyn[i].opt = opt_dyn[i].res = NULL;
            opt_dyn_cnt--;
        }
    }
}

//------------------------------------------------------------------------------
// Name:        opt_resolve
// Description: Resolve a conditional option once per call of its command.
// Input:       entry_p option:  OPT_IFOPT or OPT_SELOPT.
// Return:      entry_p:         What it resolves to.
//------------------------------------------------------------------------------
static entry_p opt_resolve(entry_p option)
{
    for(size_t i = 0; opt_dyn_cnt && i < OPT_DYN; i++)
    {
        if(opt_dyn[i].opt == option)
        {
            return opt_dyn[i].res;
        }
    }

    entry_p res = resolve(option);

    // The oldest is replaced when it's full.
    opt_dyn_cnt += opt_dyn[opt_dyn_nxt].opt ? 0 : 1;
    opt_dyn[opt_dyn_nxt].opt = option;
    opt_dyn[opt_dyn_nxt].res = res;
    opt_dyn_nxt = (opt_dyn_nxt + 1) % OPT_DYN;
    return res;
}

//------------------------------------------------------------------------------
// Name:        opt_cond
// Description: What a conditional option resolves to in the current call of
//              its command, the same as for the option cache of opt().
// Input:       entry_p option:  OPT_IFOPT or OPT_SELOPT.
// Return:      entry_p:         What it resolves to.
//------------------------------------------------------------------------------
entry_p opt_cond(entry_p option)
{
    // Validate input.
    LG_ASSERT(option && option->type == OPTION && (option->id == OPT_IFOPT ||
              option->id == OPT_SELOPT), end());

    return opt_resolve(option);
}
//------------------------------------------------------------------------------
// Name:        opt_push_cache
// Description: Push OPTION to cache.
// Input:       entry_p *option:  OPTION to be cached.
// Return:      -
//------------------------------------------------------------------------------
static void opt_push_cache(entry_p option, entry_p *cache)
{
    // Nested options left in a conditional option, refer to hoist(), and the
    // options of a branch. Only the options inside are cached.
    if(option->id == OPT_NESTED || option->id == OPT_BRANCH)
    {
        return;
    }

    // Transform fake options to real options.
    if(option->id == OPT_OPTIONAL || option->id == OPT_DELOPTS)
    {
        get_fake_opt(option, cache);
    }
    // Dynamic options must be resolved.
    else if(option->id == OPT_IFOPT || option->id == OPT_SELOPT)
    {
        static entry_p save[OPT_LAST];

        // Cache may be invalidated by resolve().
        memcpy(save, cache, sizeof(entry_p) * OPT_LAST);
        entry_p res = opt_resolve(option);
        memcpy(cache, save, sizeof(entry_p) * OPT_LAST);

        if(res->type != OPTION)
        {
            // Non-existing conditional path.
            return;
        }

        // Cache all options if we're in a block.
        if(res->parent->type == CONTXT)
        {
            opt_fill_cache(res->parent, cache);
        }

        // Resolved value is a real option.
        cache[res->id] = res;

        // With options nested in its value, refer to hoist().
        opt_fill_nested(res, cache);
    }
    // Don't trust the caller.
    else if(option->id >= 0 && option->id < OPT_LAST)
    {
        // Save real options as they are.
        cache[option->id] = option;
    }
    else
    {
        // Broken caller / parser.
        PANIC(option);
    }
}

//------------------------------------------------------------------------------
// Name:        opt_fill_nested
// Description: Cache options nested in the functions of an option. These are
//              moved to the command when parsing, refer to hoist(), except in
//              conditional options.
// Input:       entry_p entry:  The value of an option.
// Return:      -
//------------------------------------------------------------------------------
static void opt_fill_nested(entry_p entry, entry_p *cache)
{
    for(size_t i = 0; entry->children && exists(entry->children[i]); i++)
    {
        entry_p cur = entry->children[i];

        if(cur->type != OPTION)
        {
            opt_fill_nested(cur, cache);
        }
        else if(cur->id == OPT_NESTED)
        {
            opt_fill_cache(cur, cache);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        opt_fill_cache
// Description: Initialize option cache.
// Input:       entry_p *contxt:  Execution context / naked option.
// Return:      -
//------------------------------------------------------------------------------
static void opt_fill_cache(entry_p contxt, entry_p *cache)
{
    // The options of a branch that hasn't run in this call of the command.
    if(contxt->type == OPTION && contxt->id == OPT_BRANCH && !opt_on(contxt))
    {
        return;
    }

    // Naked option.
    if(contxt->type == OPTION)
    {
        // Push directly to cache.
        opt_push_cache(contxt, cache);

        // Check for embedded options.
        if(!contxt->children)
        {
            return;
        }
    }

    // Iterate over all options in execution context.
    for(size_t i = 0; exists(contxt->children[i]); i++)
    {
        // Children could be of any type.
        if(contxt->children[i]->type == OPTION)
        {
            // Cache current option + embedded, if any.
            opt_fill_cache(contxt->children[i], cache);
        }
        // Options nested in the value of an option that isn't conditional.
        else if(contxt->type == OPTION && contxt->id != OPT_IFOPT &&
                contxt->id != OPT_SELOPT && contxt->id != OPT_BACK)
        {
            opt_fill_nested(contxt->children[i], cache);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        opt_clear_cache
// Description: Clear option cache while taking (delopts) into account.
// Input:       entry_p *cache:  Option cache.
// Return:      -
//------------------------------------------------------------------------------
static void opt_clear_cache(entry_p *cache)
{
    // Reset all options that aren't affected by (delopts).
    for(size_t i = 0; i < OPT_ASKUSER; i++)
    {
        cache[i] = NULL;
    }

    // Reset options affected by (delopts) to their defaults. The sentinel value
    // is used for those set by (delopts).
    for(size_t i = OPT_ASKUSER; i < OPT_INIT; i++)
    {
        cache[i] = opt_dflt[i] ? end() : NULL;
    }

    // Set final sentinel.
    cache[OPT_INIT] = end();
}

//------------------------------------------------------------------------------
// Name:        opt
// Description: Find option of a given type in a context.
// Input:       entry_p contxt:  The context to search in.
//              opt_t type:      The type of option to search for.
// Return:      entry_p:         An OPTION entry if found, NULL otherwise.
//------------------------------------------------------------------------------
entry_p opt(entry_p contxt, opt_t type)
{
    static entry_p cache[OPT_LAST];

    // We need a valid context.
    if(!contxt || !contxt->children)
    {
        // Return the default if permanently set (delopts).
        return opt_dflt[type] ? end() : NULL;
    }

    // Return cached value if cache is full.
    if(contxt == opt_last)
    {
        return cache[type];
    }

    // Start from scratch with new context.
    opt_clear_cache(cache);
    opt_last = contxt;

    // Populate cache.
    opt_fill_cache(contxt, cache);

    // If in non strict mode, allow the absence of (prompt) and (help).
    if(!get_num(contxt, "@strict"))
    {
        if(!cache[OPT_HELP])
        {
            // Will be resolved as "".
            cache[OPT_HELP] = end();
        }

        if(!cache[OPT_PROMPT])
        {
            // Will be resolved as "".
            cache[OPT_PROMPT] = end();
        }
    }

    // Prune options.
    prune_opt(contxt, cache);

    // Use the (full) cache.
    return cache[type];
}

//------------------------------------------------------------------------------
// Name:        x_exists
// Description: Existence and ownership sanity check.
// Input:       entry_p contxt:  The context.
// Return:      bool:            'true' if child is valid, 'false' otherwise.
//------------------------------------------------------------------------------
static bool x_exists(entry_p contxt, entry_p child)
{
    // Make sure we have something that belongs to us.
    return exists(child) && child->parent == contxt;
}

//------------------------------------------------------------------------------
// Name:        x_name
// Description: Child sanity check.
// Input:       entry_p contxt:  The context.
// Return:      bool:            'true' if child is valid, 'false' otherwise.
//------------------------------------------------------------------------------
static bool x_name(entry_p child)
{
    // All but CONTXT and NUMBER are named.
    return child->name || (child->type == CONTXT || child->type == NUMBER);
}

//------------------------------------------------------------------------------
// Name:        x_children
// Description: Context sanity check.
// Input:       entry_p contxt:  The context.
// Return:      bool:            'true' if context is valid, 'false' otherwise.
//------------------------------------------------------------------------------
static bool x_children(entry_p contxt)
{
    // A CONTXT must have room for children.
    return contxt->type != CONTXT || contxt->children;
}

//------------------------------------------------------------------------------
// Name:        x_sane
// Description: Sanity check to verify that we have the required number of
//              children or symbols needed and that these are valid. This
//              might fail if we're out of memory or if the parser is broken.
// Input:       entry_p contxt:  The context.
//              type_t:          NATIVE or SYMBOL.
//              size_t cnt:      The number of children / symbols needed.
// Return:      bool:            'true' if context is valid, 'false' otherwise.
//------------------------------------------------------------------------------
static bool x_sane(entry_p contxt, type_t type, size_t cnt)
{
    // Verification of symbols or children.
    entry_p *vec = type == NATIVE ? contxt->children : contxt->symbols;

    // Array of cnt or more, and if NATIVE, a resolved value is needed.
    if((cnt && !vec) || (contxt->type == NATIVE && (!contxt->resolved ||
       (contxt->resolved->type == STRING && !contxt->resolved->name))))
    {
        dump(contxt);
        return false;
    }

    // Expect at least cnt children.
    for(size_t i = 0; i < cnt; i++)
    {
        // Make sure we have something, and that it belongs to us.
        if(!x_exists(contxt, vec[i]))
        {
            dump(contxt);
            return false;
        }

        // Make sure that names exist, if applicable.
        if(!x_name(vec[i]))
        {
            dump(vec[i]);
            return false;
        }

        // Make sure that there's room for children, if applicable.
        if(!x_children(vec[i]))
        {
            dump(vec[i]);
            return false;
        }
    }

    // We're OK;
    return true;
}

//------------------------------------------------------------------------------
// Name:        c_sane
// Description: Context sanity check used by the NATIVE functions to verify
//              that we have at least the number of children needed and that
//              these are valid. If this fails it means that we have a parser
//              or an out of memory problem.
// Input:       entry_p contxt:  The context.
//              size_t cnt:      The number of children necessary.
// Return:      bool:            'true' if context is valid, 'false' otherwise.
//------------------------------------------------------------------------------
bool c_sane(entry_p contxt, size_t cnt)
{
    return global(contxt) && x_sane(contxt, NATIVE, cnt);
}

//------------------------------------------------------------------------------
// Name:        s_sane
// Description: Context sanity check used by the NATIVE functions to verify
//              that we have at least the number of symbols needed and that
//              these are valid. If this fails it means that we have a parser
//              or an out of memory problem.
// Input:       entry_p contxt:  The context.
//              size_t cnt:      The number of symbols necessary.
// Return:      bool:            'true' if context is valid, 'false' otherwise.
//------------------------------------------------------------------------------
bool s_sane(entry_p contxt, size_t cnt)
{
    return global(contxt) && contxt->symbols &&
           x_sane(contxt, SYMBOL, cnt);
}

//------------------------------------------------------------------------------
// Name:        set_num
// Description: Give an existing numerical variable a new value. Please note
//              that the variable must exist and that the current resolved
//              value must be a NUMBER, if not, this function will silently
//              fail.
// Input:       entry_p contxt:  The context.
//              char *var:       The name of the variable.
//              int32_t val:     The new value of the variable.
// Return:      -
//------------------------------------------------------------------------------
void set_num(entry_p contxt, char *var, int32_t val)
{
    // Dummy reference used for searching.
    static entry_t ref = { .type = SYMREF };

    // Validate input.
    LG_ASSERT(contxt && var, LG_VOID);

    // Name and reparent.
    ref.parent = contxt;
    ref.name = var;

    // Find whatever 'var' is.
    entry_p sym = find_symbol(&ref);

    // This should be a symbol and it should be a resolved numerical one.
    if(sym && sym->type == SYMBOL && sym->resolved &&
       sym->resolved->type == NUMBER)
    {
        // Success.
        sym->resolved->id = val;
    }
}

//------------------------------------------------------------------------------
// Name:        get_num
// Description: Get the value of an existing numerical variable. Please note
//              that the variable must exist and that the current resolved value
//              must be a NUMBER.
// Input:       entry_p contxt:  The context.
//              char *var:       The name of the variable.
// Return:      int32_t:         The value of the variable or zero if the
//                               variable can't be found.
//------------------------------------------------------------------------------
int32_t get_num(entry_p contxt, char *var)
{
    // Validate input.
    LG_ASSERT(contxt && var, 0);

    // Dummy reference used for searching.
    static entry_t ref = { .type = SYMREF };

    // Name and reparent dummy.
    ref.parent = contxt;
    ref.name = var;

    // Find whatever 'var' is.
    entry_p sym = find_symbol(&ref);

    // This should be a symbol. And it should be a resolved numerical one.
    if(sym && sym->type == SYMBOL && sym->resolved &&
       sym->resolved->type == NUMBER)
    {
        // Success.
        return sym->resolved->id;
    }

    // Failure.
    return 0;
}

//------------------------------------------------------------------------------
// Name:        get_level
// Description: Get the user level that decides which requesters are shown.
//              Installer 44.10 keeps this level apart from @user-level: the
//              word at -12241(a4), set from DEFUSER / MINUSER at startup
//              (0x19c84 .. 0x1a036) and tested by the requesters (ASKBOOL at
//              0x113d8). It writes @user-level only in (welcome) (0x18b3e) and
//              (user) (0x9882), which set both. So a script that reads
//              @user-level before its (welcome) gets 0 (NOVICE), while the
//              requesters follow DEFUSER (AmiNotis at AVERAGE skips its
//              questions). InstallerLG does the same, but also honours a
//              (set @user-level ...), which 44.10 doesn't (see symbol.c).
// Input:       entry_p contxt:  The context.
// Return:      int32_t:         The user level.
//------------------------------------------------------------------------------
int32_t get_level(entry_p contxt)
{
    return get_num(contxt, LG_LEVEL);
}

//------------------------------------------------------------------------------
// Name:        set_level
// Description: Set the user level: both @user-level and the level that the
//              requesters follow (see get_level()).
// Input:       entry_p contxt:  The context.
//              int32_t lvl:     The new user level.
// Return:      -
//------------------------------------------------------------------------------
void set_level(entry_p contxt, int32_t lvl)
{
    set_num(contxt, "@user-level", lvl);
    set_num(contxt, LG_LEVEL, lvl);
}

//------------------------------------------------------------------------------
// Name:        get_str
// Description: Get the value of an existing string variable. Please note
//              that the variable must exist and that the current resolved
//              value must be a STRING.
// Input:       entry_p contxt:  The context.
//              char *var:       The name of the variable.
// Return:      char *:          The value of the variable or an empty string
//                               if the variable can't be found.
//------------------------------------------------------------------------------
char *get_str(entry_p contxt, char *var)
{
    // Validate input.
    LG_ASSERT(contxt && var, "");

    // Dummy reference used to find the variable.
    static entry_t ref = { .type = SYMREF };

    // Name and reparent dummy.
    ref.name = var;
    ref.parent = contxt;

    // Find whatever 'v' is.
    entry_p sym = find_symbol(&ref);

    // This should be a symbol. And it should be a resolved string.
    if(sym && sym->type == SYMBOL && sym->resolved && sym->resolved->name &&
       sym->resolved->type == STRING)
    {
        // Success.
        return sym->resolved->name;
    }

    // Failure.
    return "";
}

//------------------------------------------------------------------------------
// Name:        h_optstr_cat
// Description: get_optstr helper. Append a string to another.
// Input:       char **ret:        The string so far, replaced by a longer one.
//              size_t *len:       Its length, updated.
//              const char *add:   The string to append.
// Return:      bool:              'false' if out of memory.
//------------------------------------------------------------------------------
static bool h_optstr_cat(char **ret, size_t *len, const char *add)
{
    size_t cnt = strlen(add);
    char *cat = DBG_ALLOC(calloc(*len + cnt + 1, 1));

    if(!cat)
    {
        // Out of memory.
        return false;
    }

    memcpy(cat, *ret, *len);
    memcpy(cat + *len, add, cnt);
    free(*ret);
    *ret = cat;
    *len += cnt;
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_optstr_add
// Description: get_optstr helper. Append the strings of an option of a given
//              type, or of the options of that type that a conditional option
//              gives, to a string.
// Input:       entry_p option:    An option.
//              opt_t type:        The option type.
//              char **ret:        The string so far, replaced by a longer one.
//              size_t *len:       Its length, updated.
// Return:      bool:              'false' if out of memory.
//------------------------------------------------------------------------------
static bool h_optstr_add(entry_p option, opt_t type, char **ret, size_t *len)
{
    // Like the CBM installer, use the options that an (if) or a (select) among
    // the options gives too, in their order, also when nested. The conditional
    // option is resolved once per call, as for the option cache.
    if(option->id == OPT_IFOPT || option->id == OPT_SELOPT)
    {
        entry_p res = opt_cond(option), top = option;

        // The items of a (select) are in a block of their own.
        if(option->id == OPT_SELOPT && option->children &&
           exists(option->children[0]) && exists(option->children[1]))
        {
            top = option->children[1];
        }

        // Nothing on this path.
        if(res->type != OPTION)
        {
            return true;
        }

        // Find the branch of the (if) or the item of the (select) that the
        // value comes from; an (if) resolves to the last option of a branch.
        while(res->parent && res->parent != top)
        {
            res = res->parent;
        }

        if(!res->parent)
        {
            // Not one of ours.
            return true;
        }

        if(res->type != CONTXT)
        {
            // A single option.
            return h_optstr_add(res, type, ret, len);
        }

        // A block of options. Other things in it have been evaluated already.
        for(size_t i = 0; exists(res->children[i]); i++)
        {
            if(res->children[i]->type == OPTION &&
               !h_optstr_add(res->children[i], type, ret, len))
            {
                return false;
            }
        }

        return true;
    }

    if(option->id != (int32_t) type)
    {
        // Not what we're looking for.
        return true;
    }

    // Evaluate the option and append its string.
    char *cur = get_chlstr(option, false);
    bool done = cur && h_optstr_cat(ret, len, cur);

    free(cur);
    return done;
}

//------------------------------------------------------------------------------
// Name:        get_optstr
// Description: Concatenate all the strings in all the options of a given type,
//              including those that conditional options give.
// Input:       entry_p contxt:    The context.
//              opt_t type:        The option type.
// Return:      char *:            A concatenation of all the strings found, ""
//                                 if there are none, NULL if out of memory.
//------------------------------------------------------------------------------
char *get_optstr(entry_p contxt, opt_t type)
{
    // Validate input.
    LG_ASSERT(contxt && contxt->children, NULL);

    size_t len = 0;
    char *ret = DBG_ALLOC(calloc(1, 1));

    // Evaluate options once, in their order.
    for(entry_p *child = contxt->children; ret && exists(*child); child++)
    {
        if((*child)->type == OPTION && !h_optstr_add(*child, type, &ret, &len))
        {
            // Out of memory.
            free(ret);
            ret = NULL;
        }
    }

    // Success or out of memory.
    return ret;
}

//------------------------------------------------------------------------------
// Name:        h_chlstr_value
// Description: get_chlstr helper: does a child give a value? Options don't,
//              nor does an empty CONTXT or the one that holds the options of
//              (run), (execute) and (rexx), refer to LG_OPTCTX. Any other
//              CONTXT is a block of statements.
// Input:       entry_p entry:  The child.
// Return:      bool:           'true' if it gives a value, else 'false'.
//------------------------------------------------------------------------------
static bool h_chlstr_value(entry_p entry)
{
    if(entry->type == OPTION)
    {
        return false;
    }

    if(entry->type != CONTXT)
    {
        return true;
    }

    // The options of (run), or an empty CONTXT, give nothing.
    return entry->id != LG_OPTCTX && entry->children &&
           exists(entry->children[0]);
}

//------------------------------------------------------------------------------
// Name:        get_chlstr
// Description: Concatenate the string representations of all children of a
//              context that are not options. A block, ((cat "a") "b"), gives
//              the value of its last statement, as in the CBM installer:
//              SetupLJ runs (run ((cat "copy UEL to " #interface))). The
//              CONTXT that holds the options of (run), (execute) and (rexx)
//              is no block, refer to LG_OPTCTX.
// Input:       entry_p contxt:  The context.
//              bool pad:        Whitespace padding.
// Return:      char *:          The concatenation of the string representations
//                               of all non option children of 'contxt'.
//------------------------------------------------------------------------------
char *get_chlstr(entry_p contxt, bool pad)
{
    // We don't really need anything to concatenate but we expect a sane contxt.
    LG_ASSERT(c_sane(contxt, 0), NULL);

    // Concatenation.
    entry_p *child = contxt->children;
    size_t cnt = 0;

    // We might not have any children.
    if(child)
    {
        // Count children that are not options.
        while(child && exists(*child))
        {
            cnt += h_chlstr_value(*child) ? 1 : 0;
            child++;
        }
    }

    if(!cnt)
    {
        // No children to concatenate.
        return DBG_ALLOC(strdup(""));
    }

    // Return value.
    char *ret = NULL;

    // Allocate memory to hold one string pointer per child.
    char **stv = DBG_ALLOC(calloc(cnt + 1, sizeof(char *)));

    // Exit on OOM.
    LG_ASSERT(stv, NULL);

    // Total length.
    size_t len = 0;

    // Save copies of all strings so that we don't evaluate children twice
    // and thereby set of side effects more than once. A pointer is not
    // enough: the string may belong to an entry that a later evaluation
    // changes, such as the result of a procedure that is called again.
    size_t ndx = 0;

    for(child = contxt->children; ndx < cnt; child++)
    {
        entry_p cur = *child;

        // Ignore options, (message "a" (help "h")) shows "a".
        if(!h_chlstr_value(cur))
        {
            continue;
        }

        // Evaluate in order, first to last, since evaluation can have side
        // effects that later children depend on. Increase total string
        // length as we go. Also, include padding if necessary.
        char *val = DBG_ALLOC(strdup(str(cur)));

        // Free what we have on OOM.
        if(!val)
        {
            while(ndx > 0)
            {
                free(stv[--ndx]);
            }

            free(stv);
            PANIC(contxt);
            return NULL;
        }

        stv[ndx++] = val;
        len += strlen(val) + (pad ? 1 : 0);
    }

    // Memory to hold the full concatenation.
    ret = len ? DBG_ALLOC(calloc(len + 1, 1)) : NULL;

    if(ret)
    {
        // The concatenation, 'stv' is null terminated.
        for(ndx = 0; stv[ndx]; ndx++)
        {
            strncat(ret, stv[ndx], len + 1 - strlen(ret));

            // Is padding applicable?
            if(pad && stv[ndx + 1])
            {
                // Insert whitespace.
                strncat(ret, " ", len + 1 - strlen(ret));
            }
        }
    }
    else
    {
        // No data to concatenate.
        ret = DBG_ALLOC(strdup(""));
    }

    // Free the copies before returning.
    for(size_t cur = 0; stv[cur]; cur++)
    {
        free(stv[cur]);
    }

    free(stv);

    // We could be in any state here, success or panic.
    return ret;
}

//------------------------------------------------------------------------------
// Name:        set_str
// Description: Give an existing string variable a new value. Please note
//              that the variable must exist and that the current resolved
//              value must be a STRING, if not, this function will silently
//              fail.
// Input:       entry_p contxt:  The context.
//              char *var:       The name of the variable.
//              char *val:       The new value of the variable.
// Return:      -
//------------------------------------------------------------------------------
void set_str(entry_p contxt, char *var, char *val)
{
    // Validate input.
    LG_ASSERT(contxt && var, LG_VOID);

    // Dummy reference used for searching.
    static entry_t ref = { .type = SYMREF };

    // Name and reparent dummy.
    ref.parent = contxt;
    ref.name = var;

    // Find whatever 'v' is.
    entry_p sym = find_symbol(&ref);

    // This should be a symbol. And it
    // should be a resolved string.
    if(sym && sym->type == SYMBOL && sym->resolved &&
       sym->resolved->type == STRING)
    {
        // Taking ownership of 'val'.
        free(sym->resolved->name);
        sym->resolved->name = val;
        return;
    }

    // Owned but not stored, e.g. if the script has set 'var' to a number.
    free(val);
}

//------------------------------------------------------------------------------
// Name:        dump_indent
// Description: Refer to dump below.
// Input:       entry_p entry:  The tree to print.
//              size_t indent:     Indentation level.
// Return:      -
//------------------------------------------------------------------------------
static void dump_indent(entry_p entry, size_t indent)
{
    // Indentation galore.
    char ind[] = "\t\t\t\t\t\t\t\t\t\t\t\t\t\t\t\0";

    // Going backwards to go forward.
    char *type = ind + sizeof(ind) - 1 - indent;
    type = type < ind ? ind : type;

    // NULL is a valid value.
    if(!entry)
    {
        OUT("NULL\n\n");
        return;
    }

    // Data type descriptions.
    const char *tps[] = { "NUMBER", "STRING", "SYMBOL", "SYMREF", "NATIVE",
                          "OPTION", "CUSTOM", "CUSREF", "CONTXT", "DANGLE" };

    // All entries have a type, a parent and an ID.
    OUT("%s\n", tps[entry->type]);
    OUT("%sThis:%p\n", type, (void *) entry);
    OUT("%sParent:%p\n", type, (void *) entry->parent);
    OUT("%sId:\t%d\n", type, entry->id);

    // Most, but not all, have a name.
    if(entry->name)
    {
        OUT("%sName:\t%s\n", type, entry->name);
    }

     // Natives and cusrefs have callbacks.
    if(entry->call)
    {
        OUT("%sCall:\t%d\n", type, entry->call != NULL);
    }

    // Functions / symbols can be 'resolved'.
    if(entry->resolved)
    {
        OUT("%sRes:\t", type);

        // Pretty print the 'resolved' entry, last / default return value
        // and values referred to by symbols.
        dump_indent(entry->resolved, indent + 1);
    }

    // Pretty print all children.
    if(entry->children)
    {
        for(entry_p *chl = entry->children; exists(*chl); chl++)
        {
            OUT("%sChl:\t", type);
            dump_indent(*chl, indent + 1);
        }
    }

    // Pretty print all symbols.
    if(entry->symbols)
    {
        for(entry_p *sym = entry->symbols; exists(*sym); sym++)
        {
            OUT("%sSym:\t", type);
            dump_indent(*sym, indent + 1);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        dump
// Description: Pretty print the complete tree in 'entry'.
// Input:       entry_p entry:  The tree to print.
// Return:      -
//------------------------------------------------------------------------------
void dump(entry_p entry)
{
    static entry_p last;

    // Don't duplicate.
    if(entry != last)
    {
        // Start with no indentation.
        dump_indent(entry, 0);

        // Remember this one.
        last = entry;
    }
}

#define LG_BUFSIZ (BUFSIZ + PATH_MAX + 1)
static char buf[LG_BUFSIZ];
static const char *buf_usr;

//------------------------------------------------------------------------------
// Name:        buf_raw
// Description: Unsafe access to temporary buffer.
// Input:       -
// Return:      char *: Buffer pointer.
//------------------------------------------------------------------------------
char *buf_raw(void)
{
    if(buf_usr)
    {
        // Buffer shouldn't be locked.
        DBG("Invalid peek. Lock owned by %s\n", buf_usr ? buf_usr : "NULL");
    }

    // Return buffer no matter what.
    return buf;
}

//------------------------------------------------------------------------------
// Name:        buf_get
// Description: Safe access to temporary buffer. Initial call will lock buffer.
// Input:       const char *usr: Unique string pointer used as key.
// Return:      char *: Buffer pointer.
//------------------------------------------------------------------------------
char *buf_get(const char *usr)
{
    // Lock buffer if it's unlocked.
    if(!buf_usr)
    {
        buf_usr = usr;
        return buf;
    }

    // The lock should belong to the caller.
    if(buf_usr != usr)
    {
        // The lock doesn't belong to the caller.
        DBG("Invalid lock by %s. Lock owned by %s\n", usr ? usr : "NULL",
            buf_usr ? buf_usr : "NULL");
    }

    // Return buffer no matter what.
    return buf;
}

//------------------------------------------------------------------------------
// Name:        buf_put
// Description: Unlock temporary buffer.
// Input:       const char *usr: Unique string pointer used as key.
// Return:      char *: Buffer pointer.
//------------------------------------------------------------------------------
char *buf_put(const char *usr)
{
    // Unlock buffer if the lock belongs to the caller.
    if(buf_usr == usr)
    {
        buf_usr = NULL;
        return buf;
    }

    // The lock doesn't belong to the caller.
    DBG("Invalid unlock by %s. Lock owned by %s\n", usr ? usr : "NULL",
        buf_usr ? buf_usr : "NULL");

    // Return buffer no matter what.
    return buf;
}

//------------------------------------------------------------------------------
// Name:        buf_len
// Description: Get length of temporary buffer.
// Input:       -
// Return:      size_t: Buffer size.
//------------------------------------------------------------------------------
size_t buf_len(void)
{
    return sizeof(buf) - 1;
}

//------------------------------------------------------------------------------
// Name:        dbg_alloc
// Description: Used by DBG_ALLOC to provide more info when failing to allocate
//              memory and to fail deliberately when testing.
// Input:       int32_t line: Source code line.
//              const char *file: Source code file.
//              void *mem: Pointer to allocated memory.
// Return:      void *: Pointer to allocated memory or NULL.
//------------------------------------------------------------------------------
#if defined(FAIL_LINE_ALLOC) && defined(FAIL_FILE_ALLOC)
void *dbg_alloc(int32_t line, const char *file, void *mem)
{
    // Fail deliberately if file and line defines match.
    if(line == FAIL_LINE_ALLOC && !strcmp(file, FAIL_FILE_ALLOC))
    {
        free(mem);
        return NULL;
    }

    // No match. Pass this on.
    return mem;
}
#endif

//------------------------------------------------------------------------------
// Name:        dbg_fopen
// Description: Used by DBG_FOPEN to provide more info when failing to open
//              files and to fail deliberately when testing.
// Input:       int32_t line: Source code line.
//              const char *file: Source code file.
//              FILE *hand: File handle.
// Return:      FILE *: File handle or NULL.
//------------------------------------------------------------------------------
#if defined(FAIL_LINE_FOPEN) && defined(FAIL_FILE_FOPEN)
FILE *dbg_fopen(int32_t line, const char *file, FILE *hand)
{
    // Fail deliberately if file and line defines match.
    if(hand && line == FAIL_LINE_FOPEN && !strcmp(file, FAIL_FILE_FOPEN))
    {
        fclose(hand);
        return NULL;
    }

    // No match. Pass this on.
    return hand;
}
#endif

//------------------------------------------------------------------------------
// Name:        dbg_dopen
// Description: Used by DBG_DOPEN to provide more info when failing to open
//              directories and to fail deliberately when testing.
// Input:       int32_t line: Source code line.
//              const char *file: Source code file.
//              DIR *hand: Directory handle.
// Return:      DIR *: Directory handle or NULL.
//------------------------------------------------------------------------------
#if defined(FAIL_LINE_DOPEN) && defined(FAIL_FILE_DOPEN)
DIR *dbg_dopen(int32_t line, const char *file, DIR *hand)
{
    // Fail deliberately if file and line defines match.
    if(hand && line == FAIL_LINE_DOPEN && !strcmp(file, FAIL_FILE_DOPEN))
    {
        closedir(hand);
        return NULL;
    }

    // No match. Pass this on.
    return hand;
}
#endif

//------------------------------------------------------------------------------
// Name:        native_find
// Description: Find the first occurrence of callback in AST that the skip
//              function doesn't skip.
// Input:       entry_p contxt:         CONTXT.
//              call_t func:            Callback.
//              bool (*skip)(entry_p):  Skip this one?
// Return:      entry_p:                NATIVE callback if found, NULL
//                                      otherwise.
//------------------------------------------------------------------------------
entry_p native_find(entry_p contxt, call_t func, bool (*skip)(entry_p))
{
    if(!contxt)
    {
        // Not here.
        return NULL;
    }

    // Statements and symbols, procedures included.
    entry_p *lst[] = { contxt->children, contxt->symbols };

    for(size_t i = 0; i < sizeof(lst) / sizeof(lst[0]); i++)
    {
        // Iterate over all entries and recur, depth first.
        for(entry_p *cur = lst[i]; cur && exists(*cur); cur++)
        {
            if((*cur)->type == NATIVE && (*cur)->call == func && !skip(*cur))
            {
                // It exists.
                return *cur;
            }

            entry_p entry = native_find(*cur, func, skip);

            if(entry)
            {
                return entry;
            }
        }
    }

    // Not found.
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        native_exists
// Description: Find first occurrence of callback in AST.
// Input:       entry_p contxt:  CONTXT.
// Return:      entry_p:         NATIVE callback if found, NULL otherwise.
//------------------------------------------------------------------------------
entry_p native_exists(entry_p contxt, call_t func)
{
    if(!contxt)
    {
        // Not here.
        return NULL;
    }

    // Nothing found yet.
    entry_p entry = NULL;

    if(contxt->children)
    {
        // Iterate over all children and recur if needed.
        for(entry_p *cur = contxt->children; exists(*cur) && !entry; cur++)
        {
            if((*cur)->type == NATIVE && (*cur)->call == func)
            {
                // It exists.
                return *cur;
            }

            // Recur, depth first.
            entry = native_exists(*cur, func);
        }
    }

    if(!entry && contxt->symbols)
    {
        // Iterate over all symbols and recur if needed.
        for(entry_p *cur = contxt->symbols; exists(*cur) && !entry; cur++)
        {
            if((*cur)->type == NATIVE && (*cur)->call == func)
            {
                // It exists.
                return *cur;
            }

            // Recur, depth first.
            entry = native_exists(*cur, func);
        }
    }

    // NATIVE or NULL.
    return entry;
}

//------------------------------------------------------------------------------
// Name:        num_children
// Description: Get number of children in vector.
// Input:       entry_p *vec: Vector containing children.
// Return:      size_t:       The number of children in vector.
//------------------------------------------------------------------------------
size_t num_children(entry_p *vec)
{
    // Counter.
    size_t count = 0;

    // Count the number children.
    while(vec && exists(vec[count]))
    {
        count++;
    }

    // Total count.
    return count;
}

//------------------------------------------------------------------------------
// Name:        con
// Description: Find the CONTXT of the options of (run), (execute) and (rexx),
//              not a block among their values, refer to LG_OPTCTX.
// Input:       entry_p contxt: Execution context.
// Return:      entry_p:        Sub context if found, NULL otherwise.
//------------------------------------------------------------------------------
entry_p con(entry_p contxt)
{
    if(!contxt || !contxt->children)
    {
        return NULL;
    }

    // Find the context of the options among children.
    for(size_t cur = 0; exists(contxt->children[cur]); cur++)
    {
        if(contxt->children[cur]->type == CONTXT &&
           contxt->children[cur]->id == LG_OPTCTX)
        {
            return contxt->children[cur];
        }
    }

    // No context found.
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        exists
// Description: Verify that an entry exists.
// Input:       entry_p entry: The entry to be verified.
// Return:      bool:          If entry exists, 'true', 'false' otherwise..
//------------------------------------------------------------------------------
bool exists(entry_p entry)
{
    return entry && entry != end();
}

//------------------------------------------------------------------------------
// Name:        str_to_userlevel
// Description: Convert userlevel strings to numeric userlevel.
// Input:       const char *user: Userlevel string representation.
//              int32_t def:      Default value used if translation fails.
// Return:      int32_t:              Numeric Userlevel.
//------------------------------------------------------------------------------
int32_t str_to_userlevel(const char *user, int32_t def)
{
    // NULL is a valid value. Return default.
    if(!user)
    {
        return def;
    }

    // Case insensitive 'NOVICE'
    if(*user == '0' || strcasecmp(user, "novice") == 0)
    {
        return LG_NOVICE;
    }

    // Case insensitive 'AVERAGE'
    if(*user == '1' || strcasecmp(user, "average") == 0)
    {
        return LG_AVERAGE;
    }

    // Case insensitive 'EXPERT'
    if(*user == '2' || strcasecmp(user, "expert") == 0)
    {
        return LG_EXPERT;
    }

    // Not a userlevel. Return default user.
    return def;
}

//------------------------------------------------------------------------------
// Name:        h_defined
// Description: Is there a procedure or a variable with this name in this part
//              of the script? (name ..) with a variable is a format string
//              expression, refer to n_gosub().
// Input:       entry_p contxt:  The script, or a part of it.
//              const char *name: The name.
// Return:      bool:            True if there is, false otherwise.
//------------------------------------------------------------------------------
static bool h_defined(entry_p contxt, const char *name)
{
    if(!contxt || !name)
    {
        return false;
    }

    if((contxt->type == CUSTOM || contxt->type == SYMBOL) && contxt->name &&
       !strcasecmp(contxt->name, name))
    {
        return true;
    }

    for(entry_p *cur = contxt->children; cur && exists(*cur); cur++)
    {
        if(h_defined(*cur, name))
        {
            return true;
        }
    }

    for(entry_p *cur = contxt->symbols; cur && exists(*cur); cur++)
    {
        if(h_defined(*cur, name))
        {
            return true;
        }
    }

    return false;
}

//------------------------------------------------------------------------------
// Name:        h_callable
// Description: Can the Commodore Installer execute (name ..)? Yes if there is
//              a procedure or a variable with this name in the script, or if
//              it might be one of the variables the Commodore Installer
//              predefines, @default-dest and the others, TRUE and FALSE. Not
//              the ones InstallerLG adds for (optional), such as 'force':
//              (force) fails there. When in doubt, yes: a syntax check must
//              never be stricter than the Commodore Installer. With (symbolset)
//              in the script, any name might be a variable.
// Input:       entry_p top:     The script.
//              const char *name: The name.
// Return:      bool:            True if it can, false otherwise.
//------------------------------------------------------------------------------
static bool h_callable(entry_p top, const char *name)
{
    for(entry_p *cur = top->children; cur && exists(*cur); cur++)
    {
        if(h_defined(*cur, name))
        {
            return true;
        }
    }

    // (diskimage) is a statement of the Commodore Installer 43.3 that
    // InstallerLG doesn't have.
    return !name || *name == '@' || !strcasecmp(name, "true") ||
           !strcasecmp(name, "false") || !strcasecmp(name, "diskimage") ||
           native_exists(top, n_symbolset);
}

//------------------------------------------------------------------------------
// Name:        h_calls
// Description: Is there a call to a procedure in this part of the script?
// Input:       entry_p contxt:  A part of the script.
// Return:      bool:            True if there is, false otherwise.
//------------------------------------------------------------------------------
static bool h_calls(entry_p contxt)
{
    if(contxt && contxt->type == CUSREF)
    {
        return true;
    }

    for(entry_p *cur = contxt ? contxt->children : NULL; cur && exists(*cur); cur++)
    {
        if(h_calls(*cur))
        {
            return true;
        }
    }

    return false;
}

//------------------------------------------------------------------------------
// Name:        h_ending
// Description: Is there a procedure with an (exit) or an (abort) in this part
//              of the script?
// Input:       entry_p contxt:  A part of the script.
// Return:      bool:            True if there is, false otherwise.
//------------------------------------------------------------------------------
static bool h_ending(entry_p contxt)
{
    if(contxt && contxt->type == NATIVE && contxt->call == n_procedure &&
       (native_exists(contxt, n_exit) || native_exists(contxt, n_abort)))
    {
        return true;
    }

    for(entry_p *cur = contxt ? contxt->children : NULL; cur && exists(*cur); cur++)
    {
        if(h_ending(*cur))
        {
            return true;
        }
    }

    for(entry_p *cur = contxt ? contxt->symbols : NULL; cur && exists(*cur); cur++)
    {
        if(h_ending(*cur))
        {
            return true;
        }
    }

    return false;
}

//------------------------------------------------------------------------------
// Name:        h_may_end
// Description: Might the script end with this statement? If it has an (exit)
//              or an (abort), even in a condition, or calls a procedure while
//              some procedure has one, what follows might never run.
// Input:       entry_p ent:     A statement.
//              entry_p top:     The script.
// Return:      bool:            True if it might, false otherwise.
//------------------------------------------------------------------------------
static bool h_may_end(entry_p ent, entry_p top)
{
    if(ent->type == NATIVE && (ent->call == n_exit || ent->call == n_abort))
    {
        return true;
    }

    if(native_exists(ent, n_exit) || native_exists(ent, n_abort))
    {
        return true;
    }

    if(!h_calls(ent))
    {
        return false;
    }

    return h_ending(top);
}

//------------------------------------------------------------------------------
// Name:        h_top_error
// Description: Refer to top_error(). Walk a sequence of statements.
// Input:       entry_p contxt:  A sequence of statements.
//              entry_p top:     The script.
//              bool *done:      Set when the script ends here, (exit).
// Return:      entry_p:         The failing statement, or NULL.
//------------------------------------------------------------------------------
static entry_p h_top_error(entry_p contxt, entry_p top, bool *done)
{
    for(entry_p *cur = contxt->children; cur && exists(*cur); cur++)
    {
        entry_p ent = *cur;

        // A block of statements, or statements moved out of the options of
        // a command by lift(), run in order.
        if(ent->type == CONTXT)
        {
            entry_p err = h_top_error(ent, top, done);

            if(err || *done)
            {
                return err;
            }

            continue;
        }

        // (swing <statements>) of InstallerNG runs its statements in order,
        // refer to n_gosub(), unless the script has a procedure of that name.
        if(ent->type == CUSREF && ent->name && !strcasecmp(ent->name, "swing") &&
           !h_callable(top, ent->name))
        {
            entry_p err = h_top_error(ent, top, done);

            if(err || *done)
            {
                return err;
            }

            continue;
        }

        // A CBM run-time error that the parser let through, or a call to a
        // procedure that doesn't exist.
        if((ent->type == NATIVE && ent->call == n_deferred) ||
           (ent->type == CUSREF && !h_callable(top, ent->name)))
        {
            return ent;
        }

        // A procedure definition runs nothing.
        if(ent->type == NATIVE && ent->call == n_procedure)
        {
            continue;
        }

        // What follows might never run if the script can end here.
        if(h_may_end(ent, top))
        {
            *done = true;
            return NULL;
        }
    }

    return NULL;
}

//------------------------------------------------------------------------------
// Name:        top_error
// Description: Find a statement that fails whenever the script is executed:
//              one at the top level of the script, not in a condition, loop,
//              (trap) or procedure, that the Commodore Installer only reports
//              when executing it, such as (tackon) with three arguments, a
//              value where (set) needs a variable name or a call to a function
//              that doesn't exist. Such a script can never be installed. Only
//              if nothing before it might end the script, refer to h_may_end():
//              a syntax check must never be stricter than the Commodore
//              Installer.
// Input:       entry_p contxt:  The script.
//              err_t *type:     The error the statement gives.
// Return:      entry_p:         The statement, or NULL if there is none.
//------------------------------------------------------------------------------
entry_p top_error(entry_p contxt, err_t *type)
{
    bool done = false;
    entry_p ent = contxt ? h_top_error(contxt, contxt, &done) : NULL;

    if(ent && type)
    {
        // The error type is the argument of n_deferred().
        *type = ent->type == CUSREF ? ERR_UNDEF_FNC :
                ent->children && exists(ent->children[0]) ?
                (err_t) ent->children[0]->id : ERR_VAL_INVALID;
    }

    return ent;
}
