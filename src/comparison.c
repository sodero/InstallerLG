//------------------------------------------------------------------------------
// comparison.c:
//
// Comparison operators
//------------------------------------------------------------------------------
// Copyright (C) 2018-2023, Ola Söder. All rights reserved.
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "comparison.h"
#include "error.h"
#include "eval.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

//------------------------------------------------------------------------------
// Name:        h_cmp_numbers
// Description: Test if both arguments can be interpreted as numbers.
// Input:       entry_p lhs:    Left argument.
//              entry_p rhs:    Right argument.
// Return:      bool:           'true' or 'false'.
//------------------------------------------------------------------------------
static bool h_cmp_numbers(entry_p alfa, entry_p beta)
{
    // Numbers and dangles can be treated as equals.
    return (alfa->type == NUMBER || alfa->type == DANGLE) &&
           (beta->type == NUMBER || beta->type == DANGLE);
}

//------------------------------------------------------------------------------
// Name:        h_cmp_strings
// Description: Test if both arguments can be treated as strings.
// Input:       entry_p lhs:    Left argument.
//              entry_p rhs:    Right argument.
// Return:      bool:           'true' or 'false'.
//------------------------------------------------------------------------------
static bool h_cmp_strings(entry_p alfa, entry_p beta)
{
    // Don't trust strings, we might be out of memory.
    return alfa->type == STRING && alfa->name != NULL && beta->type == STRING &&
           beta->name != NULL;
}

//------------------------------------------------------------------------------
// Name:        h_cmp_text
// Description: The text of a comparison argument: a string as it is, a number
//              (or a dangle, 0) in decimal.
// Input:       entry_p alfa:   Argument.
//              char *buf:      LG_NUMLEN characters for a number.
// Return:      const char *:   The text.
//------------------------------------------------------------------------------
static const char *h_cmp_text(entry_p alfa, char *buf)
{
    if(alfa->type == STRING)
    {
        // Don't trust strings, we might be out of memory.
        return alfa->name != NULL ? alfa->name : "";
    }

    snprintf(buf, LG_NUMLEN, "%d", (int) alfa->id);
    return buf;
}

//------------------------------------------------------------------------------
// Name:        h_cmp_mixed
// Description: Compare a string with a number. Like the CBM implementation,
//              write the number in decimal and compare the two strings, so
//              (< 1245219 "459725") is true. TimeGuardian's MUI check
//              (< MuiVersion "459725") aborts the script that way.
// Input:       entry_p lhs:    Left argument.
//              entry_p rhs:    Right argument.
// Return:      int32_t:        Left - right.
//------------------------------------------------------------------------------
static int32_t h_cmp_mixed(entry_p alfa, entry_p beta)
{
    char lhs[LG_NUMLEN], rhs[LG_NUMLEN];
    return (int32_t) strcmp(h_cmp_text(alfa, lhs), h_cmp_text(beta, rhs));
}

//------------------------------------------------------------------------------
// Name:        h_cmp
// Description: Helper function for n_eq, n_gt, n_gte, n_lt, n_lte, n_ne.
// Input:       entry_p lhs:    Left argument.
//              entry_p rhs:    Right argument.
// Return:      int32_t:        Left - right.
//------------------------------------------------------------------------------
static int32_t h_cmp(entry_p lhs, entry_p rhs)
{
    // Resolve both arguments. We don't need to check for failures; we will
    // always get something to compare.
    entry_p alfa = resolve(lhs), beta = resolve(rhs);

    // Do we have two numbers (or something that can be treated as such)?
    if(h_cmp_numbers(alfa, beta))
    {
        return alfa->id - beta->id;
    }

    // Use normal string comparison if both arguments are strings.
    if(h_cmp_strings(alfa, beta))
    {
        return (int32_t) strcmp(alfa->name, beta->name);
    }

    // We have a string and a number / dangle.
    return h_cmp_mixed(alfa, beta);
 }

//------------------------------------------------------------------------------
// Name:        h_extra
// Description: Evaluate the arguments after the first two. The CBM
//              implementation evaluates them without comparing them, e.g.
//              (= (exists "x") 0 (makedir "x")) always runs (makedir).
// Input:       entry_p contxt:  The execution context.
//              int32_t res:     The result of the comparison.
// Return:      int32_t:         The result of the comparison, unchanged.
//------------------------------------------------------------------------------
static int32_t h_extra(entry_p contxt, int32_t res)
{
    for(size_t i = 2; exists(C_ARG(2)) && exists(contxt->children[i]) &&
                      NOT_ERR; i++)
    {
        resolve(contxt->children[i]);
    }

    return res;
}

//------------------------------------------------------------------------------
// (= <expr1> <expr2>)
//     equality test (returns 0 or 1)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_eq(entry_p contxt)
{
    // Contrary to what the documentation says, the CBM implementation accepts
    // a single argument. This is obviously a bug, but let's support it anyway
    // since it can be found in some broken scripts.
    C_SANE(1, NULL);

    // Translate the result of h_cmp or return 'true' dummy value. Extra
    // arguments are evaluated but not compared.
    R_NUM(h_extra(contxt, exists(C_ARG(2)) && h_cmp(C_ARG(1), C_ARG(2)) != 0 ?
                          LG_FALSE : LG_TRUE));
}

//------------------------------------------------------------------------------
// (< <expr1> <expr2>)
//     greater than test (returns 0 or 1)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_gt(entry_p contxt)
{
    // Contrary to what the documentation says, the CBM implementation accepts
    // a single argument. This is obviously a bug, but let's support it anyway
    // since it can be found in some broken scripts.
    C_SANE(1, NULL);

    // Translate the result of h_cmp or return 'true' dummy value. Extra
    // arguments are evaluated but not compared.
    R_NUM(h_extra(contxt, exists(C_ARG(2)) && h_cmp(C_ARG(1), C_ARG(2)) <= 0 ?
                          LG_FALSE : LG_TRUE));
}

//------------------------------------------------------------------------------
// (>= <expr1> <expr2>)
//     greater than or equal test (returns 0 or 1)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_gte(entry_p contxt)
{
    // Contrary to what the documentation says, the CBM implementation accepts
    // a single argument. This is obviously a bug, but let's support it anyway
    // since it can be found in some broken scripts.
    C_SANE(1, NULL);

    // Translate the result of h_cmp or return 'true' dummy value. Extra
    // arguments are evaluated but not compared.
    R_NUM(h_extra(contxt, exists(C_ARG(2)) && h_cmp(C_ARG(1), C_ARG(2)) < 0 ?
                          LG_FALSE : LG_TRUE));
}

//------------------------------------------------------------------------------
// (< <expr1> <expr2>)
//     less than test (returns 0 or 1)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_lt(entry_p contxt)
{
    // Contrary to what the documentation says, the CBM implementation accepts
    // a single argument. This is obviously a bug, but let's support it anyway
    // since it can be found in some broken scripts.
    C_SANE(1, NULL);

    // Translate the result of h_cmp or return 'true' dummy value. Extra
    // arguments are evaluated but not compared.
    R_NUM(h_extra(contxt, exists(C_ARG(2)) && h_cmp(C_ARG(1), C_ARG(2)) >= 0 ?
                          LG_FALSE : LG_TRUE));
}

//------------------------------------------------------------------------------
// (<= <expr1> <expr2>)
//     less than or equal test (returns 0 or 1)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_lte(entry_p contxt)
{
    // Contrary to what the documentation says, the CBM implementation accepts
    // a single argument. This is obviously a bug, but let's support it anyway
    // since it can be found in some broken scripts.
    C_SANE(1, NULL);

    // Translate the result of h_cmp or return 'true' dummy value. Extra
    // arguments are evaluated but not compared.
    R_NUM(h_extra(contxt, exists(C_ARG(2)) && h_cmp(C_ARG(1), C_ARG(2)) > 0 ?
                          LG_FALSE : LG_TRUE));
}

//------------------------------------------------------------------------------
// (<> <expr1> <expr2>)
//     inequality test (returns 0 or 1)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_neq(entry_p contxt)
{
    // Contrary to what the documentation says, the CBM implementation accepts
    // a single argument. This is obviously a bug, but let's support it anyway
    // since it can be found in some broken scripts.
    C_SANE(1, NULL);

    // Translate the result of h_cmp or return 'false' dummy value. Extra
    // arguments are evaluated but not compared.
    R_NUM(h_extra(contxt, exists(C_ARG(2)) && h_cmp(C_ARG(1), C_ARG(2)) != 0 ?
                          LG_TRUE : LG_FALSE));
}
