//------------------------------------------------------------------------------
// eval.h:
//
// Functions for evaluation of entry_t objects.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef EVAL_H_
#define EVAL_H_

#include "types.h"
#include <stdbool.h>

//------------------------------------------------------------------------------
// How run() ended, for main(), refer to run().
//------------------------------------------------------------------------------
typedef struct
{
    int32_t rc;                 // AmigaDOS return code: 0, 5, 10 or 20.
    int32_t ioerr;              // AmigaDOS error code for IoErr(), or 0.
} outcome_t;

int32_t num(entry_p entry);
bool tru(entry_p entry);
void run(entry_p entry, outcome_t *out);
char *str(entry_p entry);
entry_p invoke(entry_p entry);
void retraced(entry_p list, entry_p val);
void backed(entry_p cmd, entry_p val);
entry_p resolve(entry_p entry);
entry_p find_symbol(entry_p entry);
entry_p find_lazy(entry_p entry);
entry_p *frame(entry_p fn);
entry_p find_local(entry_p entry);
entry_p lazy(entry_p sym);
entry_p own_value(entry_p ref, entry_p val);
bool lazy_var(entry_p ref, const char **var, entry_p *frm);

#endif
