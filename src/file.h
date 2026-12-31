//------------------------------------------------------------------------------
// file.h:
//
// File operations
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef FILE_H_
#define FILE_H_

#include "types.h"
#include <stdbool.h>
#include <stdio.h>

entry_p n_copyfiles(entry_p contxt);
entry_p n_copylib(entry_p contxt);
entry_p n_delete(entry_p contxt);
entry_p n_exists(entry_p contxt);
entry_p n_expandpath(entry_p contxt);
entry_p n_fileonly(entry_p contxt);
entry_p n_foreach(entry_p contxt);
entry_p n_makeassign(entry_p contxt);
entry_p n_makedir(entry_p contxt);
entry_p n_protect(entry_p contxt);
entry_p n_startup(entry_p contxt);
entry_p n_textfile(entry_p contxt);
entry_p n_tooltype(entry_p contxt);
entry_p n_transcript(entry_p contxt);
entry_p n_rename(entry_p contxt);

int32_t h_exists(const char *name);
const char *h_dirpart(const char *path, bool dir, bool *vol, char *buf,
                      size_t siz);
FILE *h_fopen(entry_p contxt, const char *name, const char *mode, bool force);
void h_fclose(FILE **file);
void h_log(entry_p contxt, const char *fmt, ...);
bool h_confirm(entry_p contxt, const char *hlp, const char *msg, ...);

struct pnode_t;
bool h_entry(const struct pnode_t *node);
const char *h_entry_name(const struct pnode_t *node);
int32_t h_entry_drop(struct pnode_t *ent);

//------------------------------------------------------------------------------
// Exchange (GUI) datatypes
//------------------------------------------------------------------------------
struct pnode_t
{
    struct pnode_t *next;
    char *name;
    char *copy;
    int32_t type;
    int32_t pos;

    // What the directory scan found on a file (#274), so that its copy needn't
    // look again: its protection bits and date (days, minutes, ticks). Only
    // set for a file without a comment, as h_filetree() finds them.
    bool met;
    int32_t prm;
    int32_t date[3];

    // An entry of the (copyfiles) list, the source's own or a (choices) one,
    // not something in a drawer that is copied as a whole. Like the CBM
    // installer, only these are logged (#274): 44.10 logs a drawer as one
    // line, not each file in it.
    bool top;

    // The drawer of the scan that a file is in, and for a drawer whether this
    // (copyfiles) made it: then nothing was in it, and its files needn't look
    // for one there before they are written (#274).
    struct pnode_t *dir;
    bool fresh;

    // A file found by the directory scan, which has seen all of its drawer:
    // 'icon' says if there is an icon of it, a file named as it with .info,
    // so that (infos) needn't look for one (#274).
    bool scanned;
    bool icon;

    // Copied or left out with the node before it, not an entry of its own:
    // the icon of a drawer with (infos), a .font file (see h_entry).
    bool along;
};

//------------------------------------------------------------------------------
// What (noposition) resets after the copy of a pnode_t. Like the CBM installer,
// only icons that go with an entry that is copied on its own: not those in
// drawers that are copied as a whole, nor icons that are entries themselves.
//------------------------------------------------------------------------------
#define POS_NONE 0 // Nothing.
#define POS_WITH 1 // The icon copied with the file, with (infos).
#define POS_SELF 2 // This icon, that of the drawer before it.

typedef struct pnode_t * pnode_p;

#endif
