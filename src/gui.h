//------------------------------------------------------------------------------
// gui.h:
//
// MUI based GUI, or the text based user interface (tui.h) in the builds that
// don't have MUI.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef GUI_H_
#define GUI_H_

#include "file.h"
#include <stdbool.h>

// Gui return codes.
typedef enum
{
    G_ERR,   // Panic
    G_TRUE,  // Yes / Ok / Next / Proceed
    G_FALSE, // No / Skip
    G_ABORT, // Abort / Back
    G_EXIT   // Quit
} inp_t;

// Gui effect bits.
enum
{
    G_UPPER_BIT,        // 1
    G_LOWER_BIT,        // 2
    G_LEFT_BIT,         // 4
    G_RIGHT_BIT,        // 8
    G_RADIAL_BIT,       // 16
    G_HORIZONTAL_BIT,   // 32
    G_SMALL_BIT,        // 64
    G_MEDIUM_BIT,       // 128
    G_LARGE_BIT,        // 256
    G_LESS_BIT,         // 512
    G_MORE_BIT,         // 1024
    G_BORDER_BIT,       // 2048
    G_WORDWRAP_BIT,     // 4096
    G_PANEL_BIT,        // 8192
    G_PLAY_BIT,         // 16384
    G_REPEAT_BIT        // 32768
};

// Gui effect masks.
#define G_UPPER (1 << G_UPPER_BIT)
#define G_LOWER (1 << G_LOWER_BIT)
#define G_LEFT (1 << G_LEFT_BIT)
#define G_RIGHT (1 << G_RIGHT_BIT)
#define G_RADIAL (1 << G_RADIAL_BIT)
#define G_HORIZONTAL (1 << G_HORIZONTAL_BIT)
#define G_EFFECT (G_RADIAL | G_HORIZONTAL)
#define G_HORIZ (G_LEFT | G_RIGHT)
#define G_VERT (G_UPPER | G_LOWER)
#define G_POSITION (G_LEFT | G_RIGHT | G_UPPER | G_LOWER)
#define G_SMALL (1 << G_SMALL_BIT)
#define G_MEDIUM (1 << G_MEDIUM_BIT)
#define G_LARGE (1 << G_LARGE_BIT)
#define G_LESS (1 << G_LESS_BIT)
#define G_MORE (1 << G_MORE_BIT)
#define G_SIZE (G_SMALL | G_MEDIUM | G_LARGE)
#define G_BORDER (1 << G_BORDER_BIT)
#define G_WORDWRAP (1 << G_WORDWRAP_BIT)
#define G_PANEL (1 << G_PANEL_BIT)
#define G_PLAY (1 << G_PLAY_BIT)
#define G_REPEAT (1 << G_REPEAT_BIT)

void gui_exit(void);
void gui_complete(int32_t com);
void gui_abort(const char *msg);
void gui_error(int32_t line, const char *type, const char *info);
void gui_copyfiles_end(void);
void gui_effect(int32_t eff, int32_t cl1, int32_t cl2);
void gui_query_screen(int32_t *width, int32_t *height, int32_t *depth, int32_t *colors);
void gui_query_window(int32_t *width, int32_t *height, int32_t *upper, int32_t *lower, int32_t *left, int32_t *right);
inp_t gui_closemedia(int32_t mid);
inp_t gui_setmedia(int32_t mid, int32_t act, const char *par,
                   const int32_t *val);
inp_t gui_showmedia(int32_t *mid, const char* mda, int32_t act);
inp_t gui_init(bool scr);
inp_t gui_message(const char *msg, bool bck);
inp_t gui_finish(const char *msg);
inp_t gui_working(const char *msg);
inp_t gui_bool(const char *msg, const char *hlp, const char *yes, const char *nay, bool bck);
inp_t gui_string(const char *msg, const char *hlp, const char *def, bool bck, const char **ret);
inp_t gui_choice(const char *msg, const char *hlp, const char **nms, int32_t def, bool bck, int32_t *ret);
inp_t gui_options(const char *msg, const char *hlp, const char **nms, int32_t def, bool bck, int32_t *ret);
inp_t gui_number(const char *msg, const char *hlp, int32_t min, int32_t max, int32_t def, bool bck, int32_t *ret);
inp_t gui_welcome(const char *msg, int32_t *lvl, int32_t *lgf, int32_t *prt, int32_t min, bool npr, bool nlg);
inp_t gui_askdir(const char *msg, const char *hlp, bool pth, bool dsk, bool asn, const char *def, bool bck, const char **ret);
inp_t gui_askfile(const char *msg, const char *hlp, bool pth, bool dsk, const char *def, bool bck, const char **ret);
inp_t gui_confirm(const char *msg, const char *hlp, bool bck);
inp_t gui_copyfiles_setcur(const char *cur, bool nga, bool bck);
inp_t gui_copyfiles_start(const char *msg, const char *hlp, pnode_p lst, bool cnf, bool bck);

#if !defined(AMIGA) || defined(LG_TEST)
// Builds without MUI, the host and test builds, have only the text based user
// interface, as if NOGUI were always given.
#include "tui.h"
#define gui_exit tui_exit
#define gui_complete tui_complete
#define gui_abort tui_abort
#define gui_error tui_error
#define gui_copyfiles_end tui_copyfiles_end
#define gui_effect tui_effect
#define gui_query_screen tui_query_screen
#define gui_query_window tui_query_window
#define gui_closemedia tui_closemedia
#define gui_setmedia tui_setmedia
#define gui_showmedia tui_showmedia
#define gui_init tui_init
#define gui_message tui_message
#define gui_finish tui_finish
#define gui_working tui_working
#define gui_bool tui_bool
#define gui_string tui_string
#define gui_choice tui_choice
#define gui_options tui_options
#define gui_number tui_number
#define gui_welcome tui_welcome
#define gui_askdir tui_askdir
#define gui_askfile tui_askfile
#define gui_confirm tui_confirm
#define gui_copyfiles_setcur tui_copyfiles_setcur
#define gui_copyfiles_start tui_copyfiles_start
#endif

#endif
