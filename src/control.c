//------------------------------------------------------------------------------
// control.c:
//
// Control structures
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "control.h"
#include "error.h"
#include "eval.h"
#include "util.h"

// Iteration mode.
#define LG_UNTIL true
#define LG_WHILE false

//------------------------------------------------------------------------------
// (if <condition> <then-statement> [<else-statements>])
//     conditional
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_if(entry_p contxt)
{
    // Allow empty bodies. Always resolve the conditional to evoke side effects.
    C_SANE(1, NULL);

    // Truth value of the condition.
    bool val = tru(C_ARG(1));

    // Does the body contain anything?
    if(exists(C_ARG(2)))
    {
        // Select branch to execute (if any).
        entry_p sel = val ? C_ARG(2) : C_ARG(3);

        // The options nested in it are for the command, not those of the
        // other branch, refer to hoist().
        opt_ran(contxt, exists(sel) ? sel : NULL);

        if(exists(sel))
        {
            // Execute the branch by resolving it.
            return resolve(sel);
        }
    }

    // Nothing to resolve.
    return end();
}

//------------------------------------------------------------------------------
// (select <n> <item1> <item2> ...)
//     return n'th item
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_select(entry_p contxt)
{
    // We need at least two arguments, the index and the list of items.
    C_SANE(2, NULL);

    // Index and selection.
    int32_t ndx = 0, sel = num(C_ARG(1));

    // Find the n:th item, go one step at a time in case no such item exists.
    for(entry_p *items = C_ARG(2)->children; exists(items[ndx]); ndx++)
    {
        // Are we there yet?
        if(ndx == sel)
        {
            // The options nested in it are for the command, not those of the
            // other items, refer to hoist().
            opt_ran(C_ARG(2), items[ndx]);

            // Return resolved value.
            return resolve(items[ndx]);
        }
    }

    // No such item, n + 1 > the number of items.
    opt_ran(C_ARG(2), NULL);
    ERR(ERR_NO_ITEM, str(C_ARG(1)));
    R_NUM(LG_FALSE);
}

//------------------------------------------------------------------------------
// (while ...) (until == 'false') and (until ...) (until == 'true')
//     helper / implementation
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
static entry_p h_whunt(entry_p contxt, bool until)
{
    // One or more arguments, the condition and the (optional) body.
    C_SANE(1, NULL);

    // Use XOR to support both 'while' and 'until'. Break on error.
    for(bool cont = until ^ tru(C_ARG(1)); cont && NOT_ERR;
        cont = until ^ tru(C_ARG(1)))
    {
        // Run the body, if there is one.
        if(exists(C_ARG(2)))
        {
            (void) invoke(C_ARG(2));
        }
    }

    // The value of a loop is always empty, whether the body ran or not, as in
    // Installer 44.10, which ends WHILE and UNTIL with an empty value (0x7180,
    // 0x71b2). This was the value of the body's last item (#152).
    return end();
}

//------------------------------------------------------------------------------
// (until <expr> <statements>)
//     do-until conditional structure (test end of loop)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_until(entry_p contxt)
{
    // Implemented in h_whunt.
    return h_whunt(contxt, LG_UNTIL);
}

//------------------------------------------------------------------------------
// (while <expr> <statements>)
//     do-while conditional structure (test top of loop)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_while(entry_p contxt)
{
    // Implemented in h_whunt.
    return h_whunt(contxt, LG_WHILE);
}

//------------------------------------------------------------------------------
// (trace)
//     set a backtrace position
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_trace(entry_p contxt)
{
    // No arguments.
    C_SANE(0, NULL);

    // A trace point has been passed. (retrace) finds it by its place in the
    // script, see h_retrace(). From now on, a page with a (back) shows Back in
    // place of Abort, as in the CBM installer 44.10 (issue #348).
    set_num(contxt, LG_TRACED, LG_TRUE);
    R_NUM(LG_TRUE);
}

//------------------------------------------------------------------------------
// Name:        h_retrace
// Description: Backtrack to the next trace point.
// Input:       entry_p contxt: The start context.
// Return:      entry_p *:      Pointer to a trace point, if it exists, NULL
//                              otherwise.
//------------------------------------------------------------------------------
static entry_p *h_retrace(entry_p contxt)
{
    // Stop at the root. User procedures are considered roots. It's not possible
    // to escape a function scope with (retrace).
    if(!contxt || contxt->type == CUSTOM || !contxt->parent)
    {
        return NULL;
    }

    entry_p *chl = contxt->parent->children;

    // Assert a non-broken parser.
    LG_ASSERT(chl, NULL);

    size_t pos = 0;

    // Locate ourselves among the children of our parent.
    while(chl[pos] != contxt)
    {
        pos++;
    }

    // Find trace point before current contxt.
    while(pos--)
    {
        // Use pointer to identify (trace).
        if(chl[pos]->call == n_trace)
        {
            return chl + pos;
        }
    }

    // No trace point found. Climb up the tree.
    return h_retrace(contxt->parent);
}

//------------------------------------------------------------------------------
// Name:        traced
// Description: Has a (trace) run? Like the CBM installer 44.10, a page shows
//              Back in place of Abort only from then on (issue #348): one in a
//              (procedure) that ran counts, one in an (if) that didn't doesn't.
//              Refer to opt(), which leaves out (back) until then.
// Input:       entry_p contxt: The context.
// Return:      bool: 'true' once a (trace) has run.
//------------------------------------------------------------------------------
bool traced(entry_p contxt)
{
    return contxt && get_num(contxt, LG_TRACED);
}

//------------------------------------------------------------------------------
// (retrace)
//     backtrace to the next to last backtrace position
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_retrace(entry_p contxt)
{
    // No arguments.
    C_SANE(0, NULL);

    // Backtrack to first trace point.
    entry_p *top = h_retrace(contxt);

    // Backtrack to second trace point.
    top = top ? h_retrace(*top) : NULL;

    if(!top)
    {
        // Exit if there's nowhere to go, as (exit) does.
        (void) QUIT;
        R_NUM(LG_TRUE);
    }

    // Keep track of the recursion depth, in the root context.
    int32_t dep = get_num(contxt, LG_RETDEP) + 1;

    if(dep > LG_MAXDEP)
    {
        ERR(ERR_MAX_DEPTH, contxt->name);
        R_NUM(LG_FALSE);
    }

    set_num(contxt, LG_RETDEP, dep);

    // Expect failure.
    entry_p ret = end(), list = (*top)->parent;

    // Resolve children and save return values.
    while(exists(*top) && NOT_ERR)
    {
        ret = resolve(*top);
        top++;
    }

    // Leaving stack frame.
    set_num(contxt, LG_RETDEP, dep - 1);

    // The rest of the list has run. In the CBM installer (retrace) is a jump
    // (44.10, 0x13c12): what comes after it, up to that list, must not run
    // again when we return. Refer to retraced().
    if(NOT_ERR && list && (list->type == CONTXT || list->type == CUSTOM))
    {
        retraced(list, ret);
    }

    // Return the last value.
    return ret;
}
