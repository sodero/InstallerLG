//------------------------------------------------------------------------------
// alloc.h:
//
// Functions for allocation and management of entry_t data objects.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef ALLOC_H_
#define ALLOC_H_

#include "types.h"
#include <stdbool.h>
#include <stddef.h>

//------------------------------------------------------------------------------
// Allocation of entry_t types.
//------------------------------------------------------------------------------
entry_p new_contxt(void);
entry_p new_number(int32_t num);
entry_p new_string(char *name);
entry_p new_symbol(char *name);
entry_p new_symref(char *name, int32_t line);
entry_p new_cusref(char *name, int32_t line, entry_p arg);
entry_p new_option(char *name, opt_t type, entry_p chl);
entry_p new_custom(char *name, int32_t line, entry_p sym, entry_p chl);
entry_p new_native(char *name, int32_t line, call_t call, entry_p chl, type_t type);

//------------------------------------------------------------------------------
// String literals with a NUL in them: their lengths in bytes, from the lexer to
// new_string() (issue #355).
//------------------------------------------------------------------------------
void nul_note(const char *name, size_t len);
void nul_forget(void);
char *nul_strdup(entry_p entry);

//------------------------------------------------------------------------------
// Utility functions.
//------------------------------------------------------------------------------
void del(entry_p entry);
entry_p append(entry_p **dst, entry_p ent);
entry_p merge(entry_p dst, entry_p src);
entry_p push(entry_p dst, entry_p src);
entry_p push_pair(entry_p dst, entry_p src);
entry_p nest(entry_p opts);
entry_p keep(entry_p dst, entry_p opts, int32_t id);
entry_p hoist(entry_p contxt, bool sub);
entry_p stray(entry_p entry);
entry_p lift(entry_p cmd, size_t skip);
entry_p end(void);

#endif
