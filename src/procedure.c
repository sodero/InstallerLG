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
    // The value of an earlier call of a procedure of that name, if not a
    // string, see own_value() in eval.c.
    if(contxt->resolved && contxt->resolved->type != STRING)
    {
        del(contxt->resolved);
        contxt->resolved = NULL;
    }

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
// Input:       entry_p sym:    An ESYMBOL.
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
// Input:       entry_p par:    The parameter, an ESYMBOL.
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
// Name:        h_local_param
// Description: Give a local parameter (@@name) of a user defined procedure a
//              copy of a value: a variable in the frame of the call, see
//              n_gosub(). The frame between calls, which @onerror uses, may
//              have the variable from an earlier call: it gets the value.
// Input:       entry_p frm:    The frame, a CONTXT.
//              entry_p par:    The parameter, an ESYMBOL.
//              entry_p val:    The value, end() if there's no argument.
// Return:      bool:           'true' on success, 'false' if out of memory.
//------------------------------------------------------------------------------
static bool h_local_param(entry_p frm, entry_p par, entry_p val)
{
    for(entry_p *cur = frm->symbols; exists(*cur); cur++)
    {
        if((*cur)->type == ESYMBOL && !strcasecmp((*cur)->name, par->name))
        {
            if(val != end())
            {
                return h_param_set(*cur, val);
            }

            // Never delete the static end().
            if((*cur)->resolved && (*cur)->resolved->parent == *cur)
            {
                del((*cur)->resolved);
            }

            (*cur)->resolved = end();
            return true;
        }
    }

    entry_p var = new_esymbol(DBG_ALLOC(strdup(par->name)));

    if(!var || (val != end() && !h_param_set(var, val)) ||
       !append(&frm->symbols, var))
    {
        del(var);
        return false;
    }

    var->parent = frm;
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_lazy_set
// Description: Give a lazy parameter an argument for a call, see n_gosub(). The
//              value it had before is kept, to be given back after the call.
// Input:       entry_p par:    The parameter, an ESYMBOL.
//              entry_p arg:    The argument as written by the caller.
// Return:      bool:           'true' on success, 'false' if out of memory.
//------------------------------------------------------------------------------
static bool h_lazy_set(entry_p par, entry_p arg)
{
    entry_p fn = custom(arg);
    size_t cnt = 0;

    // The values of the lazy parameters of the procedure the argument was
    // written in, if any, and its frame, as they are now, see lazy() in eval.c.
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
        type_t typ = fn->symbols[i]->type;
        val[i] = typ == LSYMBOL ? fn->symbols[i]->resolved :
                 typ == CONTXT ? fn->symbols[i] : NULL;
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

        if(par->type == LSYMBOL && thk && thk->type == LAZY &&
           thk->parent == par)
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

    bool strict = get_num(contxt, "@strict") == LG_TRUE;

    // Set if a variable has the name, see h_gosub_fmt().
    bool var = false;

    // Search for a procedure that matches the reference name.
    for(entry_p *cus = global(contxt)->symbols; exists(*cus); cus++)
    {
        // There should be nothing but variables, lazy ones included, and user
        // procedures here.
        LG_ASSERT((*cus)->type == CUSTOM || (*cus)->type == ESYMBOL ||
                  (*cus)->type == LSYMBOL, end());

        // Skip symbol if we don't have a match. Note that in sloppy mode the
        // ambiguous (sym) form is allowed where 'sym' can be either a user
        // defined procedure or a variable. This is forbidden in strict mode.
        if((strict && (*cus)->type != CUSTOM) ||
           strcasecmp((*cus)->name, contxt->name))
        {
           continue;
        }

        // See above. Ambiguous form.
        if((*cus)->type == ESYMBOL)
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

        // Each call has a frame of its own for its local variables (@@name),
        // see frame() in eval.c, but the call of @onerror on the stack, see
        // n_onerror(), which uses the one the procedure has between calls.
        entry_p *slot = frame(fn), frm = slot && contxt->id ? new_contxt() :
                                          NULL;

        if(slot && contxt->id && !frm)
        {
            // Exit on OOM.
            PANIC(contxt);
            return end();
        }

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
            // A lazy parameter (^name) gets the argument as written, resolved
            // where the parameter is referred to, each time, see lazy() in
            // eval.c. Unlike the others, it's local: it belongs to this call,
            // and gets its old value back after it. So does a local parameter
            // (@@name), a variable in the frame of the call.
            while(exists(*arg) && (*arg)->type != CONTXT && exists(*ina))
            {
                bool lzy = (*arg)->type == LSYMBOL,
                     loc = !lzy && slot && (*arg)->call;

                if((lzy && !h_lazy_set(*arg, *ina)) ||
                   (loc && !h_local_param(frm ? frm : *slot, *arg,
                                          resolve(*ina))) ||
                   (!lzy && !loc && !h_param_set(*arg, resolve(*ina))))
                {
                    // Exit on OOM.
                    h_lazy_restore(fn, contxt->children, cnt);
                    del(frm);
                    PANIC(contxt);
                    return end();
                }

                if(lzy || loc)
                {
                    cnt++;
                    arg++;
                    ina++;
                    continue;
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

        // A local parameter without an argument is empty: there's no value
        // from an earlier call to keep.
        for(entry_p *par = arg; par && exists(*par) && (*par)->type != CONTXT;
            par++)
        {
            if((*par)->type == ESYMBOL && (*par)->call && slot &&
               !h_local_param(frm ? frm : *slot, *par, end()))
            {
                // Exit on OOM.
                h_lazy_restore(fn, contxt->children, cnt);
                del(frm);
                PANIC(contxt);
                return end();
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
            del(frm);
            return end();
        }

        // Invoke user defined procedure, in its frame.
        entry_p old = frm ? *slot : NULL;

        if(frm)
        {
            *slot = frm;
        }

        set_num(contxt, LG_PRCDEP, dep);
        entry_p ret = invoke(fn);
        set_num(contxt, LG_PRCDEP, dep - 1);

        // A call on the stack (@onerror, see n_onerror()) keeps nothing. The
        // value is copied before the frame goes, it may be a local variable.
        entry_p val = contxt->type == CUSREF && contxt->id ?
                      own_value(contxt, ret) : ret;

        if(frm)
        {
            *slot = old;
            del(frm);
        }

        h_lazy_restore(fn, contxt->children, cnt);
        return val;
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
// (^name)
//
// Run the lazy parameter or variable ^name, see lazy() in eval.c: unlike ^name
// alone, a value, this is a statement, e.g. in a loop body.
//------------------------------------------------------------------------------
entry_p n_lazy(entry_p contxt)
{
    // The reference, an LSYMREF.
    C_SANE(1, NULL);

    return resolve(C_ARG(1));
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
        // finds it in the procedure. So is a local one (@@name), a variable
        // in the frame of the call, which comes after the parameters.
        if((*arg)->type != ESYMBOL || (*arg)->call)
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
            if(*old != *arg && (*old)->type == ESYMBOL && (*old)->resolved &&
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
