//------------------------------------------------------------------------------
// symbol.c:
//
// Symbol manipulation
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "eval.h"
#include "symbol.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>

//------------------------------------------------------------------------------
// Name:        h_copy_deep
// Description: Do a deep copy of an entry.
// Input:       entry_p entry:      The entry to be copied.
// Return:      entry_p:            A copy of 'entry' or NULL on failure.
//------------------------------------------------------------------------------
static entry_p h_copy_deep(entry_p entry)
{
    entry_p copy = DBG_ALLOC(malloc(sizeof(entry_t)));

    // Exit on OOM.
    LG_ASSERT(copy, NULL);

    // Do a straight copy of everything.
    memmove(copy, entry, sizeof(entry_t));

    // Copy string value if there is one.
    if(entry->name)
    {
        copy->name = DBG_ALLOC(strdup(entry->name));

        if(!copy->name && PANIC(entry))
        {
            free(copy);
            return NULL;
        }
    }

    return copy;
}

//------------------------------------------------------------------------------
// Name:        h_set_find
// Description: n_set helper. Find symbol with a given name in symbol array.
// Input:       entry_p contxt:     Execution context.
//              const char *name:   Symbol name.
// Return:      entry_p:            The symbol if found, NULL otherwise.
//------------------------------------------------------------------------------
static entry_p h_set_find(entry_p contxt, const char *name)
{
    if(!contxt || !contxt->symbols || !name)
    {
        // No search possible.
        return NULL;
    }

    // Iterate over all symbols in the current context.
    for(entry_p *cur = contxt->symbols; exists(*cur); cur++)
    {
        if(!strcasecmp((*cur)->name, name))
        {
            // Found it.
            return *cur;
        }
    }

    // Not found.
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        h_level
// Description: After a (set) or (symbolset) of @user-level, make the
//              requesters follow it too (see get_level() in util.c). Installer
//              44.10 only sets the variable, its requesters don't change.
// Input:       entry_p contxt:     Execution context.
//              const char *name:   The name of the symbol that was set.
// Return:      -
//------------------------------------------------------------------------------
static void h_level(entry_p contxt, const char *name)
{
    if(name && !strcasecmp(name, "@user-level"))
    {
        set_num(contxt, LG_LEVEL, get_num(contxt, "@user-level"));
    }
}

//------------------------------------------------------------------------------
// Name:        h_set_global
// Description: n_set helper. Give a global variable, named, a value, for a (set)
//              of a lazy parameter whose argument is that variable, see
//              lazy_var(). Like a plain (set), this replaces whatever has the
//              name in the global table, a variable or a procedure, see push().
//              The new variable is owned by the root, like those of init().
// Input:       entry_p contxt:     Execution context.
//              const char *name:   The name of the variable.
//              entry_p res:        The value, owned by the variable after.
// Return:      -
//------------------------------------------------------------------------------
static void h_set_global(entry_p contxt, const char *name, entry_p res)
{
    entry_p var = new_esymbol(DBG_ALLOC(strdup(name)));

    if(!var)
    {
        // Never delete the static end().
        if(res != end())
        {
            del(res);
        }

        PANIC(contxt);
        return;
    }

    // Never reparent the static end().
    var->resolved = res;

    if(res != end())
    {
        res->parent = var;
    }

    // On OOM, push() deletes 'var' and its value.
    var->parent = global(contxt);
    (void) push(global(contxt), var);
}

//------------------------------------------------------------------------------
// Name:        h_set_local
// Description: n_set helper. Give a local variable (@@name) a value, in the
//              frame of the running call of the procedure around the (set),
//              see find_local() in eval.c. The variable is owned by the frame.
// Input:       entry_p frm:        The frame, a CONTXT.
//              const char *name:   The name of the variable.
//              entry_p res:        The value, owned by the variable after, or
//                                  the expression of a lazy variable.
//              bool lzy:           'true' if the variable is lazy.
// Return:      -
//------------------------------------------------------------------------------
static void h_set_local(entry_p frm, const char *name, entry_p res, bool lzy)
{
    entry_p var = h_set_find(frm, name);

    if(!var)
    {
        var = new_esymbol(DBG_ALLOC(strdup(name)));

        if(!var || !append(&frm->symbols, var))
        {
            del(var);

            // Never delete the static end() or an expression.
            if(!lzy && res != end())
            {
                del(res);
            }

            PANIC(frm);
            return;
        }

        var->parent = frm;
    }
    else if(var->resolved && var->resolved->parent == var)
    {
        del(var->resolved);
    }

    var->type = lzy ? LSYMBOL : ESYMBOL;
    var->resolved = res;

    // Never reparent the static end() or an expression.
    if(!lzy && res != end())
    {
        res->parent = var;
    }
}

//------------------------------------------------------------------------------
// (set <varname> <value> [<varname2> <value2> ...])
//      sets the variable `<varname>' to the indicated value.
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_set(entry_p contxt)
{
    // We need at least one symbol. The CBM installer tolerates constructs such
    // as (set a). In that case 'a' will simply be ignored.
    C_SANE(0, NULL); S_SANE(1);

    // Function argument symbol value tuples.
    entry_p *sym = contxt->symbols, *val = contxt->children;

    while(exists(*sym) && exists(*val))
    {
        entry_p res = end();

        // A (set ^x ...), where ^x isn't a lazy parameter, makes a lazy
        // variable: the symbol refers to the expression, which runs at each
        // reference, see lazy() in eval.c.
        bool lzy = (*sym)->type == LSYMBOL, lzv = lzy && !find_lazy(*sym);

        if(lzv)
        {
            res = *val;
        }
        else
        {
            // Resolve the RHS value.
            entry_p rhs = resolve(*val);

            if(DID_ERR)
            {
                // Unresolvable.
                return end();
            }

            // A RHS without a value, such as a variable that isn't set (sloppy
            // mode), an (if) or (while) that runs no statement or an empty
            // procedure, is end(). The LHS gets it too, the way CBM Installer
            // 44.10 empties the LHS instead of keeping its value.
            if(rhs != end())
            {
                // Do a deep copy the resolved RHS.
                res = h_copy_deep(rhs);

                // Exit on OOM.
                LG_ASSERT(res, end());

                // Reparent.
                res->parent = *sym;
            }
        }

        // A (set ^v ...) of a lazy parameter whose argument is a variable sets
        // that variable instead, see lazy_var() in eval.c.
        const char *var = NULL;
        entry_p frm = NULL;

        // A local variable (@@name) is set in the frame of the running call
        // of the procedure around the (set). Outside of one, it's global.
        entry_p fn = (*sym)->call ? custom(contxt) : NULL,
                *loc = fn ? frame(fn) : NULL;

        if(lzy && lazy_var(*sym, &var, &frm))
        {
            if(!var)
            {
                // Never delete the static end().
                if(res != end())
                {
                    del(res);
                }

                ERR(ERR_NOT_A_SYMBOL, (*sym)->name);
                return end();
            }

            if(frm)
            {
                h_set_local(frm, var, res, false);
            }
            else
            {
                h_set_global(contxt, var, res);
                h_level(contxt, var);
            }
        }
        else if(loc)
        {
            h_set_local(*loc, (*sym)->name, res, lzv);
        }
        else
        {
            // Create global reference, unless it's there.
            if((*sym)->resolved != res)
            {
                del((*sym)->resolved);
                (*sym)->resolved = res;
            }

            // Push cannot fail in this context.
            push(global(contxt), *sym);
            (*sym)->parent = contxt;

            // A (set @user-level ...) changes the requesters' level too.
            h_level(contxt, (*sym)->name);
        }

        // We're at the end of the list when both are NULL or end(). A lazy
        // variable has no value yet, so the (set) has none either.
        if(*(++sym) == *(++val))
        {
            return lzv ? end() : res;
        }
    }

    // Broken list of tuples.
    return end();
}

//------------------------------------------------------------------------------
// Name:        h_symbolset_exists
// Description: Update symbol in current context.
// Input:       entry_p contxt:     Execution context.
//              entry_p esm:        Existing symbol.
//              entry_p res:        New resolved value.
// Return:      entry_p:            The existing symbol.
//------------------------------------------------------------------------------
static entry_p n_symbolset_exists(entry_p contxt, entry_p esm, entry_p res)
{
    // Replace resolved value of existing symbol.
    del(esm->resolved);
    esm->resolved = res;

    // Push cannot fail in this context.
    push(global(contxt), esm);

    // Never reparent the static end().
    if(res != end())
    {
        res->parent = esm;
    }

    // Pass the result.
    return res;
}

//------------------------------------------------------------------------------
// Name:        h_symbolset_new
// Description: Create new named symbol in current context.
// Input:       entry_p contxt:     Execution context.
//              const char *:       Symbol name.
//              entry_p res:        Initial resolved value.
// Return:      entry_p:            The newly created symbol.
//------------------------------------------------------------------------------
static entry_p n_symbolset_new(entry_p contxt, const char *lhs, entry_p res)
{
    // Append new symbol to current context.
    entry_p nsm = new_esymbol(DBG_ALLOC(strdup(lhs)));

    if(!nsm || !append(&contxt->symbols, nsm))
    {
        del(nsm);
        del(res);

        // Fallback.
        return end();
    }

    // Reparent (never the static end()) and create global reference.
    nsm->resolved = res;

    if(res != end())
    {
        res->parent = nsm;
    }

    // Push cannot fail in this context.
    push(global(contxt), nsm);
    nsm->parent = contxt;

    // Pass the result.
    return res;
}

//------------------------------------------------------------------------------
// (symbolset <symbolname> <expression>)
//     assign a value to a variable named by the string result of
//     `<symbolname>' (V42.9)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_symbolset(entry_p contxt)
{
    // We need at least one symbol. The CBM installer tolerates constructs such
    // as (symbolset "a"). In that case 'a' will simply be ignored.
    C_SANE(1, NULL); S_SANE(0);

    entry_p ret = end();

    // Iterate over all name value tuples
    for(size_t cur = 1; exists(C_ARG(cur)) && exists(C_ARG(cur + 1)); cur += 2)
    {
        // Resolve LHS and RHS.
        const char *lhs = str(C_ARG(cur));
        entry_p rhs = resolve(C_ARG(cur + 1));

        if(DID_ERR)
        {
            // Unresolvable.
            return end();
        }

        // Do a deep copy the resolved RHS. A RHS without a value, end(), is
        // set as it is, as in (set).
        entry_p res = (rhs != end()) ? h_copy_deep(rhs) : end();

        // Exit on OOM.
        LG_ASSERT(res, end());

        // Does this symbol already exist?
        entry_p esm = h_set_find(contxt, lhs);

        // Create new or update existing symbol.
        ret = esm ? n_symbolset_exists(contxt, esm, res) :
                    n_symbolset_new(contxt, lhs, res);

        // A (symbolset "@user-level" ...) changes the requesters' level too.
        h_level(contxt, lhs);
    }

    // Return the last RHS.
    return ret;
}

//------------------------------------------------------------------------------
// (symbolval <symbolname>)
//     returns the value of the symbol named by the string expression
//     `<symbolname>' (V42.9)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_symbolval(entry_p contxt)
{
    // We need one argument, the name of the symbol.
    C_SANE(1, NULL);

    // Initialize and resolve dummy.
    entry_t entry = { .type = ESYMREF, .id = contxt->id, .name = str(C_ARG(1)),
                      .parent = contxt };
    entry_p ret = resolve(&entry);

    // Return the resolved value if the symbol could be found.
    if(NOT_ERR)
    {
        return ret;
    }

    // Symbol not found.
    R_NUM(LG_FALSE);
}
