//------------------------------------------------------------------------------
// exit.c:
//
// Interruption of program execution
//------------------------------------------------------------------------------
// Copyright (C) 2018-2023, Ola Söder. All rights reserved.
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "eval.h"
#include "exit.h"
#include "gui.h"
#include "procedure.h"
#include "resource.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

#ifdef AMIGA
#include <proto/exec.h>
#endif

//------------------------------------------------------------------------------
// (abort <string1> <string2> ...)
//     abandon installation
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_abort(entry_p contxt)
{
    // Arguments are optional.
    C_SANE(0, NULL);

    // Concatenate all children.
    char *msg = get_chlstr(contxt, false);

    // Bail out on out of memory or if we have unresolvable children.
    if((!msg && PANIC(contxt)) || DID_ERR)
    {
        free(msg);
        R_NUM(LG_FALSE);
    }

    // Show the result of the concatenation unless it's empty or the abort is
    // trapped. The CBM Installer doesn't show it then either.
    if(*msg && !get_num(contxt, "@trap"))
    {
        gui_abort(msg);
    }

    // Free temporary buffer.
    free(msg);

    // Set ABORT and return. This will make invoke() halt.
    error(contxt, -3, ERR_ABORT, __func__);
    R_NUM(LG_TRUE);
}

//------------------------------------------------------------------------------
// Name:        h_exit
// Description: Show final exit message unless quiet mode is set.
// Input:       entry_p contxt:     The execution context.
// Return:      -
//------------------------------------------------------------------------------
static void h_exit(entry_p contxt)
{
    // Nothing to do if 'quiet' is set.
    if(opt(contxt, OPT_QUIET))
    {
        return;
    }

    // Get name and location of application.
    const char *app = get_str(contxt, "@app-name"),
               *dst = get_str(contxt, "@default-dest");

    // Display the 'the app can be found here' message if we know the name and
    // location of the application.
    if(*app && *dst)
    {
        // Display the full message.
        snprintf(buf_get(B_KEY), buf_len(), tr(S_CBFI), tr(S_ICPL), app, dst);
        gui_finish(buf_put(B_KEY));
    }
    else
    {
        // Display the bare minimum.
        gui_finish(tr(S_ICPL));
    }
}

//------------------------------------------------------------------------------
// (exit <string> <string> ... (quiet))
//     end installation after displaying strings (if provided)
//
// This causes normal termination of a script.  If strings are provided, they
// are displayed.  The 'done with installation' message is then displayed.  The
// 'onerror' statements are not executed. If (quiet) is specified, the final
// report display is skipped.
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_exit(entry_p contxt)
{
    // All we need is a context.
    C_SANE(0, NULL);

    // If we have any children, display them, unless the first one is a number.
    // This is a bit strange, but it's how the CBM installer works.
    if(contxt->children && C_ARG(1)->type != NUMBER)
    {
        // Concatenate all children.
        char *msg = get_chlstr(contxt, false);

        if((!msg && PANIC(contxt)) || DID_ERR)
        {
            free(msg);
            R_NUM(LG_FALSE);
        }

        // Show result unless it's empty.
        if(*msg)
        {
            gui_finish(msg);
        }

        // Free temporary buffer.
        free(msg);
    }

    // Show final message unless 'quiet' is set.
    h_exit(contxt);

    // Make invoke() halt.
    R_NUM(HALT);
}

//------------------------------------------------------------------------------
// (onerror (<statements>))
//     general error trap
//
// In part implemented using n_procedure. This function invokes the @onerror
// procedure inserted using (onerror), which is a special case of (procedure)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_onerror(entry_p contxt)
{
    // A static reference. We might be out of heap when this is invoked.
    static entry_t ref = { .type = CUSREF, .name = "@onerror" };

    // Zero or more arguments. No options.
    C_SANE(0, NULL);

    // Make sure that '@onerror' exists. On out of memory it might be missing.
    entry_p *err = global(contxt)->symbols;

    while(exists(*err))
    {
        if((*err)->type == CUSTOM && !strcasecmp((*err)->name, ref.name))
        {
            // Clear errors otherwise n_gosub / invoke will halt.
            RESET;

            // Connect reference to the current context.
            ref.parent = contxt;

            // Invoke @onerror by calling n_gosub
            return n_gosub(&ref);
        }

        // Next function.
        err++;
    }

    // @onerror not found. Init is broken.
    PANIC(contxt);
    return end();
}

//------------------------------------------------------------------------------
// (trap <flags> <statements>)
//     trap errors.  flags: 1-abort, 2-nomem, 3-error, 4-dos, 5-badargs
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//
// Like the CBM Installer 43.3, all errors are trapped whatever the flags are,
// and the code of the error is returned, 0 if there was none. (exit) is not an
// error and ends the installation also when trapped.
//------------------------------------------------------------------------------
static int32_t h_trap_code(err_t err)
{
    switch(err)
    {
    case ERR_NONE:
    case ERR_RESET:
        return 0;

    // (abort).
    case ERR_ABORT:
        return 1;

    // Out of memory.
    case ERR_PANIC:
        return 2;

    // DOS errors.
    case ERR_READ:
    case ERR_READ_FILE:
    case ERR_READ_DIR:
    case ERR_WRITE_FILE:
    case ERR_WRITE_DIR:
    case ERR_RENAME_FILE:
    case ERR_DELETE_FILE:
    case ERR_NOT_A_FILE:
    case ERR_NOT_A_DIR:
    case ERR_NO_SUCH_FILE_OR_DIR:
    case ERR_GET_PERM:
    case ERR_SET_PERM:
    case ERR_EXEC:
    case ERR_ASSIGN:
    case ERR_INVALID_VOLUME:
    case ERR_INVALID_ASSIGN:
        return 4;

    // Bad parameter data.
    case ERR_OVERFLOW:
    case ERR_VAL_INVALID:
        return 5;

    // Errors in the script.
    default:
        return 3;
    }
}

entry_p n_trap(entry_p contxt)
{
    // Two arguments.
    C_SANE(1, NULL);

    // Enter trap mode, (trap) can be nested.
    int32_t old = get_num(contxt, "@trap");
    set_num(contxt, "@trap", num(C_ARG(1)));

    // Resolve statements if there are any.
    if(exists(C_ARG(2)))
    {
        (void) resolve(C_ARG(2));
    }

    // Leave trap mode.
    set_num(contxt, "@trap", old);

    // (exit) and the user aborting the installation end it, trap or not.
    if(DID_HALT)
    {
        R_NUM(LG_FALSE);
    }

    // Clear the error and return its code.
    int32_t code = h_trap_code(error(NULL, 0, ERR_NONE, __func__));
    RESET;
    R_NUM(code);
}

//------------------------------------------------------------------------------
// (reboot)                                                              (V44)
//     reboot the Amiga
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_reboot(entry_p contxt)
{
    // All we need is a context.
    C_SANE(0, NULL);

    // (reboot) was added in V44. Older scripts may have a procedure with that
    // name, e.g. (procedure REBOOT ...) (REBOOT), and then it is called.
    for(entry_p *cus = global(contxt)->symbols; cus && exists(*cus); cus++)
    {
        if((*cus)->type == CUSTOM && !strcasecmp((*cus)->name, "reboot"))
        {
            return n_gosub(contxt);
        }
    }

    // Don't reboot in pretend mode.
    if(get_num(contxt, "@pretend"))
    {
        R_NUM(LG_FALSE);
    }

    // Don't reboot in test mode.
    #if defined(AMIGA) && !defined(LG_TEST)
    // Hard reset.
    ColdReboot();
    #endif

    // Always succeed in test mode.
    R_NUM(LG_TRUE);
}
