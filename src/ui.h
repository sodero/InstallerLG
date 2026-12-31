//------------------------------------------------------------------------------
// ui.h:
//
// The user interface: the MUI based GUI or the text based user interface.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef UI_H_
#define UI_H_

#include "gui.h"

void ui_exit(void);
void ui_complete(int32_t com);
void ui_abort(const char *msg);
void ui_error(int32_t line, const char *type, const char *info);
void ui_copyfiles_end(void);
void ui_effect(int32_t eff, int32_t cl1, int32_t cl2);
inp_t ui_rexx_wait(uint32_t sig);
const char *ui_rexx_port(void);
void ui_query_screen(int32_t *width, int32_t *height, int32_t *depth, int32_t *colors);
void ui_query_window(int32_t *width, int32_t *height, int32_t *upper, int32_t *lower, int32_t *left, int32_t *right);
inp_t ui_backdrop(const char *pic, int32_t mod);
inp_t ui_closemedia(int32_t mid);
inp_t ui_setmedia(int32_t mid, int32_t act, const char *par,
                  const int32_t *val);
inp_t ui_showmedia(int32_t *mid, const char* mda, int32_t act);
inp_t ui_init(bool scr, entry_p contxt);
inp_t ui_message(const char *msg, bool bck);
inp_t ui_finish(const char *msg);
inp_t ui_working(const char *msg);
inp_t ui_bool(const char *msg, const char *hlp, const char *yes, const char *nay, bool def, bool bck);
inp_t ui_string(const char *msg, const char *hlp, const char *def, bool bck, const char **ret);
inp_t ui_choice(const char *msg, const char *hlp, const char **nms, int32_t cnt, int32_t def, bool bck, int32_t *ret);
inp_t ui_options(const char *msg, const char *hlp, const char **nms, int32_t def, bool bck, int32_t *ret);
inp_t ui_number(const char *msg, const char *hlp, int32_t min, int32_t max, int32_t def, bool bck, int32_t *ret);
inp_t ui_welcome(const char *msg, int32_t *lvl, int32_t *lgf, int32_t *prt, int32_t min, bool npr, bool nlg);
inp_t ui_askdir(const char *msg, const char *hlp, bool pth, bool dsk, bool asn, const char *def, bool bck, const char **ret);
inp_t ui_askfile(const char *msg, const char *hlp, bool pth, bool dsk, const char *def, bool bck, const char **ret);
inp_t ui_confirm(const char *msg, const char *hlp, bool bck);
inp_t ui_copyfiles_setcur(const char *cur, bool nga, bool bck);
inp_t ui_copyfiles_start(const char *msg, const char *hlp, pnode_p lst, bool cnf, bool bck);

#endif
