//------------------------------------------------------------------------------
// alloc.c:
//
// Functions for allocation and management of entry_t data objects.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "control.h"
#include "procedure.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//------------------------------------------------------------------------------
// Name:        new_contxt
// Description: Allocate CONTXT.
// Input:       -
// Return:      entry_p:    A CONTXT on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_contxt(void)
{
    // Memory for LG_VECLEN children and symbols, it will be grown if necessary.
    entry_p *children = DBG_ALLOC(calloc(LG_VECLEN + 1, sizeof(entry_p))),
            *symbols = DBG_ALLOC(calloc(LG_VECLEN + 1, sizeof(entry_p)));

    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof(entry_t)));

    if(entry && symbols && children)
    {
        entry->children = children;
        entry->symbols = symbols;
        entry->type = CONTXT;

        // Set sentinel values.
        entry->children[LG_VECLEN] = end();
        entry->symbols[LG_VECLEN] = end();
        return entry;
    }

    free(entry);
    free(symbols);
    free(children);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        new_number
// Description: Allocate NUMBER.
// Input:       int32_t num:    The initial value.
// Return:      entry_p:        A NUMBER on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_number(int32_t num)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof(entry_t)));

    if(entry)
    {
        // The value of a NUMBER equals its ID.
        entry->type = NUMBER;
        entry->id = num;
        return entry;
    }

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// String literals with a NUL in them and their lengths in bytes, from the lexer
// (nul_note) until new_string() takes them (h_nul_take). Two, as the parser may
// read the next token before it makes a STRING of the one before. Emptied by
// init() (nul_forget), when the script has been parsed and before it runs, so
// that a literal that never became a STRING, the format string of a (fmt)
// call, can't give its length to a later allocation at the same address. A
// parse that fails runs nothing.
//------------------------------------------------------------------------------
static struct { const char *name; int32_t len; } h_nul[2];

//------------------------------------------------------------------------------
// Name:        nul_note
// Description: Note the length in bytes of a string literal with a NUL in it,
//              for new_string(). Like the CBM installer, (textfile) writes all
//              of it (issue #355); anything else stops at the first NUL.
// Input:       const char *name:   The string, as the lexer made it.
//              size_t len:         Its length in bytes.
// Return:      -
//------------------------------------------------------------------------------
void nul_note(const char *name, size_t len)
{
    // Take a free slot, or drop the older note.
    if(h_nul[0].name && h_nul[1].name)
    {
        h_nul[0] = h_nul[1];
        h_nul[1].name = NULL;
    }

    size_t slot = h_nul[0].name ? 1 : 0;
    h_nul[slot].name = name;
    h_nul[slot].len = (int32_t) len;
}

//------------------------------------------------------------------------------
// Name:        nul_forget
// Description: Forget all notes of nul_note(), once the script is parsed.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void nul_forget(void)
{
    h_nul[0].name = h_nul[1].name = NULL;
}

//------------------------------------------------------------------------------
// Name:        nul_strdup
// Description: Copy the name of an entry: all of a STRING with a NUL in it, its
//              id + 1 bytes (issue #355), the C string of anything else.
// Input:       entry_p entry:  The entry, with a name.
// Return:      char *:         The copy, or NULL if out of memory.
//------------------------------------------------------------------------------
char *nul_strdup(entry_p entry)
{
    // Validate input.
    LG_ASSERT(entry && entry->name, NULL);

    size_t len = entry->type == STRING && entry->id > 0 ? (size_t) entry->id :
                 strlen(entry->name);

    char *copy = DBG_ALLOC(malloc(len + 1));

    if(copy)
    {
        memcpy(copy, entry->name, len + 1);
    }

    return copy;
}

//------------------------------------------------------------------------------
// Name:        h_nul_take
// Description: new_string() helper. The length in bytes nul_note() noted for a
//              string, which is forgotten then.
// Input:       const char *name:   The string.
// Return:      int32_t:            The length, or 0 if none was noted.
//------------------------------------------------------------------------------
static int32_t h_nul_take(const char *name)
{
    for(size_t slot = 0; slot < 2; slot++)
    {
        if(h_nul[slot].name == name)
        {
            h_nul[slot].name = NULL;
            return h_nul[slot].len;
        }
    }

    return 0;
}

//------------------------------------------------------------------------------
// Name:        new_string
// Description: Allocate STRING.
// Input:       char *name:    A pointer to a null terminated string. The string
//                             won't be copied and it will be free:d by del()
//                             so it must be allocated by the calling function.
// Return:      entry_p:       A STRING on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_string(char *name)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof (entry_t)));

    if(DBG_ADDR(name) && entry)
    {
        // The value of a string equals its name. A literal with a NUL in it
        // has its length in bytes as id (issue #355); others have 0.
        entry->type = STRING;
        entry->name = name;
        entry->id = h_nul_take(name);
        return entry;
    }

    // We need to free 'name' also, since we own it.
    free(name);
    free(entry);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        new_symbol
// Description: Allocate SYMBOL.
// Input:       char *name: The name of the symbol. The string won't be copied
//                          and it will be free:d by del() so it must be
//                          allocated by the calling function.
// Return:      entry_p:    A SYMBOL on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_symbol(char *name)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof(entry_t)));

    if(DBG_ADDR(name) && entry)
    {
        // The value of the symbol will dangle until the first (set).
        entry->resolved = end();
        entry->type = SYMBOL;
        entry->name = name;
        return entry;
    }

    // We need to free 'name' also, since we own it.
    free(name);
    free(entry);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        reparent_and_set
// Description: Reparent entries and set resolved value.
// Input:       entry_p *chl:   A vector with entries to reparent.
//              entry_p par:    Parent entry.
//              entry_p res:    Resolved value. If NULL no value will be set.
// Return:      -
//------------------------------------------------------------------------------
static void reparent_and_set(entry_p *chl, entry_p par, entry_p res)
{
    if(!chl || !par)
    {
        // Nothing to do.
        return;
    }

    // Reparent all given entries.
    for(entry_p *cur = chl; exists(*cur); cur++)
    {
        if(res)
        {
            // Set resolved value.
            (*cur)->resolved = res;
        }

        // Reparent current entry.
        (*cur)->parent = par;
    }
}

//------------------------------------------------------------------------------
// Name:        new_custom
// Description: Allocate CUSTOM, a user defined procedure / function.
// Input:       char *name:   The name of the function. This string won't be
//                            copied and it will be free:d by del(...) so it
//                            must be allocated by the calling function.
//              int32_t line: The source code line number.
//              entry_p sym:  A CONTXT with symbols or NULL.
//              entry_p chl:  A CONTXT with children, functions.
// Return:      entry_p:      A CUSTOM on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_custom(char *name, int32_t line, entry_p sym, entry_p chl)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof(entry_t)));

    if(DBG_ADDR(name) && entry)
    {
        entry->type = CUSTOM;
        entry->name = name;
        entry->id = line;

        // Move symbols if we have any, adopt and clear the 'resolved' status.
        if(sym && sym->symbols)
        {
            // Transfer and delete input.
            entry->symbols = sym->symbols;
            sym->symbols = NULL;
            del(sym);

            // Reparent all symbols. Let the return value dangle.
            reparent_and_set(entry->symbols, entry, end());
        }

        // We're finished if we don't have any children to adopt.
        if(!chl || !chl->children)
        {
            return entry;
        }

        // Transfer children and free the input.
        entry->children = chl->children;
        chl->children = NULL;
        del(chl);

        // Reparent all children. Don't touch the resolved value.
        reparent_and_set(entry->children, entry, NULL);

        return entry;
    }

    // All or nothing, we own 'name', 'chl' and 'sym'.
    del(chl);
    del(sym);
    free(name);
    free(entry);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        new_symref
// Description: Allocate SYMREF, a reference to a symbol / variable.
// Input:       char *name:     The name of the referenced symbol. This string
//                              won't be copied and it will be free:d by del()
//                              so it must be allocated by the calling function.
//              int32_t line:   The source code line number.
// Return:      entry_p:        A SYMREF on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_symref(char *name, int32_t line)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof(entry_t)));

    // All references must have a name and a line number. Line numbers are used
    // in error messages when referring to non existing symbols in strict mode.
    if(DBG_ADDR(name) && entry && (line > 0))
    {
        entry->type = SYMREF;
        entry->name = name;
        entry->id = line;
        return entry;
    }

    // We need to free 'name', since we own it.
    free(name);
    free(entry);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        move_contxt
// Description: Move children and symbols from one context to another. The empty
//              source context will be freed afterwards.
// Input:       entry_p dst:    The destination context.
//              entry_p src:    The source context.
// Return:      -
//------------------------------------------------------------------------------
static void move_contxt(entry_p dst, entry_p src)
{
    // Validate input.
    LG_ASSERT(src && dst, LG_VOID);

    entry_p *sym = dst->symbols = src->symbols,
            *chl = dst->children = src->children;

    // Reparent children.
    while(exists(*chl))
    {
        (*chl)->parent = dst;
        chl++;
    }

    // Reparent symbols.
    while(exists(*sym))
    {
        (*sym)->parent = dst;
        sym++;
    }

    // Free the source.
    src->children = NULL;
    src->symbols = NULL;
    del(src);
}

//------------------------------------------------------------------------------
// Name:        new_native
// Description: Allocate NATIVE, a native, non-user-defined function.
// Input:       char *name:     The name of the function. This string won't be
//                              copied and it will be free:d by del() so it
//                              must be allocated by the calling function. It's
//                              used for decoration purposes only, it doesn't
//                              affect the execution.
//              int32_t line:   The source code line number.
//              call_t call:    A function pointer, the code to be executed.
//              entry_p chl:    The context of the function, if any.
//              type_t type:    Default return value data type.
// Return:      entry_p:        A NATIVE on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_native(char *name, int32_t line, call_t call, entry_p chl, type_t type)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof (entry_t)));

    // We require a name and a line number.
    if(DBG_ADDR(name) && DBG_ADDR(call) && entry && (line > 0))
    {
        // Allocate default return value.
        entry->resolved = type == NUMBER ? new_number(0) : type == STRING ?
                          new_string(DBG_ALLOC(strdup(""))) : end();

        // Make sure that we have a valid default return value.
        if(entry->resolved)
        {
            // ID and name are for debug only.
            entry->type = NATIVE;
            entry->name = name;
            entry->call = call;
            entry->id = line;

            // Adopt children and symbols if any.
            if(chl && chl->type == CONTXT)
            {
                move_contxt(entry, chl);
            }

            // Set parent of return value.
            entry->resolved->parent = entry;
            return entry;
        }
    }

    // We need to free 'name' and 'chl' also, since we own them.
    free(entry);
    free(name);
    del(chl);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        new_option
// Description: Allocate OPTION
// Input:       char *name:     The name of the option. This string won't be
//                              copied and it will be free:d by del() so it
//                              must be allocated by the calling function. It's
//                              used for decoration purposes only, it doesn't
//                              affect the execution.
//              opt_t type:     The option type.
//              entry_p chl:    An optional context containing children.
// Return:      entry_p:        An OPTION on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_option(char *name, opt_t type, entry_p chl)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof (entry_t)));

    // We required a name of the option for debugging purposes.
    if(DBG_ADDR(name) && entry)
    {
        // Dynamic options need a return value.
        entry->resolved = new_number(LG_FALSE);

        if(entry->resolved)
        {
            // Set parent of return value.
            entry->resolved->parent = entry;

            // Let the type be our ID.
            entry->id = (int32_t) type;
            entry->type = OPTION;
            entry->name = name;

            // Adopt contents of CONTXT, if there is any.
            if(chl && chl->type == CONTXT)
            {
                // This is for options that contain more info than just 1 / 0,
                // e.g (delopts) and (command).
                move_contxt(entry, chl);
            }

            // Dynamic options need a callback.
            if(type == OPT_IFOPT)
            {
                entry->call = n_if;
            }
            else if(type == OPT_SELOPT)
            {
                entry->call = n_select;
            }

            return entry;
        }
    }

    // We need to free 'name' and 'chl' also, since we own them.
    del(chl);
    free(name);
    free(entry);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        new_cusref
// Description: Allocate CUSREF
// Input:       char *name:     The name of the user-defined function to be
//                              invoked. This string won't be copied and it will
//                              be free:d by del() so it must be allocated by
//                              the calling function.
//              int32_t line:   The source code line number.
//              entry_p arg:    An optional context with function arguments.
// Return:      entry_p:        a CUSREF on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p new_cusref(char *name, int32_t line, entry_p arg)
{
    // We rely on everything being set to '0'
    entry_p entry = DBG_ALLOC(calloc(1, sizeof (entry_t)));

    // A line number is required to produce meaningful error messages.
    if(DBG_ADDR(name) && entry && (line > 0))
    {
        // The n_gosub function is used as trampoline.
        entry->id = line;
        entry->name = name;
        entry->type = CUSREF;
        entry->call = n_gosub;

        // Adopt function arguments if any.
        if(arg && arg->type == CONTXT)
        {
            move_contxt(entry, arg);
        }

        return entry;
    }

    // We need to free 'name' and 'arg' also, since we own them.
    free(entry);
    free(name);
    del(arg);

    (void) PANIC(NULL);
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        append
// Description: Append entry to array. Grow array if necessary.
// Input:       entry_p **dst:   The array.
//              entry_p entry:   The entry.
// Return:      entry_p:         On success, the entry. On failure, NULL.
//------------------------------------------------------------------------------
entry_p append(entry_p **dst, entry_p ent)
{
    // Validate input.
    LG_ASSERT(ent && dst && *dst, NULL);

    // Start from the beginning.
    size_t num = 0;

    // Find the first free slot if there is one.
    while(exists((*dst)[num]))
    {
        num++;
    }

    // No free slot available. More memory needed.
    if((*dst)[num])
    {
        // Everything must be set to '0'. Make the array twice as big.
        entry_p *new = DBG_ALLOC(calloc((num << 1) + 1, sizeof(entry_p)));

        // Move everything to the new array.
        if(new)
        {
            new[num << 1] = end();
            memcpy(new, *dst, num * sizeof(entry_p));
            free(*dst);
            *dst = new;
        }
        else
        {
            // Out of memory. This is a very rude way of not leaking memory
            // when out of memory. Simply overwrite previous elements after
            // deleting them.
            del((*dst)[0]);
            (*dst)[0] = ent;

            (void) PANIC(NULL);
            return ent;
        }
    }

    // Let entry be the new tail.
    (*dst)[num] = ent;
    return ent;
}

//------------------------------------------------------------------------------
// Name:        merge
// Description: Move and append all children of a context to another one. The
//              empty context will be deleted.
// Input:       entry_p dst:    The destination context.
//              entry_p src:    The source context.
// Return:      entry_p:        The destination context.
//------------------------------------------------------------------------------
entry_p merge(entry_p dst, entry_p src)
{
    // Sanity check.
    if(DBG_ADDR(dst) && DBG_ADDR(dst->children) &&
       DBG_ADDR(src) && DBG_ADDR(src->children))
    {
        // Total number of children.
        size_t num = num_children(src->children) + num_children(dst->children);

        // Make the new array big enough to hold both source and destination.
        entry_p *new = DBG_ALLOC(calloc(num + 1, sizeof(entry_p)));

        if(new)
        {
            // Start all over.
            num = 0;

            // Copy current destination children.
            for(size_t i = 0; exists(dst->children[i]); i++)
            {
                new[num] = dst->children[i];
                new[num++]->parent = dst;
            }

            // Append children of the source.
            for(size_t i = 0; exists(src->children[i]); i++)
            {
                new[num] = src->children[i];
                new[num++]->parent = dst;
            }

            // Replace the old with the new and add array sentinel.
            free(dst->children);
            dst->children = new;
            new[num] = end();
        }
        else
        {
            (void) PANIC(NULL);
        }
    }
    else
    {
        (void) PANIC(NULL);
    }

    // We own 'src' and need to free it.
    del(src);
    return dst;
}

//------------------------------------------------------------------------------
// Name:        push_symbol
// Description: Test whether a symbol is to be pushed or not.
// Input:       entry_p dst:    The destination.
//              entry_p src:    The source.
// Return:      bool:           If pushable 'true', 'false' otherwise.
//------------------------------------------------------------------------------
static bool push_symbol(entry_p dst, entry_p src)
{
    // Symbols and user-defined procedures are treated as equals.
    return ((src->type == SYMBOL || src->type == CUSTOM) &&
            (dst->type == CONTXT || dst->type == CUSTOM));
}

//------------------------------------------------------------------------------
// Name:        push
// Description: Type aware 'append' working on 'entry_t' level. Takes care of
//              children and symbols, while avoiding duplicates of the latter.
// Input:       entry_p dst:    The destination.
//              entry_p src:    The source.
// Return:      entry_p:        When successful, the source entry. On failure,
//                              NULL.
//------------------------------------------------------------------------------
entry_p push(entry_p dst, entry_p src)
{
    if((!DBG_ADDR(dst) || !DBG_ADDR(src)) && PANIC(NULL))
    {
        // We own 'src'.
        del(src);
        return dst;
    }

    // Assume we're dealing with a child.
    entry_p **dst_p = &dst->children;

    // Symbols and user-defined procedures are equals.
    if(push_symbol(dst, src))
    {
        // We can't have multiple references.
        for(size_t i = 0; exists(dst->symbols[i]); i++)
        {
            // If duplicate reference, update the existing one.
            if(!strcasecmp(dst->symbols[i]->name, src->name))
            {
                // Variables set without (set) own themselves (refer to init()
                // and init_num()) and must be deleted before an update.
                if(dst->symbols[i]->parent == dst)
                {
                    del(dst->symbols[i]);
                }

                // In the global table, whose order means nothing (see
                // swap() in eval.c), move it to the front, as lookups do.
                if(i && dst->type == CONTXT && global(dst) == dst)
                {
                    memmove(dst->symbols + 1, dst->symbols,
                            i * sizeof(entry_p));
                    i = 0;
                }

                dst->symbols[i] = src;
                return dst;
            }
        }

        // We're dealing with a symbols.
        dst_p = &dst->symbols;
    }

    // Whether symbol or child, append and reparent.
    if(*dst_p && append(dst_p, src))
    {
        src->parent = dst;
        return dst;
    }

    // Out of memory. Since we own 'src', we need to free it.
    del(src);
    (void) PANIC(NULL);
    return dst;
}

//------------------------------------------------------------------------------
// Name:        push_pair
// Description: push() for the names of (set): a symbol is appended even when
//              one with the same name is there, so that every pair is set, in
//              order, as in the CBM installer. (set v 1 v 2) gives v the value
//              2, and the second value may use the first (FENStarter's
//              pager-cmd). push() kept one symbol per name, the second value
//              lost its symbol and was never evaluated.
// Input:       entry_p dst:    The destination.
//              entry_p src:    The source.
// Return:      entry_p:        The destination.
//------------------------------------------------------------------------------
entry_p push_pair(entry_p dst, entry_p src)
{
    if(!DBG_ADDR(dst) || !DBG_ADDR(src) || !push_symbol(dst, src))
    {
        // Same as push().
        return push(dst, src);
    }

    if(dst->symbols && append(&dst->symbols, src))
    {
        src->parent = dst;
        return dst;
    }

    // Out of memory. Since we own 'src', we need to free it.
    del(src);
    (void) PANIC(NULL);
    return dst;
}

//------------------------------------------------------------------------------
// Name:        del_all
// Description: Kill all entries owned by a given parent.
// Input:       entry_p *chl:   Vector with entries.
//              entry_p par:    Parent entry.
// Return:      -
//------------------------------------------------------------------------------
static void del_all(entry_p *chl, entry_p par)
{
    if(!chl)
    {
        // Nothing to do.
        return;
    }

    // Free the entries we own. References can be anywhere.
    for(entry_p *cur = chl; exists(*cur); cur++)
    {
        if((*cur)->parent == par)
        {
            del(*cur);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        del
// Description: Free the memory occupied by 'entry' and all its children.
// Input:       entry_p entry:  The entry_p to be free:d.
// Return:      -
//------------------------------------------------------------------------------
void del(entry_p entry)
{
    // DANGLE entries are static, no need to free them.
    if(entry && entry->type != DANGLE)
    {
        // All entries might have a name.
        free(entry->name);

        // Free symbols, if any.
        del_all(entry->symbols, entry);
        free(entry->symbols);

        // Free children, if any.
        del_all(entry->children, entry);
        free(entry->children);

        // If we own any resolved entries, free them.
        if(entry->resolved && entry->resolved->parent == entry)
        {
            del(entry->resolved);
        }

        // Nothing but this entry left.
        free(entry);
    }
}

//------------------------------------------------------------------------------
// Name:        nest
// Description: Wrap options found inside an option or a function, e.g. (safe)
//              in (cat "a" (safe)), in an OPT_NESTED option. The CBM Installer
//              applies such options to the closest enclosing command, refer to
//              hoist().
// Input:       entry_p opts:   A CONTXT with the options.
// Return:      entry_p:        An OPT_NESTED OPTION on success, NULL otherwise.
//------------------------------------------------------------------------------
entry_p nest(entry_p opts)
{
    return new_option(DBG_ALLOC(strdup("nested")), OPT_NESTED, opts);
}

//------------------------------------------------------------------------------
// Name:        keep
// Description: Move the options of one kind from the options nested in an
//              option to the children of that option, where hoist() leaves
//              them, and wrap the rest for hoist(). Used for (include) in
//              (append), which the CBM Installer handles in place, e.g.
//              (textfile (dest "f") (append "a=" (include "b")) (append "c")).
// Input:       entry_p dst:    The children of the option, a CONTXT.
//              entry_p opts:   A CONTXT with the nested options.
//              int32_t id:     The kind of option to keep.
// Return:      entry_p:        The children of the option.
//------------------------------------------------------------------------------
entry_p keep(entry_p dst, entry_p opts, int32_t id)
{
    for(size_t i = 0; dst && opts && opts->children &&
                      exists(opts->children[i]);)
    {
        entry_p cur = opts->children[i];

        if(cur->type != OPTION || cur->id != id)
        {
            i++;
            continue;
        }

        // Detach and close the gap.
        for(size_t j = i; exists(opts->children[j]); j++)
        {
            opts->children[j] = exists(opts->children[j + 1]) ?
                                opts->children[j + 1] : NULL;
        }

        push(dst, cur);
    }

    // Wrap what is left, or free the empty CONTXT.
    if(opts && opts->children && exists(opts->children[0]))
    {
        return push(dst, nest(opts));
    }

    del(opts);
    return dst;
}

//------------------------------------------------------------------------------
// Name:        h_nested
// Description: Detach the OPT_NESTED options found in the children of an entry,
//              and in their children, and push them to a CONTXT. Conditional
//              options and (back) are left as they are, they are resolved when
//              the command runs, refer to opt(). An OPT_NESTED in a branch of
//              an (if) or an item of a (select) is noted with that branch in
//              h_brn: like in the CBM installer 44.10, its options are not for
//              the command when another branch runs (#203), refer to hoist()
//              and opt_ran().
// Input:       entry_p entry:  The entry to search.
//              entry_p found:  A CONTXT to hold the OPT_NESTED options found.
//              entry_p branch: The innermost branch the entry is in, or NULL.
// Return:      -
//------------------------------------------------------------------------------
#define H_BRN 32
static struct { entry_p wrap, branch; } h_brn[H_BRN];
static size_t h_brn_cnt;

static void h_nested(entry_p entry, entry_p found, entry_p branch)
{
    // Skip conditional options, (back) and procedure definitions.
    if(!entry->children || entry->type == CUSTOM || (entry->type == OPTION &&
      (entry->id == OPT_IFOPT || entry->id == OPT_SELOPT ||
       entry->id == OPT_BACK)))
    {
        return;
    }

    // The branches of an (if), after its condition, and the items of a
    // (select), the CONTXT after its index.
    bool ifs = entry->type == NATIVE && entry->call == n_if,
         sel = entry->type == CONTXT && entry->parent &&
               entry->parent->type == NATIVE && entry->parent->call ==
               n_select && entry->parent->children &&
               entry->parent->children[0] != entry;

    for(size_t i = 0; exists(entry->children[i]);)
    {
        entry_p cur = entry->children[i];

        // Only search what we own.
        if(cur->parent != entry)
        {
            i++;
            continue;
        }

        // Search the children first, nested options may contain nested options.
        h_nested(cur, found, (ifs && i) || sel ? cur : branch);

        if(cur->type != OPTION || cur->id != OPT_NESTED)
        {
            i++;
            continue;
        }

        // In a branch. If there are too many, they are for the command
        // whether the branch runs or not, as before.
        if(branch && h_brn_cnt < H_BRN)
        {
            h_brn[h_brn_cnt].wrap = cur;
            h_brn[h_brn_cnt++].branch = branch;
        }

        // Detach and close the gap.
        for(size_t j = i; exists(entry->children[j]); j++)
        {
            entry->children[j] = exists(entry->children[j + 1]) ?
                                 entry->children[j + 1] : NULL;
        }

        push(found, cur);
    }
}

//------------------------------------------------------------------------------
// Name:        h_unwrap
// Description: hoist() helper: append the options in an OPT_NESTED found by
//              h_nested() to the children of their command, or the OPT_NESTED
//              itself, as OPT_BRANCH, if it was in a branch.
// Input:       entry_p wrap:   The OPT_NESTED.
//              entry_p **vec:  The children.
//              entry_p par:    Their parent.
// Return:      -
//------------------------------------------------------------------------------
static void h_unwrap(entry_p wrap, entry_p **vec, entry_p par)
{
    // Options of a branch stay in theirs, for when the branch runs.
    entry_p brn = NULL;

    for(size_t j = 0; !brn && j < h_brn_cnt; j++)
    {
        brn = h_brn[j].wrap == wrap ? h_brn[j].branch : NULL;
    }

    if(brn && opt_branch(wrap, brn))
    {
        wrap->id = OPT_BRANCH;
        wrap->parent = append(vec, wrap) ? par : wrap->parent;
        return;
    }

    // What isn't appended stays in the wrapper, and goes with it.
    for(size_t j = 0; wrap->children && exists(wrap->children[j]); j++)
    {
        entry_p cur = wrap->children[j];
        cur->parent = append(vec, cur) ? par : cur->parent;
    }
}

//------------------------------------------------------------------------------
// Name:        hoist
// Description: Move options nested in the arguments and options of a command to
//              the command itself, e.g. (dest) in (copyfiles (source "a" (dest
//              "b"))) and (infos) in (makedir (tackon "a" "b" (infos))). This is
//              what the CBM Installer does. Commands are created bottom up, so
//              nested commands have already taken the options nested in them.
//              The options nested in an option go right after it, those in
//              the values after the values, before the options: the CBM
//              installer 44.10 takes them as they are evaluated, so of two of
//              a kind the one written last counts, (askchoice (choices "a"
//              ("b" (default 1))) (default 0)) is (default 0) (#203). They used
//              to go after all the children.
// Input:       entry_p contxt: The CONTXT that will become the command.
//              bool sub:       Put the options in a CONTXT of their own among
//                              the children, like (run) and (execute) use.
// Return:      entry_p:        The context.
//------------------------------------------------------------------------------
entry_p hoist(entry_p contxt, bool sub)
{
    // Nothing to search?
    if(!contxt || !contxt->children)
    {
        return contxt;
    }

    entry_p found = new_contxt();

    if(!found)
    {
        return contxt;
    }

    h_brn_cnt = 0;

    // The children in their new order, with the options taken out of their
    // wrappers.
    entry_p *out = sub ? NULL : DBG_ALLOC(calloc(LG_VECLEN + 1,
                                                 sizeof(entry_p)));

    if(out)
    {
        out[LG_VECLEN] = end();

        // The wrappers found and not yet unwrapped, those of the values.
        size_t num = 0;

        for(size_t i = 0; exists(contxt->children[i]); i++)
        {
            entry_p cur = contxt->children[i];

            if(cur->parent == contxt)
            {
                // Nested options may contain nested options.
                h_nested(cur, found, NULL);

                // A wrapper among the children goes, its options stay.
                if(cur->type == OPTION && cur->id == OPT_NESTED)
                {
                    push(found, cur);
                    cur = NULL;
                }
            }

            // The options of the values before the first option.
            if(cur && cur->type == OPTION)
            {
                for(; exists(found->children[num]); num++)
                {
                    h_unwrap(found->children[num], &out, contxt);
                }
            }

            if(cur && !append(&out, cur))
            {
                break;
            }

            // The options found in an option, after it.
            for(; (!cur || cur->type == OPTION) &&
                  exists(found->children[num]); num++)
            {
                h_unwrap(found->children[num], &out, contxt);
            }
        }

        // The options of the values when there are no options.
        for(; exists(found->children[num]); num++)
        {
            h_unwrap(found->children[num], &out, contxt);
        }

        free(contxt->children);
        contxt->children = out;

        // Free the empty wrappers.
        del(found);
        return contxt;
    }

    h_nested(contxt, found, NULL);

    // Options go to the command, or to the CONTXT holding its options.
    entry_p dst = contxt;

    if(sub && exists(found->children[0]))
    {
        dst = NULL;

        // Use the CONTXT of the options, if there is one, not a block among
        // the values, (run ((cat "a" (safe)))).
        for(size_t i = 0; !dst && exists(contxt->children[i]); i++)
        {
            if(contxt->children[i]->type == CONTXT &&
               contxt->children[i]->id == LG_OPTCTX)
            {
                dst = contxt->children[i];
            }
        }

        // Create one if there isn't.
        if(!dst)
        {
            dst = new_contxt();

            if(dst)
            {
                dst->id = LG_OPTCTX;
                push(contxt, dst);
            }
            else
            {
                dst = contxt;
            }
        }
    }

    // Move the options out of their wrappers.
    for(size_t i = 0; exists(found->children[i]); i++)
    {
        h_unwrap(found->children[i], &dst->children, dst);
    }

    // Free the empty wrappers.
    del(found);
    return contxt;
}

//------------------------------------------------------------------------------
// Name:        stray
// Description: Find an option nested in a function that isn't part of any
//              command, e.g. (safe) in (set x (cat "a" (safe))). The CBM
//              Installer rejects this, "parameter outside of statement". What
//              is inside an option is not searched, options are resolved when
//              the command runs, refer to opt().
// Input:       entry_p entry:  The entry to search.
// Return:      entry_p:        The OPT_NESTED option found, or NULL.
//------------------------------------------------------------------------------
entry_p stray(entry_p entry)
{
    if(!entry)
    {
        return NULL;
    }

    // Procedure bodies are found among the symbols.
    for(size_t i = 0; entry->symbols && exists(entry->symbols[i]); i++)
    {
        entry_p cur = entry->symbols[i];
        entry_p found = cur->type == CUSTOM && cur->parent == entry ?
                        stray(cur) : NULL;

        if(found)
        {
            return found;
        }
    }

    for(size_t i = 0; entry->children && exists(entry->children[i]); i++)
    {
        entry_p cur = entry->children[i];

        if(cur->parent != entry)
        {
            continue;
        }

        if(cur->type == OPTION)
        {
            if(cur->id == OPT_NESTED)
            {
                return cur;
            }

            continue;
        }

        entry_p found = stray(cur);

        if(found)
        {
            return found;
        }
    }

    return NULL;
}


//------------------------------------------------------------------------------
// Name:        h_option_branch
// Description: Tell whether a branch of an (if) picks options. A block that
//              does is reordered, statements first and options last, so that
//              resolving the block ends in an option, refer to opt().
// Input:       entry_p branch: The branch.
// Return:      bool:           'true' if the branch picks options.
//------------------------------------------------------------------------------
static entry_p h_dynopt(entry_p entry);
static bool h_option_branch(entry_p branch)
{
    if(branch->type == OPTION)
    {
        return true;
    }

    if(branch->type != CONTXT || !branch->children)
    {
        return false;
    }

    size_t num = 0, opts = 0;

    // Conditional statements may pick options too.
    for(; exists(branch->children[num]); num++)
    {
        entry_p cur = branch->children[num];

        if(cur->parent == branch)
        {
            branch->children[num] = h_dynopt(cur);
            branch->children[num]->parent = branch;
        }

        opts += branch->children[num]->type == OPTION ? 1 : 0;
    }

    if(!opts || opts == num)
    {
        return opts != 0;
    }

    // Statements first, options last. Keep the order within each group.
    entry_p *tmp = DBG_ALLOC(calloc(num, sizeof(entry_p)));

    if(!tmp)
    {
        (void) PANIC(NULL);
        return true;
    }

    size_t ndx = 0;

    for(size_t i = 0; i < num; i++)
    {
        if(branch->children[i]->type != OPTION)
        {
            tmp[ndx++] = branch->children[i];
        }
    }

    for(size_t i = 0; i < num; i++)
    {
        if(branch->children[i]->type == OPTION)
        {
            tmp[ndx++] = branch->children[i];
        }
    }

    memcpy(branch->children, tmp, num * sizeof(entry_p));
    free(tmp);
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_dynopt
// Description: Turn an (if) statement among the options of a command into a
//              conditional option if a branch picks options, e.g. (if c
//              ((set x 1) (default 1))).
// Input:       entry_p entry:  Any entry.
// Return:      entry_p:        A conditional option, or the entry as it was.
//------------------------------------------------------------------------------
static entry_p h_dynopt(entry_p entry)
{
    if(entry->type != NATIVE || !entry->children || entry->call != n_if)
    {
        return entry;
    }

    bool opts = false;

    // The first child is the condition, the rest are branches.
    for(size_t i = 1; exists(entry->children[0]) &&
                      exists(entry->children[i]); i++)
    {
        entry_p cur = entry->children[i];

        if(cur->parent != entry)
        {
            continue;
        }

        if(cur->type != CONTXT)
        {
            entry->children[i] = h_dynopt(cur);
            entry->children[i]->parent = entry;
        }

        opts = h_option_branch(entry->children[i]) || opts;
    }

    if(!opts)
    {
        return entry;
    }

    // Move the children to a conditional option.
    entry_p chl = new_contxt();
    entry_p dyn = chl ? new_option(DBG_ALLOC(strdup("ifopt")), OPT_IFOPT, chl) :
                  NULL;

    if(!dyn)
    {
        (void) PANIC(NULL);
        return entry;
    }

    for(size_t i = 0; exists(entry->children[i]); i++)
    {
        push(dyn, entry->children[i]);
    }

    entry->children[0] = end();
    del(entry);
    return dyn;
}

//------------------------------------------------------------------------------
// Name:        lift
// Description: Move statements found among the options of a command out of it,
//              to run before it, e.g. (copyfiles (source "") (set d (askdir))
//              (dest d)). The Commodore Installer runs them in order and drops
//              their values. Conditional statements that pick options become
//              conditional options instead.
// Input:       entry_p cmd:    The command.
//              size_t skip:    Number of arguments that aren't options.
// Return:      entry_p:        The command, or a CONTXT holding the statements
//                              followed by the command.
//------------------------------------------------------------------------------
entry_p lift(entry_p cmd, size_t skip)
{
    if(!cmd || !cmd->children)
    {
        return cmd;
    }

    entry_p block = NULL;

    for(size_t i = skip; exists(cmd->children[i]);)
    {
        entry_p cur = cmd->children[i];

        // Only options and what we don't own stay.
        if(cur->type == OPTION || cur->parent != cmd)
        {
            i++;
            continue;
        }

        entry_p dyn = h_dynopt(cur);

        if(dyn->type == OPTION)
        {
            cmd->children[i++] = dyn;
            dyn->parent = cmd;
            continue;
        }

        // Detach and close the gap.
        for(size_t j = i; exists(cmd->children[j]); j++)
        {
            cmd->children[j] = exists(cmd->children[j + 1]) ?
                               cmd->children[j + 1] : NULL;
        }

        if(!block)
        {
            block = new_contxt();

            if(!block)
            {
                (void) PANIC(NULL);
                del(cur);
                continue;
            }
        }

        push(block, cur);
    }

    return block ? push(block, cmd) : cmd;
}

//------------------------------------------------------------------------------
// Name:        end
// Description: Get entry_p sentinel.
// Input:       -
// Return:      entry_p:    An entry_p which can be used as sentinel.
//------------------------------------------------------------------------------
entry_p end(void)
{
    // Zero / empty string.
    static entry_t entry = { .type = DANGLE, .id = 0, .name = "" };

    return &entry;
}
