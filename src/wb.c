//------------------------------------------------------------------------------
// wb.c:
//
// Workbench interaction
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "eval.h"
#include "file.h"
#include "util.h"
#include "wb.h"

#ifdef AMIGA
#include <proto/exec.h>
#include <proto/wb.h>
#endif

#if defined(AMIGA) && !defined(LG_TEST)
# ifdef __amigaos3__
// On AmigaOS 3, workbench.library is opened here, by the functions below, and
// not by the start-up code. The start-up code ends the program before it has
// started if a library can't be opened, and workbench.library can't be opened
// when an old icon.library has been installed, where the CBM installer still
// runs (#213). Defining the base here keeps the start-up code from opening it.
struct Library *WorkbenchBase;
# endif /* __amigaos3__ */

//------------------------------------------------------------------------------
// Name:        h_wb_v44
// Description: Check that workbench.library has the V44 functions used below,
//              opening it first on AmigaOS 3. Older versions, such as V40 of
//              AmigaOS 3.1, don't have them, and calling one jumps past the end
//              of the library's function table (a Software Failure). Scripts
//              call them when @installer-version is 44 or more (facts).
// Input:       -
// Return:      bool:   'true' if workbench.library is V44 or newer.
//------------------------------------------------------------------------------
static bool h_wb_v44(void)
{
# ifdef __amigaos3__
    if(!WorkbenchBase)
    {
        WorkbenchBase = OpenLibrary("workbench.library", 44);
    }
# endif /* __amigaos3__ */

    return WorkbenchBase &&
           ((struct Library *) WorkbenchBase)->lib_Version >= 44;
}

//------------------------------------------------------------------------------
// Name:        h_wb_done
// Description: Close workbench.library after use, if h_wb_v44 opened it.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
static void h_wb_done(void)
{
# ifdef __amigaos3__
    if(WorkbenchBase)
    {
        CloseLibrary(WorkbenchBase);
        WorkbenchBase = NULL;
    }
# endif /* __amigaos3__ */
}
#endif

//------------------------------------------------------------------------------
// (openwbobject <argument> ...)                                           (V44)
//      open a workbench object which can be a disk, a drawer, a trashcan, a
//      tool or a project.
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_openwbobject(entry_p contxt)
{
    // We need a single argument.
    C_SANE(1, contxt);

    // A non safe operation in pretend mode always succeeds.
    if(get_num(contxt, "@pretend") && !opt(contxt, OPT_SAFE))
    {
        R_NUM(LG_TRUE);
    }

    // Get confirmation if necessary.
    if(!opt(contxt, OPT_CONFIRM) || h_confirm(contxt,
        str(opt(contxt, OPT_HELP)), "%s", str(opt(contxt, OPT_PROMPT))))
    {
        #if defined(AMIGA) && !defined(LG_TEST)
        if(!h_wb_v44())
        {
            // Not supported by workbench.library.
            h_wb_done();
            R_NUM(-1);
        }

        int32_t res = OpenWorkbenchObjectA(str(C_ARG(1)), NULL) ? LG_TRUE :
                      LG_FALSE;
        h_wb_done();
        R_NUM(res);
        #else
        // If not supported by workbench.library -1 is to be returned.
        R_NUM(-1);
        #endif
    }

    // User abort.
    R_NUM(LG_FALSE);
}

//------------------------------------------------------------------------------
// (showwbobject <argument>)                                             (V44)
//      scroll the view of an workbench drawer until the named icon is visible.
//      The drawer has to be opened before.
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//
// KNOWN BUG: This doesn't seem to work on AROS and MorphOS.
//------------------------------------------------------------------------------
entry_p n_showwbobject(entry_p contxt)
{
    // We need a single argument.
    C_SANE(1, NULL);

    #if defined(AMIGA) && !defined(LG_TEST)
    if(!h_wb_v44())
    {
        // Not supported by workbench.library.
        h_wb_done();
        R_NUM(-1);
    }

    int32_t res = MakeWorkbenchObjectVisibleA(str(C_ARG(1)), NULL) ? LG_TRUE :
                  LG_FALSE;
    h_wb_done();
    R_NUM(res);
    #else
    // If not supported by workbench.library -1 is to be returned.
    R_NUM(-1);
    #endif
}

//------------------------------------------------------------------------------
// (closewbobject <argument>)                                              (V44)
//      close named workbench object. Only disks, trashcans and drawers can be
//      closed.
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//
// KNOWN BUG: This doesn't seem to work on AROS and MorphOS.
//------------------------------------------------------------------------------
entry_p n_closewbobject(entry_p contxt)
{
    // We need a single argument.
    C_SANE(1, NULL);

    #if defined(AMIGA) && !defined(LG_TEST)
    if(!h_wb_v44())
    {
        // Not supported by workbench.library.
        h_wb_done();
        R_NUM(-1);
    }

    int32_t res = CloseWorkbenchObjectA(str(C_ARG(1)), NULL) ? LG_TRUE :
                  LG_FALSE;
    h_wb_done();
    R_NUM(res);
    #else
    // If not supported by workbench.library -1 is to be returned.
    R_NUM(-1);
    #endif
}
