//------------------------------------------------------------------------------
// stub.c:
//
// The gui_* functions of the host and test builds; the MUI ones are in gui.c.
// They write their arguments to stdout, for the tests, and take the defaults.
// With NOGUI, the text based user interface (cli.c) is used instead.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "args.h"
#include "cli.h"
#include "debug.h"
#include "gui.h"
#include "resource.h"
#include "types.h"

#include <stdio.h>

#if !defined(AMIGA) || defined(LG_TEST)
//------------------------------------------------------------------------------
// Name:        gui_init
// Description: Initialize and show GUI.
// Input:       bool scr:       Use custom screen.
//              entry_p contxt: The script, for the ARexx port (none here).
// Return:      inp_t: G_TRUE / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_init(bool scr, entry_p contxt)
{
    (void) contxt;

    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_init(scr);
    }

    OUT("%s\n", scr ? "e" : "");
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_exit
// Description: Close GUI and free GUI resources.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void gui_exit(void)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_exit();
        return;
    }
}

//------------------------------------------------------------------------------
// Name:        gui_message
// Description: Show message.
// Input:       const char *msg: Message shown to the user.
//              bool bck: Enable back mode.
// Return:      inp_t: G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_message(const char *msg, bool bck)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_message(msg, bck);
    }

    OUT("%s%d", msg, !!bck);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_finish
// Description: Show final message.
// Input:       const char *msg: Message shown to the user.
// Return:      inp_t: G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_finish(const char *msg)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_finish(msg);
    }

    OUT("%s", msg);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_working
// Description: Show busy message.
// Input:       const char *msg:    Message shown to the user.
// Return:      inp_t: G_TRUE / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_working(const char *msg)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_working(msg);
    }

    OUT("%s", msg);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_abort
// Description: Show message and abort.
// Input:       const char *msg: Message shown to the user.
// Return:      -
//------------------------------------------------------------------------------
void gui_abort(const char *msg)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_abort(msg);
        return;
    }

    OUT("%s", msg);
}

//------------------------------------------------------------------------------
// Name:        gui_choice
// Description: Get user selection of a single string out of a list of strings.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char **nms:   List of strings.
//              int32_t def:        Default choice (0-index)
//              bool bck:           Enable back mode.
//              int32_t *ret:       The choice (0-index).
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_choice(const char *msg, const char *hlp, const char **nms,
                 int32_t def, bool bck, int32_t *ret)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_choice(msg, hlp, nms, def, bck, ret);
    }

    OUT("%s%s%s%d%d\n", msg, hlp, *nms, def, !!bck);
    *ret = def;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_options
// Description: Get user selection of any number / combination of strings
//              from a list.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char **nms:   List of strings from which to choose.
//              int32_t def:        Default bitmap.
//              bool bck:           Enable back mode.
//              int32_t *ret:       A bitmap representing the selection.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_options(const char *msg, const char *hlp, const char **nms,
                  int32_t def, bool bck, int32_t *ret)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_options(msg, hlp, nms, def, bck, ret);
    }

    OUT("%s%s%s%d%d%d\n", msg, hlp, *nms, def, *ret, !!bck);
    *ret = def;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_bool
// Description: Get boolean value from user, e.g 'Yes' / 'No'.
// Input:       const char *msg: Message shown to the user.
//              const char *hlp: Help text.
//              const char *yes: True string.
//              const char *nay: False string.
//              bool bck: Enable back mode.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_bool(const char *msg, const char *hlp, const char *yes,
               const char *nay, bool bck)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_bool(msg, hlp, yes, nay, bck);
    }

    OUT("%s%s%s%s%d\n", msg, hlp, yes, nay, !!bck);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_string
// Description: Get string value from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char *def:    Default string value.
//              bool  bck:          Enable back mode.
//              const char **ret:   String value from user.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_string(const char *msg, const char *hlp, const char *def,
                 bool bck, const char **ret)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_string(msg, hlp, def, bck, ret);
    }

    OUT("%s%s%s%d\n", msg, hlp, def, !!bck);
    *ret = def;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_number
// Description: Get numerical value from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              int32_t min:        Minimum value.
//              int32_t max:        Maximum value.
//              int32_t def:        Default value.
//              bool bck:           Enable back mode.
//              int32_t *ret:       Return value.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_number(const char *msg, const char *hlp, int32_t min, int32_t max,
                 int32_t def, bool bck, int32_t *ret)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_number(msg, hlp, min, max, def, bck, ret);
    }

    OUT("%s%s%d%d%d\n", msg, hlp, min, max, !!bck);
    *ret = def;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_welcome
// Description: Show welcome message and prompt for user level / installer
//              mode. Note that the 'lvl', 'lgf', and 'prt' parameters act
//              as both input and output.
// Input:       const char *msg:    Welcome message.
//              int32_t *lvl:       User level return and input value.
//              int32_t *lgf:       Log settings return and input value.
//              int32_t *prt:       Pretend mode return and input value.
//              int32_t min:        Minimum user level.
//              bool npr:           Disable pretend mode.
//              bool nlg:           Disable logging.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_welcome(const char *msg, int32_t *lvl, int32_t *lgf, int32_t *prt,
                  int32_t min, bool npr, bool nlg)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_welcome(msg, lvl, lgf, prt, min, npr, nlg);
    }

    OUT("%s%d%d%d%d%d%d\n", msg, *lvl, *lgf, *prt, min, !!npr, !!nlg);
    *lvl = *lgf = *prt = 0;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_askdir
// Description: Get directory name from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool pth:           Allow non-existing default.
//              bool dsk:           Show drive list first.
//              bool asn:           Assigns can satisfy the request as well.
//              const char *def:    Default value.
//              bool  bck:          Enable back mode.
//              const char **ret:   File / dir string value.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_askdir(const char *msg, const char *hlp, bool pth, bool dsk, bool asn,
                 const char *def, bool bck, const char **ret)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_askdir(msg, hlp, pth, dsk, asn, def, bck, ret);
    }

    if(msg && hlp && def && ret)
    {
        *ret = def;
        OUT("%s%s%d%d%d%s%d\n", msg, hlp, !!pth, !!dsk, !!asn, def, !!bck);
        return G_TRUE;
    }
    return G_FALSE;
}

//------------------------------------------------------------------------------
// Name:        gui_askfile
// Description: Get filename from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool pth:           Allow non-existing default.
//              bool dsk:           Show drive list first.
//              const char *def:    Default value.
//              bool  bck:          Enable back mode.
//              const char **ret:   File / dir string value.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_askfile(const char *msg, const char *hlp, bool pth, bool dsk,
                  const char *def, bool bck, const char **ret)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_askfile(msg, hlp, pth, dsk, def, bck, ret);
    }

    if(msg && hlp && def && ret)
    {
        *ret = def;
        OUT("%s%s%s%d%d%d\n", msg, hlp, def, !!pth, !!dsk, !!bck);
        return G_TRUE;
    }
    return G_FALSE;
}

//------------------------------------------------------------------------------
// Name:        gui_copyfiles_start
// Description: Show file copy confirmation requester with a populated file
//              list.
// Input:       const char *msg:    Message to be shown.
//              const char *hlp:    Help text.
//              pnode_p lst:        List of files / directories.
//              bool cnf:           Confirmation.
//              bool bck:           Enable back mode.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_copyfiles_start(const char *msg, const char *hlp, pnode_p lst,
                          bool cnf, bool bck)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_copyfiles_start(msg, hlp, lst, cnf, bck);
    }

    if(lst)
    {
        // Start copy.
        OUT("%s\n", "sc");

        if(cnf)
        {
            OUT("%s%s%d\n", msg ? msg : "", hlp ? hlp : "", !!bck);
            return G_FALSE;
        }
        return G_TRUE;
    }
    return G_ERR;
}

//------------------------------------------------------------------------------
// Name:        gui_copyfiles_setcur
// Description: Update progress gauge and show current filename.
// Input:       const char *cur: Filename.
//              bool nga: Hide gauge.
//              bool bck: Enable back mode.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_copyfiles_setcur(const char *cur, bool nga, bool bck)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_copyfiles_setcur(cur, nga, bck);
    }

    (void) cur;
    static bool done;

    // We can't do this more than once. If we do, tests will depend on the
    // order of files and directories on the host system.
    if(!done)
    {
        OUT("N%dB%d\n", !!nga, !!bck);
        done = true;
    }
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_copyfiles_end
// Description: End file copy. Must be invoked after gui_copyfiles_start().
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void gui_copyfiles_end(void)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_copyfiles_end();
        return;
    }

    OUT("%s\n", "ec");
}

//------------------------------------------------------------------------------
// Name:        gui_complete
// Description: Show progress gauge.
// Input:       int32_t com: Progress in percent.
// Return:      -
//------------------------------------------------------------------------------
void gui_complete(int32_t com)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_complete(com);
        return;
    }

    OUT("%d\n", com);
}

//------------------------------------------------------------------------------
// Name:        gui_confirm
// Description: Get user confirmation.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool bck:           Enable back mode.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_confirm(const char *msg, const char *hlp, bool bck)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_confirm(msg, hlp, bck);
    }

    OUT("%s%s%d\n", msg, hlp, !!bck);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_error
// Description: Show error message.
// Input:       int32_t line: Line number, 0 when the error is not in the
//                            script (the GUI failing to start, #219).
//              const char *type: Error description.
//              const char *info: Extra info, e.g. filename.
// Return:      -
//------------------------------------------------------------------------------
void gui_error(int32_t line, const char *type, const char *info)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_error(line, type, info);
        return;
    }

    OUT(tr(S_LERR), line, type, info);
}

//------------------------------------------------------------------------------
// Name:        gui_effect
// Description: Show custom screen gradient.
// Input:       int32_t eff:    Type and position.
//              int32_t cl1:    Color 1.
//              int32_t cl2:    Color 2.
// Return:      -
//------------------------------------------------------------------------------
void gui_effect(int32_t eff, int32_t cl1, int32_t cl2)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_effect(eff, cl1, cl2);
        return;
    }

    OUT("%d:%d:%d\n", eff, cl1, cl2);
}

//------------------------------------------------------------------------------
// Name:        gui_closemedia
// Description: Close a (showmedia).
// Input:       int32_t mid:    Media ID.
// Return:      G_TRUE
//------------------------------------------------------------------------------
inp_t gui_closemedia(int32_t mid)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_closemedia(mid);
    }

    OUT("%d\n", mid);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_setmedia
// Description: Perform a (setmedia) action.
// Input:       int32_t mid:        Media ID.
//              int32_t act:        Action, STM_*.
//              const char* par:    The string parameter (command), or NULL.
//              const int32_t *val: The number parameter (locate), or NULL.
// Return:      G_TRUE
//------------------------------------------------------------------------------
inp_t gui_setmedia(int32_t mid, int32_t act, const char *par,
                   const int32_t *val)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_setmedia(mid, act, par, val);
    }

    if(val)
    {
        OUT("%d:%d:%d\n", mid, act, *val);
    }
    else
    {
        OUT("%d:%d:%s\n", mid, act, par ? par : "_");
    }
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_showmedia
// Description: Show a media file.
// Input:       int32_t *mid:   Out: the media ID.
//              const char *mda:The file.
//              int32_t act:    G_* flags.
// Return:      G_TRUE on success, G_FALSE / G_ERR if it could not be shown.
//------------------------------------------------------------------------------
inp_t gui_showmedia(int32_t *mid, const char* mda, int32_t act)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        return cli_showmedia(mid, mda, act);
    }

    static int32_t num;
    *mid = num++;
    OUT("%d:%d:%s\n", *mid, act, mda ? mda : "_");
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_query_screen
// Description: FIXME
// Input:       FIXME
// Return:      FIXME
//------------------------------------------------------------------------------
void gui_query_screen(int32_t *width, int32_t *height, int32_t *depth,
                      int32_t *colors)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_query_screen(width, height, depth, colors);
        return;
    }

    *width = 640;
    *height = 256;
    *colors = 4;
    *depth = 2;
}

//------------------------------------------------------------------------------
// Name:        gui_query_window
// Description: FIXME
// Input:       FIXME
// Return:      FIXME
//------------------------------------------------------------------------------
void gui_query_window(int32_t *width, int32_t *height, int32_t *upper,
                      int32_t *lower, int32_t *left, int32_t *right)
{
    // Text based user interface?
    if(arg_get(ARG_NOGUI))
    {
        cli_query_window(width, height, upper, lower, left, right);
        return;
    }

    *width = *right = 320;
    *height = *lower = 128;
    *upper = *left = 0;
}

#endif /* !defined(AMIGA) || defined(LG_TEST) */
