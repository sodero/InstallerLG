//------------------------------------------------------------------------------
// strop.c:
//
// String operations
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "eval.h"
#include "strop.h"
#include "util.h"
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef AMIGA
#include <dos/dos.h>
#include <proto/dos.h>
#endif

//------------------------------------------------------------------------------
// (cat <string1> <string2>...)
//     returns concatenation of strings
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_cat(entry_p contxt)
{
    // We need at least one string.
    C_SANE(1, NULL);

    // Start with a string length of LG_STRLEN.
    char *buf = DBG_ALLOC(calloc(LG_STRLEN + 1, 1));

    // Exit on OOM.
    LG_ASSERT(buf, end());

    // Iterate over all arguments.
    for(size_t cur = 0, len = 0, cnt = LG_STRLEN; exists(contxt->children[cur]);
        cur++)
    {
        // Resolve the current argument.
        const char *arg = str(contxt->children[cur]);

        // Return an empty string if argument couldn't be resolved.
        if(DID_ERR)
        {
            free(buf);
            return end();
        }

        // Next argument if the current is empty.
        size_t alen = strlen(arg);

        if(!alen)
        {
            continue;
        }

        // Increase the total string length.
        len += alen;

        // Allocate a bigger buffer if necessary.
        if(len > cnt)
        {
            char *tmp;

            // Double up until we have enough.
            while(cnt && cnt < len)
            {
                cnt = cnt << 1;
            }

            tmp = DBG_ALLOC(calloc(cnt + 1, 1));

            if((!tmp || !cnt) && PANIC(contxt))
            {
                free(tmp);
                free(buf);
                return end();
            }

            // Copy contents to the new buffer and free the old one.
            memcpy(tmp, buf, len - alen + 1);
            free(buf);
            buf = tmp;
        }

        // By now we're ready to append.
        strncat(buf, arg, cnt - strlen(buf));
    }

    // Return the concatenation of all children.
    R_STR(buf);
}

//------------------------------------------------------------------------------
// Name:        h_fmt_escape
// Description: Determine if a string begins with an escape sequence.
//              specifier.
// Input:       const char *fmt:    Suspected format string.
// Return:      bool *:             'true' if 'fmt' is the beginning of an
//                                  escape seq.
//------------------------------------------------------------------------------
static inline bool h_fmt_escape(const char *fmt)
{
    return fmt && fmt[0] == '%' && (fmt[1] == '%' || fmt[1] == '\0');
}

//------------------------------------------------------------------------------
// A format specifier as exec's RawDoFmt() reads it. The CBM installer formats
// a format string with it (44.10: 0x1dfbc, 43.3: 0xb82e, at most 32 values):
// '%', the flags '-' (left justify) and '0' (pad with zeros), a width, '.' and
// a limit (the most characters of a string), 'l' and the type: 'd', 'u', 'x'
// (upper case), 's' or 'c'. Any other character after the '%' is printed as
// it is, without the '%', and takes no value ("%q" gives "q", "%%" "%"). The
// test machine's probe of 44.10 (2026-12-19) shows each of these. RawDoFmt()
// reads a value without 'l' as a word, where the CBM installer gives it longs,
// so 44.10 prints the high half of the value ("%d" of 42 gives 0) and reads
// the values after it out of step, the strings among them as pointers from
// half a value. Here such a value is read as with 'l'.
//------------------------------------------------------------------------------
struct fmt_t
{
    bool left, zero, limited;
    size_t width, limit;
    char type;
};

//------------------------------------------------------------------------------
// Name:        h_fmt_spec
// Description: Read a format specifier, see struct fmt_t.
// Input:       const char *fmt:    Suspected format specifier.
//              struct fmt_t *spec: The specifier, out.
// Return:      size_t:             Its length, 0 if 'fmt' isn't one or ends
//                                  before its type.
//------------------------------------------------------------------------------
static size_t h_fmt_spec(const char *fmt, struct fmt_t *spec)
{
    size_t ndx = 1;

    if(!fmt || fmt[0] != '%')
    {
        return 0;
    }

    memset(spec, 0, sizeof(*spec));

    // Flags, in any order.
    for(; fmt[ndx] == '-' || fmt[ndx] == '0'; ndx++)
    {
        spec->left = spec->left || fmt[ndx] == '-';
        spec->zero = spec->zero || fmt[ndx] == '0';
    }

    // Width, at most a screenful.
    for(; fmt[ndx] >= '0' && fmt[ndx] <= '9'; ndx++)
    {
        spec->width = spec->width < 1000 ? spec->width * 10 +
                      (size_t) (fmt[ndx] - '0') : spec->width;
    }

    // Limit.
    if(fmt[ndx] == '.')
    {
        spec->limited = true;

        for(ndx++; fmt[ndx] >= '0' && fmt[ndx] <= '9'; ndx++)
        {
            spec->limit = spec->limit < 1000 ? spec->limit * 10 +
                          (size_t) (fmt[ndx] - '0') : spec->limit;
        }
    }

    // Long or word, the same here.
    ndx += fmt[ndx] == 'l' ? 1 : 0;

    // Type, or a character to print as it is.
    if(!fmt[ndx])
    {
        return 0;
    }

    spec->type = fmt[ndx];
    return ndx + 1;
}

//------------------------------------------------------------------------------
// Name:        h_fmt_value
// Description: Format a value as a format specifier says, see struct fmt_t.
// Input:       entry_p arg:        The value.
//              struct fmt_t *spec: The specifier.
//              char *buf:          Buffer for numbers.
//              size_t len:         Size of buffer.
// Return:      const char *:       The value without width and limit.
//------------------------------------------------------------------------------
static const char *h_fmt_value(entry_p arg, const struct fmt_t *spec,
                               char *buf, size_t len)
{
    switch(spec->type)
    {
        case 's':
            return str(arg);

        case 'c':
            snprintf(buf, len, "%c", (char) num(arg));
            return buf;

        case 'u':
            snprintf(buf, len, "%lu", (unsigned long) (uint32_t) num(arg));
            return buf;

        case 'x':
            snprintf(buf, len, "%lX", (unsigned long) (uint32_t) num(arg));
            return buf;

        default:
            // Strings that aren't numbers become 0.
            return num(arg) ? str(arg) : "0";
    }
}

//------------------------------------------------------------------------------
// Name:        h_fmt_scan
// Description: Scan format string and create formatted result.
// Input:       entry_p *args:  Values to format and insert.
//              char *res:      Target buffer.
//              size_t len:     Target buffer size.
//              const char *fmt: String with format specifiers.
// Return:      bool *:         -
//------------------------------------------------------------------------------
static void h_fmt_scan(entry_p *args, char *res, size_t len, const char *fmt)
{
    struct fmt_t spec;

    for(size_t cur = 0, pos = 0, ndx = 0, n = 0; fmt[ndx] && pos + 1 < len; )
    {
        // Escape sequence.
        if(h_fmt_escape(fmt + ndx))
        {
            // Skip two characters unless we're at EOS.
            res[pos] = fmt[ndx + 1];
            ndx += res[pos++] ? 2 : 1;
        }
        // Format specifier.
        else if((n = h_fmt_spec(fmt + ndx, &spec)))
        {
            ndx += n;

            // Not a type: print the character.
            if(!strchr("dusxc", spec.type))
            {
                res[pos++] = spec.type;
            }
            // Insert formatted segment if argument exists.
            else if(exists(args[cur]))
            {
                char buf[32];
                const char *val = h_fmt_value(args[cur++], &spec, buf,
                                              sizeof(buf));
                size_t vlen = strlen(val);

                // A limit cuts strings only.
                vlen = spec.type == 's' && spec.limited && spec.limit < vlen ?
                       spec.limit : vlen;

                size_t pad = spec.width > vlen ? spec.width - vlen : 0;

                // Zeros go after the sign of a number, which counts in the
                // width: "%05ld" of -42 gives "-0042", as in 44.10 (which
                // loses the text after such a number, a bug of its own).
                if(spec.zero && !spec.left && pad && *val == '-' &&
                   spec.type != 's' && pos + 1 < len)
                {
                    res[pos++] = *val++;
                    vlen--;
                }

                // A string or number right justified, padded with spaces or
                // zeros, or left justified.
                if(!spec.left)
                {
                    for(; pad && pos + 1 < len; pad--)
                    {
                        res[pos++] = spec.zero ? '0' : ' ';
                    }
                }

                for(size_t i = 0; i < vlen && pos + 1 < len; i++)
                {
                    res[pos++] = val[i];
                }

                for(; pad && pos + 1 < len; pad--)
                {
                    res[pos++] = ' ';
                }
            }
        }
        else
        {
            // No format specifier.
            res[pos++] = fmt[ndx++];
        }
    }
}

//------------------------------------------------------------------------------
// Name:        h_fmt_new_buffer
// Description: Allocate buffers big enough to hold formatted string and the
//              non evaluated values to insert.
// Input:       entry_p contxt: Execution context.
//              entry_p *args:  Output: values to format and insert.
//              char *res:      Output: target buffer.
// Return:      size_t:         Size of target buffer.
//------------------------------------------------------------------------------
static size_t n_fmt_new_buffer(entry_p contxt, entry_p **args, char **res)
{
    // Start with one empty segment.
    size_t ndx = 1;

    if(contxt->children)
    {
        // Count the number of arguments.
        while(exists(C_ARG(ndx)))
        {
            ndx++;
        }
    }

    // Allocate memory to hold all arguments.
    *args = DBG_ALLOC(calloc(ndx, sizeof(entry_p)));

    if(!(*args))
    {
        return false;
    }

    // Start with room for the specifiers, and for the width and the digits
    // of a number each of them may add.
    size_t len = strlen(contxt->name);

    for(const char *fmt = strchr(contxt->name, '%'); fmt;
        fmt = strchr(fmt + 1, '%'))
    {
        struct fmt_t spec;
        len += h_fmt_spec(fmt, &spec) ? spec.width + 32 : 0;
    }

    // Left to right, like 44.10: arguments may have side effects.
    for(size_t i = 1; i < ndx; i++)
    {
        // Increment by the length of all strings.
        (*args)[i - 1] = resolve(C_ARG(i));
        len += strlen(str((*args)[i - 1]));
    }

    // Allocate room for the concatenated result.
    *res = DBG_ALLOC(calloc(++len, 1));

    if(!(*res))
    {
        // No target buffer.
        free(*args);
        *res = NULL;
        *args = NULL;

        return 0;
    }

    return len;
}

//------------------------------------------------------------------------------
// ("<fmt>" <expr1> <expr2>)
//     returns a formatted string
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_fmt(entry_p contxt)
{
    // No arguments needed.
    C_SANE(0, NULL);

    char *res = NULL;
    entry_p *args = NULL;
    size_t len = n_fmt_new_buffer(contxt, &args, &res);

    // Exit on OOM.
    LG_ASSERT(len, end());

    // The scan can never fail.
    h_fmt_scan(args, res, len, contxt->name);

    // Owned by us.
    free(args);

    R_STR(res);
}

//------------------------------------------------------------------------------
// Name:        h_pathonly
// Description: Get path part from file path.
// Input:       const char *full:   Path to file.
// Return:      const char *:       Path part of full or NULL on failure.
//------------------------------------------------------------------------------
char *h_pathonly(const char *full)
{
    size_t len = strlen(full);

    // Scan backwards.
    while(len--)
    {
        // If we find a delimiter, then we have the path to the left of it.
        if(full[len] == '/' || full[len] == ':' )
        {
            // Get termination for free.
            char *path = DBG_ALLOC(calloc(len + 2, 1));

            if(!path)
            {
                return NULL;
            }

            // Copy full path.
            memcpy(path, full, len + 1);

            // Cut trailing '/' if preceded by something absolute, dir or vol.
            // A name of one character counts, as in the CBM installer, which
            // cuts where PathPart() points: (pathonly "c/mytool") is "c".
            if(len > 0 && path[len] == '/' && path[len - 1] != '/' &&
               path[len - 1] != ':')
            {
                path[len] = '\0';
            }

            return path;
        }
    }

    // Current dir.
    return DBG_ALLOC(strdup(""));
}

//------------------------------------------------------------------------------
// (pathonly <path>)
//     return dir part of path (see fileonly)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_pathonly(entry_p contxt)
{
    // One argument.
    C_SANE(1, NULL);

    char *path = h_pathonly(str(C_ARG(1)));

    // Exit on OOM.
    LG_ASSERT(path, end());

    R_STR(path);
}

//------------------------------------------------------------------------------
// (patmatch <pattern> <string>)
//     Does <pattern> match <string> ? TRUE : FALSE
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_patmatch(entry_p contxt)
{
    // Two arguments.
    C_SANE(2, NULL);

    #if defined(AMIGA) && !defined(LG_TEST)
    // Pattern and string to match.
    char *pat = str(C_ARG(1)), *mat = str(C_ARG(2));

    // Try to tokenize pattern.
    LONG w = ParsePatternNoCase(pat, buf_raw(), buf_len());

    // Can we parse the pattern?
    if(w >= 0)
    {
        // Use pattern matching or case insensitive string comparison. Like
        // the CBM installer 44.10, an empty string never matches: its
        // pattern helper (0x5f4e) gives the length of the string when the
        // pattern matches it, 0 otherwise, and (patmatch) is 1 when that is
        // above 0 (0xa20c), so (patmatch "" "") is 0 there (#197).
        bool r = *mat && (w ? MatchPatternNoCase(buf_raw(), mat) :
                          !strcasecmp(pat, mat));
        R_NUM(r ? LG_TRUE : LG_FALSE);
    }

    // Could not parse pattern.
    R_NUM(LG_FALSE);
    #else
    // Testing.
    R_NUM(LG_FALSE);
    #endif
}

//------------------------------------------------------------------------------
// (strlen <string>)
//     returns string length
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_strlen(entry_p contxt)
{
    // One argument.
    C_SANE(1, NULL);

    // Set and return.
    R_NUM((int32_t) strlen(str(C_ARG(1))));
}

//------------------------------------------------------------------------------
// (substr <string> <start> [<count>])
//     returns a substring of <string>
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_substr(entry_p contxt)
{
    // We need at least two arguments.
    C_SANE(2, NULL);

    const char *arg = str(C_ARG(1));
    int32_t off = num(C_ARG(2)), len = (int32_t) strlen(arg);

    // Is there a limitation on the number of characters?
    if(exists(C_ARG(3)))
    {
        // Get the number of characters to copy.
        int32_t chr = num(C_ARG(3));

        // Use the limitations used by the CBM installer.
        if(off >= len || chr <= 0 || off < 0)
        {
            // Empty string.
            R_EST;
        }

        char *ret = DBG_ALLOC(calloc((size_t) len + 1, 1));

        // Exit on OOM.
        LG_ASSERT(ret, end());

        // Cap values, set and return.
        len -= off;
        len = len < chr ? len : chr;
        memcpy(ret, arg + off, len);
        R_STR(ret);
    }

    // Copy until the end of the string. Max cap.
    if(off >= len)
    {
        // Empty string.
        R_EST;
    }

    // Min cap.
    if(off > 0)
    {
        char *ret = DBG_ALLOC(calloc((size_t) len + 1, 1));

        // Exit on OOM.
        LG_ASSERT(ret, end());

        // All values are already capped, just copy.
        memcpy(ret, arg + off, len - off);
        R_STR(ret);
    }

    // Return full string.
    return C_ARG(1);
}

//------------------------------------------------------------------------------
// (tackon <path> <file>)
//     return properly concatenated file to path
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_tackon(entry_p contxt)
{
    // Two arguments.
    C_SANE(2, NULL);

    // Left to right, like 44.10: arguments may have side effects.
    const char *pre = str(C_ARG(1)), *suf = str(C_ARG(2));

    // All work is done by the helper.
    char *ret = h_tackon(contxt, pre, suf);

    if(!ret)
    {
        // Empty string. Error set by h_tackon().
        R_EST;
    }

    // Success.
    R_STR(ret);
}

//------------------------------------------------------------------------------
// Name:        h_tackon
// Description: Concatenate directory and file strings
// Input:       entry_p contxt:     The execution context.
//              const char *pre:    The directory.
//              const char *suf:    The file.
// Return:      const char *:       The dir/file concatenation.
//------------------------------------------------------------------------------
char *h_tackon(entry_p contxt, const char *pre, const char *suf)
{
    if(!pre || !suf)
    {
        // Bad input.
        return NULL;
    }

    size_t lep = strlen(pre), les = strlen(suf);

    // No point doing this if both strings are empty.
    if(!lep && !les)
    {
        return NULL;
    }

    // In strict mode, the filename is not allowed to end with a delimiter.
    if(les && (suf[les - 1] == '/' || suf[les - 1] == ':')
       && get_num(contxt, "@strict"))
    {
        ERR(ERR_NOT_A_FILE, suf);
        return NULL;
    }

    // Ignore the path part if the file part is an absolute Amiga path.
    if(strchr(suf, ':'))
    {
        lep = 0;
    }

    // Allocate memory to hold path, filename, delimiter and termination.
    size_t let = lep + les + 2;
    char *ret = DBG_ALLOC(calloc(let, 1));

    // Exit in OOM.
    LG_ASSERT(ret, NULL);

    // Copy the path and insert delimiter if it doesn't exist.
    memcpy(ret, pre, lep);

    if(lep && pre[lep - 1] != '/' && pre[lep - 1] != ':')
    {
       strncat(ret, "/", let - strlen(ret));
    }

    // Concatenate the result.
    strncat(ret, suf, let - strlen(ret));
    return ret;
}
