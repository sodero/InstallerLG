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

int32_t num(entry_p entry);
bool tru(entry_p entry);
void run(entry_p entry);
void run_exit(void);
int32_t run_rc(void);
char *str(entry_p entry);
entry_p invoke(entry_p entry);
void retraced(entry_p list, entry_p val);
void backed(entry_p cmd, entry_p val);
entry_p resolve(entry_p entry);
entry_p find_symbol(entry_p entry);

#endif
