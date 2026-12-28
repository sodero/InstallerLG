//------------------------------------------------------------------------------
// media.c:
//
// Multimedia features
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "eval.h"
#include "file.h"
#include "media.h"
#include "ui.h"
#include "util.h"
#include <string.h>
#if defined(__MORPHOS__) || defined(__VBCC__) || defined(__MINGW32__) || \
    defined(__amigaos4__) || defined(__amigaos3__)
char *strcasestr(const char *, const char *);
#endif

#ifdef AMIGA
#include <datatypes/datatypesclass.h>
#else
// From datatypesclass.h 44.1 (17.4.1999)
#define STM_PAUSE          1
#define STM_PLAY           2
#define STM_CONTENTS       3
#define STM_INDEX          4
#define STM_RETRACE        5
#define STM_BROWSE_PREV    6
#define STM_BROWSE_NEXT    7
#define STM_NEXT_FIELD     8
#define STM_PREV_FIELD     9
#define STM_ACTIVATE_FIELD 10
#define STM_COMMAND        11
#define STM_REWIND         12
#define STM_FASTFORWARD    13
#define STM_STOP           14
#define STM_RESUME         15
#define STM_LOCATE         16
#endif

//------------------------------------------------------------------------------
// (backdrop <picture> [<mode>])
//      show a picture on the installer's screen, behind its window.
//
// An InstallerLG extension: the screen is that of (effect), opened when the
// script has a (backdrop) as when it has an (effect), and the picture goes over
// whatever (effect) drew there. The mode: "center" (the default) in the middle
// at its own size, "tile" repeated from the upper left corner, "fit" scaled to
// fit the screen and "fill" scaled to cover it, both keeping its aspect, in the
// middle. The text front end shows nothing. A picture that isn't there or can't
// be shown, and an unknown mode, are errors only in strict mode; otherwise the
// script goes on, an unknown mode as "center".
//------------------------------------------------------------------------------
entry_p n_backdrop(entry_p contxt)
{
    // One or two arguments.
    C_SANE(1, NULL);

    const char *pic = str(C_ARG(1)), *mds = exists(C_ARG(2)) ?
                      str(C_ARG(2)) : "center";

    static const char *const mode[] = { "center", "tile", "fit", "fill" };
    int32_t mod = 0;

    while(mod < (int32_t) (sizeof(mode) / sizeof(mode[0])) &&
          strcasecmp(mds, mode[mod]))
    {
        mod++;
    }

    if(mod == (int32_t) (sizeof(mode) / sizeof(mode[0])))
    {
        // Unknown mode.
        if(NOT_ERR && get_num(contxt, "@strict"))
        {
            ERR(ERR_VAL_INVALID, mds);
            R_NUM(LG_FALSE);
        }

        mod = 0;
    }

    if(h_exists(pic) != LG_FILE || ui_backdrop(pic, mod) != G_TRUE)
    {
        // Missing or unreadable picture.
        if(NOT_ERR && get_num(contxt, "@strict"))
        {
            ERR(ERR_READ_FILE, pic);
        }

        R_NUM(LG_FALSE);
    }

    // Shown, or nothing to show it on.
    R_NUM(LG_TRUE);
}

//------------------------------------------------------------------------------
// (closemedia <media>)
//      close media file and remove it from memory.
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_closemedia(entry_p contxt)
{
    // We need 1 argument.
    C_SANE(1, NULL);

    // Media identifier.
    int32_t mid = num(C_ARG(1));

    // Invoke GUI to close media. Like 44.10, return an empty string.
    ui_closemedia(mid);
    R_EST;
}

//------------------------------------------------------------------------------
// Name:        h_pos
// Description: Get (effect) and (showmedia) position as bitmask.
// Input:       const char *atr:    Attribute name.
// Return:      int32_t:            G_* bitmask.
//------------------------------------------------------------------------------
static int32_t h_pos(const char *atr)
{
    return (strcasestr(atr, "left") ? G_LEFT : 0) |
           (strcasestr(atr, "right") ? G_RIGHT : 0) |
           (strcasestr(atr, "upper") ? G_UPPER : 0) |
           (strcasestr(atr, "lower") ? G_LOWER : 0);
}

//------------------------------------------------------------------------------
// Name:        h_known_pos
// Description: Is this an (effect) / (showmedia) position of the CBM
//              installer?
// Input:       const char *atr:    Attribute name.
// Return:      bool:               'true' if it is, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_known_pos(const char *atr)
{
    static const char *pos[] = { "upper_left", "upper_center", "upper_right",
                                 "center_left", "center", "center_right",
                                 "lower_left", "lower_center", "lower_right" };

    for(size_t i = 0; i < sizeof(pos) / sizeof(pos[0]); i++)
    {
        if(strcasecmp(atr, pos[i]) == 0)
        {
            return true;
        }
    }

    return false;
}

//------------------------------------------------------------------------------
// (effect <position> <effect> <color 1> <color 2>)
//      open the installer on its own screen
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_effect(entry_p contxt)
{
    // We need 4 arguments.
    C_SANE(4, NULL);

    // Position and effect.
    const char *est = str(C_ARG(2)), *eps = str(C_ARG(1));

    // Colors, type and position.
    int32_t ic1 = num(C_ARG(4)), ic2 = num(C_ARG(3)),
            ief = h_pos(eps) | (strcasecmp(est, "radial") == 0 ? G_RADIAL :
            strcasecmp(est, "horizontal") == 0 ? G_HORIZONTAL : 0);

    // Effect type: radial, horizontal or none (no gradient), as in the CBM
    // installer.
    if(!(ief & G_EFFECT) && strcasecmp(est, "none"))
    {
        // Unknown effect type.
        ERR(ERR_VAL_INVALID, est);
        R_NUM(LG_FALSE);
    }

    // The CBM installer refuses an unknown position as it parses the script.
    // Only fail if we're in 'strict' mode. Otherwise, it's ignored.
    if(!h_known_pos(eps) && NOT_ERR && get_num(contxt, "@strict"))
    {
        ERR(ERR_VAL_INVALID, eps);
        R_NUM(LG_FALSE);
    }

    // Invalid values to enable the first invocation.
    static int32_t oc1, oc2, oef = G_RADIAL | G_HORIZONTAL;

    // Show gradient on the first invocation or if the input has changed.
    if(ief != oef || ic1 != oc1 || ic2 != oc2)
    {
        // Show gradient.
        ui_effect(ief, ic1, ic2);

        // Save current values.
        oef = ief;
        oc1 = ic1;
        oc2 = ic2;
    }

    // Always.
    R_NUM(LG_TRUE);
}

//------------------------------------------------------------------------------
// Name:        effect_none
// Description: Is this (effect) of the type none, written as such? The CBM
//              installer opens no screen of its own for it: its window stays on
//              the Workbench screen, placed where the position says.
// Input:       entry_p effect:     The NATIVE (effect) entry.
// Return:      bool:               'true' if it is, 'false' otherwise.
//------------------------------------------------------------------------------
bool effect_none(entry_p effect)
{
    // The type, if it's a string as it is, without evaluating anything.
    entry_p type = effect && effect->children && exists(effect->children[0]) ?
                   effect->children[1] : NULL;

    return exists(type) && type->type == STRING && type->name &&
           strcasecmp(type->name, "none") == 0;
}

//------------------------------------------------------------------------------
// Name:        h_action
// Description: Get (setmedia) action as a DTM_TRIGGER function (STM_*). The
//              names are those of the CBM Installer 44.10; browser_prev and
//              browser_next, InstallerLG's earlier spelling, are kept.
// Input:       const char *:   Installer media action string.
// Return:      int32_t:        STM_* or 0 if unknown.
//------------------------------------------------------------------------------
static int32_t h_action(const char *act)
{
    // Translate action to trigger function.
    return strcasecmp(act, "pause") == 0 ? STM_PAUSE :
           strcasecmp(act, "play") == 0 ? STM_PLAY :
           strcasecmp(act, "contents") == 0 ? STM_CONTENTS :
           strcasecmp(act, "index") == 0 ? STM_INDEX :
           strcasecmp(act, "retrace") == 0 ? STM_RETRACE :
           strcasecmp(act, "browse_prev") == 0 ? STM_BROWSE_PREV :
           strcasecmp(act, "browser_prev") == 0 ? STM_BROWSE_PREV :
           strcasecmp(act, "browse_next") == 0 ? STM_BROWSE_NEXT :
           strcasecmp(act, "browser_next") == 0 ? STM_BROWSE_NEXT :
           strcasecmp(act, "next_field") == 0 ? STM_NEXT_FIELD :
           strcasecmp(act, "prev_field") == 0 ? STM_PREV_FIELD :
           strcasecmp(act, "activate_field") == 0 ? STM_ACTIVATE_FIELD :
           strcasecmp(act, "command") == 0 ? STM_COMMAND :
           strcasecmp(act, "rewind") == 0 ? STM_REWIND :
           strcasecmp(act, "fastforward") == 0 ? STM_FASTFORWARD :
           strcasecmp(act, "stop") == 0 ? STM_STOP :
           strcasecmp(act, "resume") == 0 ? STM_RESUME :
           strcasecmp(act, "locate") == 0 ? STM_LOCATE : 0;
}

//------------------------------------------------------------------------------
// (setmedia <media> <action> [parameter])
//      perform action on datatype
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_setmedia(entry_p contxt)
{
    // We need at least 2 arguments.
    C_SANE(2, NULL);

    // Action to perform.
    const char *act = str(C_ARG(2));
    int32_t cmd = h_action(act);

    if(!cmd)
    {
        // Invalid action.
        ERR(ERR_VAL_INVALID, act);
        R_NUM(LG_FALSE);
    }

    // The parameter of command, a string, and of locate, a number, if any.
    // CBM Installer 44.10 stops on a missing parameter or one of the other
    // type; InstallerLG goes on, without it or converted.
    bool has = exists(C_ARG(3));
    const char *par = has && cmd == STM_COMMAND ? str(C_ARG(3)) : NULL;
    int32_t val = has && cmd == STM_LOCATE ? num(C_ARG(3)) : 0;
    const int32_t *pvl = has && cmd == STM_LOCATE ? &val : NULL;

    // Media identifier.
    int32_t mid = num(C_ARG(1));

    // Invoke GUI to perform action.
    R_NUM(ui_setmedia(mid, cmd, par, pvl) == G_TRUE ? 1 : 0);
}

//------------------------------------------------------------------------------
// Name:        h_create_id
// Description: n_showmedia helper creating a user defined media ID variable.
// Input:       entry_p contxt: Execution context.
//              int32_t mid:    Media ID.
// Return:      int32_t:        LG_TRUE / LG_FALSE.
//------------------------------------------------------------------------------
static int32_t h_create_id(entry_p contxt, int32_t mid)
{
    // First argument is the variable name.
    char *var = str(C_ARG(1));

    // If we already have a symbol with this name, update it.
    for(entry_p *sym = contxt->symbols; exists(*sym); sym++)
    {
        if(!strcasecmp((*sym)->name, var) && (*sym)->resolved)
        {
            (*sym)->resolved->id = mid;
            return LG_TRUE;
        }
    }

    // Create media ID and a symbol with the user defined name.
    entry_p nid = new_number(mid), nsm = new_symbol(DBG_ALLOC(strdup(var)));

    if(nid && nsm)
    {
        // Reparent value.
        nid->parent = nsm;
        nsm->resolved = nid;

        // Append symbol to current context.
        if(append(&contxt->symbols, nsm))
        {
            // Set global reference.
            push(global(contxt), nsm);
            nsm->parent = contxt;
            return LG_TRUE;
        }
    }

    del(nid);
    del(nsm);
    return LG_FALSE;
}

//------------------------------------------------------------------------------
// Name:        h_size
// Description: Get (showmedia) size as bitmask.
// Input:       const char *atr:    Attribute name.
// Return:      int32_t:            G_* bitmask.
//------------------------------------------------------------------------------
static int32_t h_size(const char *atr)
{
    return strcasecmp(atr, "small") == 0 ? G_SMALL :
           strcasecmp(atr, "small_medium") == 0 ? G_SMALL | G_LESS :
           strcasecmp(atr, "small_large") == 0 ? G_SMALL | G_MORE :
           strcasecmp(atr, "medium") == 0 ? G_MEDIUM :
           strcasecmp(atr, "medium_small") == 0 ? G_MEDIUM | G_LESS :
           strcasecmp(atr, "medium_large") == 0 ? G_MEDIUM | G_MORE :
           strcasecmp(atr, "large") == 0 ? G_LARGE :
           strcasecmp(atr, "large_small") == 0 ? G_LARGE | G_LESS :
           strcasecmp(atr, "large_medium") == 0 ? G_LARGE | G_MORE : 0;
}

//------------------------------------------------------------------------------
// Name:        h_extra
// Description: Get (showmedia) extra flags as bitmask.
// Input:       const char *atr:    Attribute name.
// Return:      int32_t:            G_* bitmask.
//------------------------------------------------------------------------------
static int32_t h_extra(const char *atr)
{
    return strcasecmp(atr, "wordwrap") == 0 ? G_WORDWRAP :
           strcasecmp(atr, "panel") == 0 ? G_PANEL :
           strcasecmp(atr, "play") == 0 ? G_PLAY :
           strcasecmp(atr, "repeat") == 0 ? G_REPEAT : 0;
}

//------------------------------------------------------------------------------
// (showmedia <medianame> <filename> <position> <size> <borderflag> ...)
//      open datatype and present it to the user.
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_showmedia(entry_p contxt)
{
    // We need at least 5 arguments.
    C_SANE(5, NULL); S_SANE(0);

    // Set size bitmask: position, border and size.
    const char *pos = str(C_ARG(3));
    int32_t msk = h_pos(pos) | (num(C_ARG(5)) ? G_BORDER : 0);
    const char *siz = str(C_ARG(4));
    msk |= h_size(siz);

    // The first unknown position, size or flag, if any.
    const char *bad = !h_known_pos(pos) ? pos :
                      !h_size(siz) && strcasecmp(siz, "none") ? siz : NULL;

    // Get the rest of the flags.
    for(size_t i = 6; exists(C_ARG(i)); i++)
    {
        // Translate flag to bitmask.
        const char *ext = str(C_ARG(i));
        int32_t flg = h_extra(ext);
        bad = bad || flg ? bad : ext;
        msk |= flg;
    }

    // The CBM installer stops at an unknown position ("Unknown window
    // position"), size ("Unknown window size") or flag ("Illegal parameter").
    // Only fail if we're in 'strict' mode. Otherwise, they're ignored.
    if(bad && NOT_ERR && get_num(contxt, "@strict"))
    {
        ERR(ERR_VAL_INVALID, bad);
        R_NUM(LG_FALSE);
    }

    // Invalid media ID.
    int32_t mid = -1;

    if(ui_showmedia(&mid, str(C_ARG(2)), msk) != G_TRUE)
    {
        // Could not open file.
        R_NUM(LG_FALSE);
    }

    // Create media ID user variable.
    R_NUM(h_create_id(contxt, mid));
}
