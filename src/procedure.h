//------------------------------------------------------------------------------
// procedure.h:
//
// Management of user defined procedures
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef PROCEDURE_H_
#define PROCEDURE_H_

#include "types.h"

entry_p n_gosub(entry_p contxt);
entry_p n_procedure(entry_p contxt);
entry_p lazy(entry_p thunk);
bool lazy_var(entry_p ref, const char **var);

#endif
