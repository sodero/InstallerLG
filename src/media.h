//------------------------------------------------------------------------------
// media.h:
//
// Multimedia features
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef MEDIA_H_
#define MEDIA_H_

#include "types.h"

entry_p n_backdrop(entry_p contxt);
entry_p n_closemedia(entry_p contxt);
entry_p n_effect(entry_p contxt);
bool effect_none(entry_p effect);
entry_p n_setmedia(entry_p contxt);
entry_p n_showmedia(entry_p contxt);

#endif
