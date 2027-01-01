//------------------------------------------------------------------------------
// procedure.c:
//
// Management of user defined procedures
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "eval.h"
#include "procedure.h"
#include "strop.h"
#include "util.h"
#include <string.h>

//------------------------------------------------------------------------------
// Name:        h_gosub_fmt
// Description: Helper for n_gosub. Handling one of those strange CBM Installer
//              features / bugs. The syntax of user defined procedure calls and
//              string formatting is ambiguous, so that a function call such as
//              (f1 a1 a2 ... ) is transformed into a format string expression
//              ("%ld%ld" a1 a2 ...) if the function ('f1') is not defined and
//              a symbol ('f1') that can be resolved as a format string exists.
//              In strict mode this isn't allowed. The CBM installer does the
//              same with a variable that holds a string (0x9730); a name that
//              isn't set is an error there.
// Input:       entry_p contxt: Execution context.
// Return:      entry_p:        Resolved STRING result.
//------------------------------------------------------------------------------
static entry_p h_gosub_fmt(entry_p contxt)
{
    if(!contxt->resolved)
    {
        // Create resolved value on the first invocation.
        contxt->resolved = new_string(DBG_ALLOC(strdup("")));

        if(!contxt->resolved)
        {
            return end();
        }

        // Reparent the resolved value.
        contxt->resolved->parent = contxt;
    }

    // Save name to be able to resolve the format string multiple times.
    char *old = contxt->name;

    // Set format, type and callback to mimic a ("%ld" ..) function call.
    contxt->call = n_fmt;
    contxt->type = NATIVE;
    contxt->name = get_str(contxt, contxt->name);

    // Resolve the things we've stitched together.
    entry_p res = resolve(contxt);

    // Restore name to be able to resolve the format string multiple times.
    contxt->name = old;
    contxt->call = n_gosub;
    contxt->type = CUSREF;

    return res;
}

//------------------------------------------------------------------------------
// Name:        h_gosub_predef
// Description: Helper for n_gosub. Whether a variable is one of the option
//              names that InstallerLG sets for (optional), such as 'fail', and
//              still has the value it got then. They aren't variables in the
//              CBM installer, so calling them is calling a name that isn't set
//              (TragicWB-1.3: (fail "...")).
// Input:       entry_p sym:    A SYMBOL.
// Return:      bool:           'true' if it is, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_gosub_predef(entry_p sym)
{
    static const char *nam[] = { "fail", "nofail", "oknodelete", "force",
                                 "askuser" };

    for(size_t i = 0; i < sizeof(nam) / sizeof(nam[0]); i++)
    {
        if(!strcasecmp(sym->name, nam[i]))
        {
            entry_p val = sym->resolved;
            return val && val->type == STRING && val->name &&
                   !strcmp(val->name, nam[i]);
        }
    }

    return false;
}

//------------------------------------------------------------------------------
// Name:        h_param_set
// Description: Give a parameter of a user defined procedure a copy of a value.
//              The parameters are global variables (see n_gosub()).
// Input:       entry_p par:    The parameter, a SYMBOL.
//              entry_p val:    The value.
// Return:      bool:           'true' on success, 'false' if out of memory.
//------------------------------------------------------------------------------
static bool h_param_set(entry_p par, entry_p val)
{
    entry_p res = DBG_ALLOC(malloc(sizeof(entry_t)));

    if(!res)
    {
        return false;
    }

    // Copy and free the resources from the last invocation, if any.
    memmove(res, val, sizeof(entry_t));
    res->name = res->name ? DBG_ALLOC(strdup(res->name)) : NULL;
    res->parent = par;
    del(par->resolved);
    par->resolved = res;
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_lazy_par
// Description: Tell whether a parameter of a user defined procedure is lazy
//              (^name, an extension of InstallerLG), see n_gosub().
// Input:       entry_p par:    The parameter, a SYMBOL.
// Return:      bool:           'true' if lazy, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_lazy_par(entry_p par)
{
    return par->name && *par->name == '^';
}

//------------------------------------------------------------------------------
// Name:        h_lazy_fn
// Description: Find the user defined procedure that an argument of a lazy
//              parameter was written in, see lazy().
// Input:       entry_p arg:    The argument.
// Return:      entry_p:        The procedure, a CUSTOM, or NULL if the argument
//                              wasn't written in a procedure.
//------------------------------------------------------------------------------
static entry_p h_lazy_fn(entry_p arg)
{
    entry_p fn = local(arg);

    while(fn && fn->type != CUSTOM)
    {
        fn = local(fn->parent);
    }

    return fn;
}

//------------------------------------------------------------------------------
// Name:        h_lazy_swap
// Description: Swap the values of the lazy parameters of the procedure that an
//              argument was written in with those they had when it was passed,
//              see lazy().
// Input:       entry_p fn:     The procedure, a CUSTOM, or NULL.
//              entry_p thk:    The argument, a LAZY.
// Return:      -
//------------------------------------------------------------------------------
static void h_lazy_swap(entry_p fn, entry_p thk)
{
    if(!fn || !fn->symbols || !thk->symbols)
    {
        return;
    }

    for(size_t i = 0; exists(fn->symbols[i]); i++)
    {
        if(h_lazy_par(fn->symbols[i]))
        {
            entry_p val = fn->symbols[i]->resolved;
            fn->symbols[i]->resolved = thk->symbols[i];
            thk->symbols[i] = val;
        }
    }
}

//------------------------------------------------------------------------------
// Name:        lazy
// Description: Resolve the argument of a lazy parameter, see n_gosub(). Its
//              names are those of the code that it was written in: if that's
//              the body of a procedure, the lazy parameters of that procedure
//              have the values they had when the argument was passed, also
//              when the procedure has been called again since, by recursion.
// Input:       entry_p thk:    The argument, a LAZY.
// Return:      entry_p:        The resolved value.
//------------------------------------------------------------------------------
entry_p lazy(entry_p thk)
{
    entry_p arg = thk->resolved;

    // An argument that refers to itself. Stop instead of running out of stack,
    // naming the line of the command the argument was written in.
    if(thk->id)
    {
        entry_p cmd = arg;

        while(cmd && cmd->type != NATIVE && cmd->type != CUSREF)
        {
            cmd = cmd->parent;
        }

        ERR_C(cmd, ERR_MAX_DEPTH, thk->parent ? thk->parent->name : "");
        return end();
    }

    entry_p fn = h_lazy_fn(arg);
    h_lazy_swap(fn, thk);
    thk->id = 1;
    entry_p res = resolve(arg);
    thk->id = 0;
    h_lazy_swap(fn, thk);
    return res;
}

//------------------------------------------------------------------------------
// Name:        lazy_var
// Description: For a (set) of a lazy parameter, see n_gosub(): find the
//              variable that the caller passed, as the caller names it, also
//              when that is a lazy parameter of the caller, passed on.
// Input:       entry_p ref:        The symbol of the (set), a SYMBOL.
//              const char **var:   The name of the variable, or NULL if the
//                                  argument isn't a variable.
// Return:      bool:               'true' if 'ref' names a lazy parameter,
//                                  'false' otherwise.
//------------------------------------------------------------------------------
bool lazy_var(entry_p ref, const char **var)
{
    entry_p par = find_lazy(ref);

    if(!par)
    {
        return false;
    }

    entry_p thk = par->resolved;
    *var = NULL;

    // No argument, or one that isn't a variable, or one that refers to itself.
    if(!thk || thk->type != LAZY || thk->resolved->type != SYMREF || thk->id)
    {
        return true;
    }

    // A variable of the caller, or a lazy parameter of the caller with the
    // value it had when it was passed, see lazy().
    entry_p arg = thk->resolved, fn = h_lazy_fn(arg);
    h_lazy_swap(fn, thk);
    thk->id = 1;

    if(!lazy_var(arg, var))
    {
        *var = arg->name;
    }

    thk->id = 0;
    h_lazy_swap(fn, thk);
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_lazy_set
// Description: Give a lazy parameter an argument for a call, see n_gosub(). The
//              value it had before is kept, to be given back after the call.
// Input:       entry_p par:    The parameter, a SYMBOL.
//              entry_p arg:    The argument as written by the caller.
// Return:      bool:           'true' on success, 'false' if out of memory.
//------------------------------------------------------------------------------
static bool h_lazy_set(entry_p par, entry_p arg)
{
    entry_p fn = h_lazy_fn(arg);
    size_t cnt = 0;

    // The values of the lazy parameters of the procedure the argument was
    // written in, if any, as they are now, see lazy().
    for(entry_p *sym = fn ? fn->symbols : NULL; sym && exists(*sym); sym++)
    {
        cnt++;
    }

    entry_p thk = DBG_ALLOC(calloc(1, sizeof(entry_t)));
    entry_p *old = DBG_ALLOC(calloc(2, sizeof(entry_p)));
    entry_p *val = cnt ? DBG_ALLOC(calloc(cnt + 1, sizeof(entry_p))) : NULL;

    if(!thk || !old || (cnt && !val))
    {
        free(thk);
        free(old);
        free(val);
        return false;
    }

    for(size_t i = 0; i < cnt; i++)
    {
        val[i] = h_lazy_par(fn->symbols[i]) ? fn->symbols[i]->resolved : NULL;
    }

    // The argument and the values are not owned by the LAZY, refer to del().
    thk->type = LAZY;
    thk->resolved = arg;
    thk->symbols = val;
    thk->children = old;
    thk->parent = par;
    old[0] = par->resolved;
    par->resolved = thk;
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_lazy_restore
// Description: Give the lazy parameters of a procedure back the values they had
//              before a call, see n_gosub().
// Input:       entry_p fn:     The procedure, a CUSTOM.
//              entry_p *ina:   The arguments of the call.
//              size_t cnt:     The number of arguments given to parameters.
// Return:      -
//------------------------------------------------------------------------------
static void h_lazy_restore(entry_p fn, entry_p *ina, size_t cnt)
{
    for(size_t i = 0; i < cnt && exists(fn->symbols[i]) && exists(ina[i]); i++)
    {
        entry_p par = fn->symbols[i], thk = par->resolved;

        if(h_lazy_par(par) && thk && thk->type == LAZY && thk->parent == par)
        {
            par->resolved = thk->children[0];
            thk->children[0] = NULL;
            del(thk);
        }
    }
}

//------------------------------------------------------------------------------
// (<procedure-name>)
//
// Trampoline function for invoking user defined procedures.
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_gosub(entry_p contxt)
{
    LG_ASSERT(s_sane(global(contxt), 0), end());

    // (^name) where ^name is a lazy parameter runs its argument: unlike the
    // parameter alone, a value, this is a statement, e.g. in a loop body.
    entry_p lzy = find_lazy(contxt);

    if(lzy)
    {
        return resolve(lzy);
    }

    bool strict = get_num(contxt, "@strict") == LG_TRUE;

    // Set if a variable has the name, see h_gosub_fmt().
    bool var = false;

    // Search for a procedure that matches the reference name.
    for(entry_p *cus = global(contxt)->symbols; exists(*cus); cus++)
    {
        // There should be nothing but variables and user procedures here.
        LG_ASSERT((*cus)->type == CUSTOM || (*cus)->type == SYMBOL, end());

        // (^name) where ^name is a lazy variable runs it, as for a lazy
        // parameter above, also in strict mode, see n_set().
        if((*cus)->type == SYMBOL && (*cus)->resolved &&
           (*cus)->resolved->type == LAZY && !strcasecmp((*cus)->name,
           contxt->name))
        {
            return resolve(*cus);
        }

        // Skip symbol if we don't have a match. Note that in sloppy mode the
        // ambiguous (sym) form is allowed where 'sym' can be either a user
        // defined procedure or a variable. This is forbidden in strict mode.
        if((strict && (*cus)->type != CUSTOM) ||
           strcasecmp((*cus)->name, contxt->name))
        {
           continue;
        }

        // See above. Ambiguous form.
        if((*cus)->type == SYMBOL)
        {
            var = !h_gosub_predef(*cus);
            break;
        }

        // The procedure itself. Resolving the arguments and making them
        // global variables below reorders the global table, and push() may
        // move it: 'cus' doesn't point to the procedure after that.
        entry_p fn = *cus;

        // Copy parameter values to procedure context.
        entry_p *arg = fn->symbols, *ina = contxt->children;

        // The number of arguments given to parameters, see h_lazy_restore().
        size_t cnt = 0;

        if(arg && ina)
        {
            // From the Installer.guide:
            //
            // If you leave out any arguments at the end, the
            // corresponding variables will retain their previous value.
            //
            // An example:
            //
            // (procedure P_ADDMUL arg1 arg2 arg3
            //     (* (+ arg1 arg2) arg3)
            // )
            //
            // (message (P_ADDMUL 1 2 3)) ; shows 9
            // (message (P_ADDMUL 4 5))   ; shows 27
            //
            // A lazy parameter (^name, an extension of InstallerLG) gets the
            // argument as written, resolved where the parameter is referred
            // to, each time, see lazy(). Unlike the others, it's local: it
            // belongs to this call, and gets its old value back after it.
            while(exists(*arg) && exists(*ina))
            {
                if(h_lazy_par(*arg))
                {
                    if(!h_lazy_set(*arg, *ina))
                    {
                        // Exit on OOM.
                        h_lazy_restore(fn, contxt->children, cnt);
                        PANIC(contxt);
                        return end();
                    }

                    cnt++;
                    arg++;
                    ina++;
                    continue;
                }

                if(!h_param_set(*arg, resolve(*ina)))
                {
                    // Exit on OOM.
                    h_lazy_restore(fn, contxt->children, cnt);
                    PANIC(contxt);
                    return end();
                }

                // Turn function arguments into global variables.
                push(global(contxt), *arg);
                (*arg)->parent = fn;
                cnt++;

                // Continue until we have no more arguments or until the
                // procedure doesn't take any more arguments.
                arg++;
                ina++;
            }
        }

        // Keep track of the recursion depth (LG_PRCDEP). Do not go beyond
        // LG_MAXDEP.
        int32_t dep = get_num(contxt, LG_PRCDEP) + 1;

        if(dep > LG_MAXDEP)
        {
            // We risk running out of stack if we don't abort.
            ERR(ERR_MAX_DEPTH, contxt->name);
            h_lazy_restore(fn, contxt->children, cnt);
            return end();
        }

        // Invoke user defined procedure.
        set_num(contxt, LG_PRCDEP, dep);
        entry_p ret = invoke(fn);
        set_num(contxt, LG_PRCDEP, dep - 1);
        h_lazy_restore(fn, contxt->children, cnt);
        return ret;
    }

    // (swing <statements>), an extension of InstallerNG (its readme, "UNDO-REDO
    // environments"): the user can go back and forth between the statements
    // until the last one is done. Neither CBM installer has it. InstallerLG
    // runs the statements once, in order, as a block, and gives the value of
    // the last one. A procedure of that name comes first, see above.
    if(!var && !strcasecmp(contxt->name, "swing"))
    {
        return invoke(contxt);
    }

    // There's no such procedure. Like the CBM installer (0x99a8, "Executing
    // non-function"), a name that isn't a variable either is an error, also
    // in sloppy mode.
    if(strict || !var)
    {
        ERR(ERR_UNDEF_FNC, contxt->name);
        return end();
    }

    // Transform into a string format call. See description of h_gosub_fmt().
    return h_gosub_fmt(contxt);
}

//------------------------------------------------------------------------------
// (procedure <procedure-name> [<args>] <statements>)
//    user defined procedure
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_procedure(entry_p contxt)
{
    // One argument.
    S_SANE(1);

    // The function itself and all arguments are global.
    entry_p cus = C_SYM(1), dst = global(contxt);

    // Create reference and reparent.
    push(dst, cus);
    cus->parent = contxt;

    if(!cus->symbols)
    {
        // No arguments.
        return cus;
    }

    // Create global reference to arguments and reparent.
    for(entry_p *arg = cus->symbols; exists(*arg); arg++)
    {
        // A lazy parameter is local to a call, see n_gosub(): it takes no
        // value from a global variable and is not one itself. find_lazy()
        // finds it in the procedure.
        if(h_lazy_par(*arg))
        {
            (*arg)->parent = cus;
            continue;
        }

        // A parameter is the global variable of that name. Like the CBM
        // installer 44.10, a variable that is already set keeps its value
        // when a procedure with a parameter of that name is defined: the
        // parameter's symbol, which takes its place in the global table,
        // gets a copy. It read as unset (0) until the procedure was called,
        // so (procedure P_AskDocs #Documents ...) made a (P_AskDocs
        // #Documents) pass 0 (guideformat, issue #181).
        for(entry_p *old = dst->symbols; exists(*old); old++)
        {
            if(*old != *arg && (*old)->type == SYMBOL && (*old)->resolved &&
               !strcasecmp((*old)->name, (*arg)->name))
            {
                // Exit on OOM.
                LG_ASSERT(h_param_set(*arg, (*old)->resolved), end());
                break;
            }
        }

        push(dst, *arg);
        (*arg)->parent = cus;
    }

    // Return the function itself.
    return cus;
}
