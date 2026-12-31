//------------------------------------------------------------------------------
// tui.h:
//
// Text based user interface, used instead of MUI with the NOGUI switch and in
// the builds without MUI, through the ui_* functions (ui.h)
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef TUI_H_
#define TUI_H_

#include "gui.h"

void tui_exit(void);
void tui_complete(int32_t com);
void tui_abort(const char *msg);
void tui_error(int32_t line, const char *type, const char *info);
void tui_copyfiles_end(void);
void tui_effect(int32_t eff, int32_t cl1, int32_t cl2);
void tui_query_screen(int32_t *width, int32_t *height, int32_t *depth, int32_t *colors);
void tui_query_window(int32_t *width, int32_t *height, int32_t *upper, int32_t *lower, int32_t *left, int32_t *right);
inp_t tui_backdrop(const char *pic, int32_t mod);
inp_t tui_closemedia(int32_t mid);
inp_t tui_setmedia(int32_t mid, int32_t act, const char *par,
                   const int32_t *val);
inp_t tui_showmedia(int32_t *mid, const char* mda, int32_t act);
inp_t tui_init(bool scr);
inp_t tui_message(const char *msg, bool bck);
inp_t tui_finish(const char *msg);
inp_t tui_working(const char *msg);
inp_t tui_bool(const char *msg, const char *hlp, const char *yes, const char *nay, bool def, bool bck);
inp_t tui_string(const char *msg, const char *hlp, const char *def, bool bck, const char **ret);
inp_t tui_choice(const char *msg, const char *hlp, const char **nms, int32_t cnt, int32_t def, bool bck, int32_t *ret);
inp_t tui_options(const char *msg, const char *hlp, const char **nms, int32_t def, bool bck, int32_t *ret);
inp_t tui_number(const char *msg, const char *hlp, int32_t min, int32_t max, int32_t def, bool bck, int32_t *ret);
inp_t tui_welcome(const char *msg, int32_t *lvl, int32_t *lgf, int32_t *prt, int32_t min, bool npr, bool nlg);
inp_t tui_askdir(const char *msg, const char *hlp, bool pth, bool dsk, bool asn, const char *def, bool bck, const char **ret);
inp_t tui_askfile(const char *msg, const char *hlp, bool pth, bool dsk, const char *def, bool bck, const char **ret);
inp_t tui_confirm(const char *msg, const char *hlp, bool bck);
inp_t tui_rexx_wait(uint32_t sig);
inp_t tui_copyfiles_setcur(const char *cur, bool nga, bool bck);
inp_t tui_copyfiles_start(const char *msg, const char *hlp, pnode_p lst, bool cnf, bool bck);

#endif
