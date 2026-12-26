//------------------------------------------------------------------------------
// information.c:
//
// Functions for informing the user
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "args.h"
#include "control.h"
#include "debug.h"
#include "error.h"
#include "eval.h"
#include "information.h"
#include "resource.h"
#include "ui.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

//------------------------------------------------------------------------------
// (complete <num>)
//     display percentage through install in titlebar
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_complete(entry_p contxt)
{
    // One or more arguments.
    C_SANE(1, NULL);

    // Pass value on.
    int32_t val = num(C_ARG(1));

    // Show and update.
    ui_complete(val);

    // Success.
    R_NUM(val);
}

//------------------------------------------------------------------------------
// Name:        h_debug_all
// Description: n_debug helper printing the value of all children in a contxt.
// Input:       entry_p contxt: Execution context.
// Return:      -
//------------------------------------------------------------------------------
static void h_debug_all(entry_p contxt)
{
    // Print string representation of all children.
    for(entry_p *cur = contxt->children; exists(*cur); cur++)
    {
        entry_p res = NULL;

        // Set non strict mode when resolving symbol references.
        if((*cur)->type == SYMREF)
        {
            // Save level of strictness.
            int32_t mode = get_num(contxt, "@strict");

            // Resolve symbolic reference.
            set_num(contxt, "@strict", 0);
            res = resolve(*cur);

            // Restore level of strictness.
            set_num(contxt, "@strict", mode);
        }
        else
        {
            res = resolve(*cur);
        }

        const char *val = res->type == DANGLE ? "<NIL>" : str(res);

        if(arg_argc(-1))
        {
            // Invoked from CLI.
            OUT("%s ", val);
        }
        #ifdef AMIGA
        else
        {
            // Invoked from WB.
            KPrintF("%s ", val);
        }
        #endif
    }
}

//------------------------------------------------------------------------------
// (debug <anything> <anything> ...)
//    print to stdout when running from a shell
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_debug(entry_p contxt)
{
    // No arguments required. Weird, but that's how the CBM Installer works.
    C_SANE(0, NULL);

    // Is there anything to print?
    if(contxt->children)
    {
        h_debug_all(contxt);
    }

    // Append final newline.
    if(arg_argc(-1))
    {
        // Invoked from CLI.
        OUT("\n");
    }
    #ifdef AMIGA
    else
    {
        // Invoked from WB.
        KPrintF("\n");
    }
    #endif

    // Always.
    R_NUM(LG_TRUE);
}

//------------------------------------------------------------------------------
// (message <string1> <string2>... (all))
//     display message with Proceed and Abort buttons if user
//     level > 0 (novice)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_message(entry_p contxt)
{
    // One or more arguments.
    C_SANE(1, contxt);

    // In novice mode no message is to be shown unless (all) is set.
    if(!opt(contxt, OPT_ALL) && get_level(contxt) == LG_NOVICE)
    {
        R_NUM(LG_FALSE);
    }

    // Concatenate all children.
    char *msg = get_chlstr(contxt, false);

    // Make sure that we're not out of memory and that all children are
    // resolvable.
    if((!msg && PANIC(contxt)) || DID_ERR)
    {
        free(msg);
        R_NUM(LG_FALSE);
    }

    // Is the back option available? Only after a trace point, as in the CBM
    // installer 44.10 (issue #348).
    entry_p back = back_opt(contxt, contxt);

    // Show the result of the concatenation.
    inp_t grc = ui_message(msg, back != false);

    // Free the temporary buffer.
    free(msg);

    // If (back) exists, execute body on abort.
    if(back && grc == G_ABORT)
    {
        return resolve(back);
    }

    // Translate response.
    R_NUM(((grc == G_ABORT || grc == G_EXIT) && HALT) ? LG_FALSE :
          ((grc == G_TRUE) ? LG_TRUE : LG_FALSE));
}

//------------------------------------------------------------------------------
// (user <user-level>)
//   change the user level (debugging purposes only)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_user(entry_p contxt)
{
    // We need one argument
    C_SANE(1, NULL);

    // Save the old level. Like Installer 44.10 (0x9826), return the level that
    // the requesters follow, which @user-level may not show yet (get_level()).
    int32_t old = get_level(contxt);

    // Set the new level, both the requesters' and @user-level (0x9882).
    set_level(contxt, num(C_ARG(1)));

    // Return the old.
    R_NUM(old);
}

//------------------------------------------------------------------------------
// (welcome <string> <string> ...)
//     allow Installation to commence [sic!].
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_welcome(entry_p contxt)
{
    // Arguments are optional.
    C_SANE(0, NULL);

    // Welcome message.
    char *msg = NULL;

    if(contxt->children)
    {
        // We have a message. Concatenate children.
        msg = get_chlstr(contxt, false);
    }
    else
    {
        // Use default message.
        const char *app = get_str(contxt, "@app-name"), *fmt = tr(S_WELC);
        size_t len = strlen(app) + strlen(fmt);

        // Total length + '\0'.
        msg = DBG_ALLOC(calloc(len + 1, sizeof(char)));

        if(msg)
        {
            // Insert @app-name in default message.
            snprintf(msg, len, fmt, app);
        }
    }

    // Make sure we're not out of memory and that all children are resolvable.
    if((!msg && PANIC(contxt)) || DID_ERR)
    {
        free(msg);
        R_NUM(LG_FALSE);
    }

    // Current installer settings, read after the statements of (welcome)
    // have been run: like Installer 44.10, a (user) among them sets the
    // level the page selects and the script goes on at (CNet Pro v3.03 and
    // v3.05c (local): (welcome (...) (user 2)) on finding an older
    // installation; InstallerLG kept the level it had before, issue #187).
    int32_t lvl = get_level(contxt),
            prt = get_num(contxt, "@pretend"), lgf = get_num(contxt, "@log"),
            min = get_num(contxt, "@user-min");

    // MINUSER EXPERT: Installer 44.10 (0x18718 .. 0x18730) sets EXPERT and
    // skips the level page, whatever a (user) before (welcome) set.
    // ArtStudioV1.0 (Aminet, gfx/misc) at EXPERT: its (user 1) before
    // (welcome) left out its (startup) and (copylib) confirmations, 2026-12-19.
    if(min == LG_EXPERT)
    {
        lvl = min;
    }
    // Below that, 44.10's level page selects the current level (0x187e6),
    // also when a (user) before (welcome) set it below MINUSER, and the
    // script goes on at that level when the user proceeds (0x188b8). Show
    // all levels from the current one then: the "average / expert" radio of
    // MINUSER AVERAGE can't show NOVICE. ArtEffect26 and ArtEffect4Demo
    // (Aminet, gfx/arteff), (user 0) under MINUSER AVERAGE: 44.10 ran at
    // NOVICE, InstallerLG at AVERAGE (issue #175).
    else if(lvl < min && min < LG_EXPERT)
    {
        min = lvl;
    }

    // Show welcome dialog.
    inp_t grc = ui_welcome(msg, &lvl, &lgf, &prt, min,
                            get_num(contxt, "@no-pretend"),
                            get_num(contxt, "@no-log"));

    // Free temporary buffer.
    free(msg);

    // User abort?
    if(grc != G_TRUE)
    {
        HALT;
    }

    // Save new settings. The script sees the level in @user-level from here
    // on, as in Installer 44.10 (0x18b3e; see get_level()).
    set_level(contxt, lvl);
    set_num(contxt, "@pretend", prt);
    set_num(contxt, "@log", lgf);

    // Proceed, halt or error.
    R_NUM((grc == G_TRUE) ? LG_TRUE : LG_FALSE);
}

//------------------------------------------------------------------------------
// (working <string> <string> ...)
//     indicate to user that Installer is busy doing things
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_working(entry_p contxt)
{
    // One or more arguments.
    C_SANE(0, NULL);

    // Concatenate all children if we have any.
    char *msg = get_chlstr(contxt, false);

    // Exit on OOM.
    LG_ASSERT(msg, end());

    // Did we fail while resolving one or more of our children?
    if(DID_ERR)
    {
        free(msg);
        R_NUM(LG_FALSE);
    }

    // Standard prefix + message if it exists.
    size_t len = strlen(tr(S_WRKN)) + strlen(msg) + 1;

    // Memory to hold prefix and children.
    char *all = DBG_ALLOC(calloc(len, 1));

    if(!all && PANIC(contxt))
    {
        free(msg);
        return end();
    }

    // Concatenate and free buffer.
    snprintf(all, len, "%s%s", tr(S_WRKN), msg);
    free(msg);

    // Show the result.
    ui_working(all);

    // Free the final message buffer.
    free(all);

    // Success.
    R_NUM(LG_TRUE);
}
