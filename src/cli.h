//------------------------------------------------------------------------------
// cli.h:
//
// Text based user interface, used instead of MUI with the NOGUI switch
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef CLI_H_
#define CLI_H_

#include "gui.h"

void cli_exit(void);
void cli_complete(int32_t com);
void cli_abort(const char *msg);
void cli_error(int32_t line, const char *type, const char *info);
void cli_copyfiles_end(void);
void cli_effect(int32_t eff, int32_t cl1, int32_t cl2);
void cli_query_screen(int32_t *width, int32_t *height, int32_t *depth, int32_t *colors);
void cli_query_window(int32_t *width, int32_t *height, int32_t *upper, int32_t *lower, int32_t *left, int32_t *right);
inp_t cli_closemedia(int32_t mid);
inp_t cli_setmedia(int32_t mid, int32_t act, const char *par,
                   const int32_t *val);
inp_t cli_showmedia(int32_t *mid, const char* mda, int32_t act);
inp_t cli_init(bool scr);
inp_t cli_message(const char *msg, bool bck);
inp_t cli_finish(const char *msg);
inp_t cli_working(const char *msg);
inp_t cli_bool(const char *msg, const char *hlp, const char *yes, const char *nay, bool bck);
inp_t cli_string(const char *msg, const char *hlp, const char *def, bool bck, const char **ret);
inp_t cli_choice(const char *msg, const char *hlp, const char **nms, int32_t def, bool bck, int32_t *ret);
inp_t cli_options(const char *msg, const char *hlp, const char **nms, int32_t def, bool bck, int32_t *ret);
inp_t cli_number(const char *msg, const char *hlp, int32_t min, int32_t max, int32_t def, bool bck, int32_t *ret);
inp_t cli_welcome(const char *msg, int32_t *lvl, int32_t *lgf, int32_t *prt, int32_t min, bool npr, bool nlg);
inp_t cli_askdir(const char *msg, const char *hlp, bool pth, bool dsk, bool asn, const char *def, bool bck, const char **ret);
inp_t cli_askfile(const char *msg, const char *hlp, bool pth, bool dsk, const char *def, bool bck, const char **ret);
inp_t cli_confirm(const char *msg, const char *hlp, bool bck);
inp_t cli_copyfiles_setcur(const char *cur, bool nga, bool bck);
inp_t cli_copyfiles_start(const char *msg, const char *hlp, pnode_p lst, bool cnf, bool bck);

#endif
