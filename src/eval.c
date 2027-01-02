//------------------------------------------------------------------------------
// eval.c:
//
// Functions for evaluation of entry_t objects.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "args.h"
#include "error.h"
#include "eval.h"
#include "exit.h"
#include "media.h"
#include "resource.h"
#include "ui.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//------------------------------------------------------------------------------
// Name:        backed
// Description: Tell h_call() that Back on the confirm page of a command ran the
//              body of its (back) instead of the command: the command then
//              gives the value of that body, as in the CBM installer 44.10
//              (issue #359). The command's own return value, a NUMBER or a
//              STRING, keeps that value as its mark in 'resolved', which a
//              value has no other use for; h_call() takes it back.
// Input:       entry_p cmd:    The command.
//              entry_p val:    The value of its (back) body, borrowed.
// Return:      -
//------------------------------------------------------------------------------
void backed(entry_p cmd, entry_p val)
{
    // Only a return value of the command's own, never the shared one of end(),
    // whose parent new_native() sets too.
    if(cmd && cmd->resolved && cmd->resolved != end() &&
       cmd->resolved->parent == cmd)
    {
        cmd->resolved->resolved = val;
    }
}

//------------------------------------------------------------------------------
// Name:        h_call
// Description: Call a function. A command's conditional options are resolved
//              anew in each call, refer to opt_new_call().
// Input:       entry_p entry:  NATIVE or CUSREF.
// Return:      entry_p:        The result of the call, or the value of the
//                              (back) body that ran instead, refer to backed().
//------------------------------------------------------------------------------
static entry_p h_call(entry_p entry)
{
    // Only a command can be marked by backed().
    if(entry->type != NATIVE)
    {
        return entry->call(entry);
    }

    opt_new_call(entry);
    entry_p ret = entry->call(entry), own = entry->resolved;

    // Back on its confirm page: the value of the (back) body, the mark that
    // backed() left on the command's own return value. Take it back: the
    // value is borrowed.
    if(own && own->resolved)
    {
        ret = own->resolved;
        own->resolved = NULL;
    }

    return ret;
}

//------------------------------------------------------------------------------
// Name:        swap
// Description: Move symbols to the front to accelerate lookups: the symbol
//              found goes first in the global symbol table and the ones before
//              it move down one, so that the variables a loop uses stay near
//              the front. Swapping the two sent the symbol at the front back
//              to where the found one was, among the @ variables: a loop of
//              four variables walked about 45 symbols per lookup.
// Input:       entry_p *dst:  The front of the table, where 'src' is going.
//              entry_p *src:  The symbol found, at or after 'dst'.
// Return:      entry_p:       The entry referred to by 'src'.
//------------------------------------------------------------------------------
static entry_p swap(entry_p *dst, entry_p *src)
{
    // Every symbol in the global table can be moved; their order there means
    // nothing. Before, only the ones owned by the root were moved, and (set)
    // makes itself the owner of its variable, so a variable set by the script
    // was never moved and every lookup of it compared it with all the @
    // variables first. The order of a procedure's arguments is that of the
    // symbols of its CUSTOM, not of this table.
    if(dst != src)
    {
        // Move to front: the ones before it move down one, so that the
        // variables a loop uses stay together at the front.
        entry_p tmp = *src;
        memmove(dst + 1, dst, (size_t) (src - dst) * sizeof(entry_p));
        *dst = tmp;
        return tmp;
    }

    // No swap.
    return *src;
}

//------------------------------------------------------------------------------
// Name:        frame
// Description: Find the frame of a procedure: the local variables (@@name) of
//              its running call, a CONTXT after the parameters, see
//              new_custom() in alloc.c. Each call has its own, see n_gosub()
//              in procedure.c.
// Input:       entry_p fn:     The procedure, a CUSTOM.
// Return:      entry_p *:      The place of the frame in the symbols of the
//                              procedure, or NULL if it has none.
//------------------------------------------------------------------------------
entry_p *frame(entry_p fn)
{
    for(entry_p *sym = fn->symbols; sym && exists(*sym); sym++)
    {
        if((*sym)->type == CONTXT)
        {
            return sym;
        }
    }

    return NULL;
}

//------------------------------------------------------------------------------
// Name:        find_lazy
// Description: Find the lazy parameter (^name) that a symbolic reference, or
//              the symbol of a (set), names. Unlike other variables, lazy
//              parameters are local: they belong to a call of the procedure,
//              found by the tree, the innermost procedure first.
// Input:       entry_p entry:  An LSYMREF, or the LSYMBOL of a (set ^x ...).
// Return:      entry_p:        The parameter, an LSYMBOL, or NULL if there's
//                              none of that name around 'entry'.
//------------------------------------------------------------------------------
entry_p find_lazy(entry_p entry)
{
    for(entry_p fn = custom(entry); fn; fn = custom(fn->parent))
    {
        for(entry_p *par = fn->symbols; par && exists(*par); par++)
        {
            if((*par)->type == LSYMBOL &&
               !strcasecmp((*par)->name, entry->name))
            {
                return *par;
            }
        }
    }

    return NULL;
}

//------------------------------------------------------------------------------
// Name:        h_lazy_swap
// Description: Swap the values of the lazy parameters of the procedure that an
//              argument was written in, and its frame, see frame(), with those
//              it had when the argument was passed, see lazy().
// Input:       entry_p fn:     The procedure, a CUSTOM, or NULL.
//              entry_p thk:    The binding, a LAZY, or a lazy variable, which
//                              has no values.
// Return:      -
//------------------------------------------------------------------------------
static void h_lazy_swap(entry_p fn, entry_p thk)
{
    if(!fn || !fn->symbols || !thk->symbols)
    {
        return;
    }

    for(size_t i = 0; exists(fn->symbols[i]); i++)
    {
        if(fn->symbols[i]->type == LSYMBOL)
        {
            entry_p val = fn->symbols[i]->resolved;
            fn->symbols[i]->resolved = thk->symbols[i];
            thk->symbols[i] = val;
        }
        else if(fn->symbols[i]->type == CONTXT && thk->symbols[i])
        {
            entry_p frm = fn->symbols[i];
            fn->symbols[i] = thk->symbols[i];
            thk->symbols[i] = frm;
        }
    }
}

//------------------------------------------------------------------------------
// Name:        own_value
// Description: Give a reference its own copy of a value that belongs to code
//              which may run again before the value is used: the last
//              statement of a procedure, see n_gosub() in procedure.c, or the
//              expression of a lazy parameter or variable, see lazy(). Two
//              references in one command, such as (tackon (Q) (Q)), would
//              share it, and the first could be freed. Like 44.10, each keeps
//              its own value (issue #459).
// Input:       entry_p ref:    The reference, a CUSREF or an LSYMREF.
//              entry_p val:    The value.
// Return:      entry_p:        The copy, or 'val' if it isn't a number or a
//                              string, or out of memory.
//------------------------------------------------------------------------------
entry_p own_value(entry_p ref, entry_p val)
{
    if(!val || (val->type != NUMBER && val->type != STRING))
    {
        return val;
    }

    entry_p cpy = val->type == NUMBER ? new_number(val->id) :
                  new_string(DBG_ALLOC(strdup(val->name ? val->name : "")));

    // Exit on OOM.
    LG_ASSERT(cpy, val);

    // Replace the value of the last reference.
    if(ref->resolved && ref->resolved->parent == ref)
    {
        del(ref->resolved);
    }

    cpy->parent = ref;
    ref->resolved = cpy;
    return cpy;
}

//------------------------------------------------------------------------------
// Name:        lazy
// Description: Resolve a lazy parameter, see n_gosub() in procedure.c, or a
//              lazy variable, see n_set() in symbol.c. In a call, a lazy
//              parameter refers to its binding, a LAZY: the argument, and the
//              values that the lazy parameters of the procedure it was written
//              in had when it was passed, if any, and its frame, see frame(),
//              also when the procedure has been called again since, by
//              recursion. A lazy variable refers to its expression and keeps
//              no values: its names are looked up when it runs.
// Input:       entry_p sym:    The parameter or variable, an LSYMBOL.
// Return:      entry_p:        The resolved value.
//------------------------------------------------------------------------------
entry_p lazy(entry_p sym)
{
    // A lazy parameter outside of a call, or whose argument was left out.
    if(sym->resolved == end())
    {
        return end();
    }

    entry_p thk = sym->resolved->type == LAZY ? sym->resolved : sym;
    entry_p arg = thk->resolved;

    // An argument or expression that refers to itself. Stop instead of running
    // out of stack, naming the line of the command it was written in.
    if(thk->id)
    {
        entry_p cmd = arg;

        while(cmd && cmd->type != NATIVE && cmd->type != CUSREF)
        {
            cmd = cmd->parent;
        }

        ERR_C(cmd, ERR_MAX_DEPTH, sym->name);
        return end();
    }

    entry_p fn = custom(arg);
    h_lazy_swap(fn, thk);
    thk->id = 1;
    entry_p res = resolve(arg);
    thk->id = 0;
    h_lazy_swap(fn, thk);
    return res;
}

//------------------------------------------------------------------------------
// Name:        lazy_var
// Description: For a (set) of a lazy parameter, see n_gosub(): find the
//              variable that the caller passed, as the caller names it, also
//              when that is a lazy parameter of the caller, passed on.
// Input:       entry_p ref:        The symbol of the (set), an LSYMBOL, or
//                                  an argument, an LSYMREF.
//              const char **var:   The name of the variable, or NULL if the
//                                  argument isn't a variable.
//              entry_p *frm:       The frame of the caller's call if the
//                                  variable is local (@@name), see frame(),
//                                  NULL if it's global.
// Return:      bool:               'true' if 'ref' names a lazy parameter,
//                                  'false' otherwise.
//------------------------------------------------------------------------------
bool lazy_var(entry_p ref, const char **var, entry_p *frm)
{
    entry_p par = find_lazy(ref);

    if(!par)
    {
        return false;
    }

    entry_p thk = par->resolved;
    *var = NULL;
    *frm = NULL;

    // No argument, or one that isn't a variable, or one that refers to itself.
    if(!thk || thk->type != LAZY || thk->id ||
       (thk->resolved->type != ESYMREF && thk->resolved->type != LSYMREF))
    {
        return true;
    }

    // A variable of the caller, or a lazy parameter of the caller with the
    // value it had when it was passed, see lazy().
    entry_p arg = thk->resolved, fn = custom(arg);
    h_lazy_swap(fn, thk);
    thk->id = 1;

    if(arg->type != LSYMREF || !lazy_var(arg, var, frm))
    {
        entry_p *loc = arg->call && fn ? frame(fn) : NULL;
        *var = arg->name;
        *frm = loc ? *loc : NULL;
    }

    thk->id = 0;
    h_lazy_swap(fn, thk);
    return true;
}

//------------------------------------------------------------------------------
// Name:        find_symbol
// Description: Find the referent of a symbolic reference.
// Input:       entry_p entry:  A symbolic reference, ESYMREF.
// Return:      entry_p:        A symbol, ESYMBOL, matching the symbolic
//                              reference. NULL if no match is found.
//------------------------------------------------------------------------------
entry_p find_symbol(entry_p entry)
{
    // All symbols are global, but for the lazy parameters, see h_lsymref(),
    // and the local variables, see find_local().
    entry_p contxt = global(entry);

    // No panic if symbols don't exist.
    S_SANE(0);

    // Iterate over all symbols in the global context.
    for(entry_p *tmp = contxt->symbols; exists(*tmp); tmp++)
    {
        // Entry might be a CUSTOM. Ignore everything but SYMBOLS.
        if(((*tmp)->type == ESYMBOL || (*tmp)->type == LSYMBOL) &&
           !strcasecmp((*tmp)->name, entry->name))
        {
            // Swap symbol order to speed up future lookups before returning.
            return swap(contxt->symbols, tmp);
        }
    }

    // Fail if in strict mode. Never recur, we might be out of memory.
    if(strcasecmp(entry->name, "@strict") && get_num(contxt, "@strict"))
    {
        ERR_C(entry, ERR_UNDEF_VAR, entry->name);
    }

    // Dangle: Zero / empty string.
    return end();
}

//------------------------------------------------------------------------------
// Name:        find_local
// Description: Find the local variable (@@name) that a reference names: in the
//              frame of the running call of the innermost procedure around it,
//              see frame(). Outside of a procedure, a local name is a global
//              variable, see find_symbol().
// Input:       entry_p entry:  An ESYMREF or LSYMREF marked local, see
//                              h_local() in parser.y.
// Return:      entry_p:        An ESYMBOL or LSYMBOL if found, end() otherwise.
//------------------------------------------------------------------------------
entry_p find_local(entry_p entry)
{
    entry_p fn = custom(entry), *frm = fn ? frame(fn) : NULL;

    if(!frm)
    {
        return find_symbol(entry);
    }

    for(entry_p *tmp = (*frm)->symbols; exists(*tmp); tmp++)
    {
        if(!strcasecmp((*tmp)->name, entry->name))
        {
            return *tmp;
        }
    }

    // Fail if in strict mode, see find_symbol().
    if(get_num(entry, "@strict"))
    {
        ERR_C(entry, ERR_UNDEF_VAR, entry->name);
    }

    return end();
}

//------------------------------------------------------------------------------
// Name:        h_symref
// Description: Find the referent of a reference by its mark: a local variable
//              (@@name), see find_local(), or a global one, see find_symbol().
// Input:       entry_p entry:  An ESYMREF or LSYMREF.
// Return:      entry_p:        An ESYMBOL or LSYMBOL if found, end() otherwise.
//------------------------------------------------------------------------------
static entry_p h_symref(entry_p entry)
{
    return entry->call ? entry->call(entry) : find_symbol(entry);
}

//------------------------------------------------------------------------------
// Name:        h_lsymref
// Description: Find the referent of a reference to a lazy name (^name): a lazy
//              parameter of a procedure around the reference, the innermost
//              first, see find_lazy(), or else a lazy variable, see h_symref().
// Input:       entry_p entry:  An LSYMREF.
// Return:      entry_p:        An LSYMBOL or ESYMBOL if found, end() otherwise.
//------------------------------------------------------------------------------
static entry_p h_lsymref(entry_p entry)
{
    entry_p par = find_lazy(entry);
    return par ? par : h_symref(entry);
}

//------------------------------------------------------------------------------
// Name:        h_resolve_option
// Description: Resolve all option types.
// Input:       entry_p option:  An OPTION.
// Return:      entry_p:         Pointer to an entry_t primitive.
//------------------------------------------------------------------------------
static entry_p h_resolve_option(entry_p option)
{
    // Dynamic options are native function calls.
    if(option->id == OPT_IFOPT || option->id == OPT_SELOPT)
    {
        return option->call(option);
    }

    // Back options are treated like contexts.
    if(option->id == OPT_BACK)
    {
        return invoke(option);
    }

    // Special handling of (delopts).
    if(option->id == OPT_DELOPTS)
    {
        // Initialize cache to delete options.
        opt(option ,OPT_INIT);
    }

    // A normal option.
    return option;
}

//------------------------------------------------------------------------------
// Name:        resolve
// Description: Derive primitive from a complex type, something that can be
//              directly evaluated as a string or numerical value.
// Input:       entry_p entry:  An entry_t pointer to an object of any type.
// Return:      entry_p:        Pointer to an entry_t primitive.
//------------------------------------------------------------------------------
entry_p resolve(entry_p entry)
{
    // Validate input.
    LG_ASSERT(entry, end());

    switch(entry->type)
    {
        // Symbols are resolved from birth.
        case ESYMBOL:
            return entry->resolved;

        // Lazy parameters and variables are resolved at each reference.
        case LSYMBOL:
            return lazy(entry);

        // References are resolved by resolving the symbol it refers to.
        case ESYMREF:
            return resolve(h_symref(entry));

        case LSYMREF:
            return own_value(entry, resolve(h_lsymref(entry)));

        // A context is resolved by executing all functions in it.
        case CONTXT:
            return invoke(entry);

        // Functions are resolved by executing them.
        case CUSREF:
        case NATIVE:
            return h_call(entry);

        // Special options.
        case OPTION:
            return h_resolve_option(entry);

        // We already have a primitive.
        case NUMBER:
        case STRING:
        case DANGLE:
            return entry;

        case CUSTOM:
            return end();

        // A binding is reached only through its parameter, see lazy().
        case LAZY:
            break;
    }

    // We should never end up here.
    PANIC(entry);
    return entry;
}

//------------------------------------------------------------------------------
// Name:        opt_to_int
// Description: Convert option to numerical value. This will translate string
//              representations of user levels to the corresponding numerical
//              value.
// Input:       entry_p entry:  An entry_t pointer to an OPTION object.
// Return:      int32_t:        An integer representation of the input.
//------------------------------------------------------------------------------
static int32_t opt_to_int(entry_p entry)
{
    // Resolve once.
    const char *option = str(entry);

    // Is this an ordinary option?
    if(entry->id != OPT_CONFIRM)
    {
        // No translation needed.
        return atoi(option);
    }

    // Translate (confirm) to userlevel.
    return str_to_userlevel(option, atoi(option));
}

//------------------------------------------------------------------------------
// Name:        h_hex_digit
// Description: h_str_to_num helper. The value of a hex digit, 0-9, A-F, a-f.
// Input:       char c:     The character.
// Return:      int32_t:    Its value, or -1 if it isn't a hex digit.
//------------------------------------------------------------------------------
static int32_t h_hex_digit(char c)
{
    if(c >= '0' && c <= '9')
    {
        return c - '0';
    }

    if(c >= 'A' && c <= 'F')
    {
        return c - 'A' + 10;
    }

    if(c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }

    return -1;
}

//------------------------------------------------------------------------------
// Name:        h_str_to_num
// Description: num() helper. Read a string as a number the way Installer 44.10
//              does (0x7d36): a leading '$' is hex (0x1df4c: an optional '-'
//              or '+', then hex digits), a leading '%' binary (0x1df2c: binary
//              digits), anything else decimal (strtol, base 10: white space
//              and a sign first). Each stops at the first character it can't
//              read, the hex and binary ones wrap at 32 bits. (+ "$10" 1) is
//              17, as $10 in the script is (#153).
// Input:       const char *txt:    The string.
// Return:      int32_t:            The number.
//------------------------------------------------------------------------------
static int32_t h_str_to_num(const char *txt)
{
    uint32_t res = 0;

    if(*txt == '$')
    {
        const char *pos = txt + 1;
        bool neg = *pos == '-';

        if(*pos == '-' || *pos == '+')
        {
            pos++;
        }

        for(int32_t dig = h_hex_digit(*pos); dig >= 0; dig = h_hex_digit(*++pos))
        {
            res = (res << 4) + (uint32_t) dig;
        }

        return (int32_t) (neg ? 0U - res : res);
    }

    if(*txt == '%')
    {
        for(const char *pos = txt + 1; *pos == '0' || *pos == '1'; pos++)
        {
            res = (res << 1) | (uint32_t) (*pos - '0');
        }

        return (int32_t) res;
    }

    return atoi(txt);
}

//------------------------------------------------------------------------------
// Name:        num
// Description: Get integer representation of an entry. This implies resolving
//              it, and, if necessary, converting it.
// Input:       entry_p entry:  An entry_t pointer to an object of any type.
// Return:      int32_t:        An integer representation of the input.
//------------------------------------------------------------------------------
int32_t num(entry_p entry)
{
    // Validate input.
    LG_ASSERT(entry, 0);

    switch(entry->type)
    {
        // Translate options.
        case OPTION:
            return opt_to_int(entry);

        // These are numeric values:
        case DANGLE:
        case NUMBER:
            return entry->id;

        // Recur.
        case ESYMBOL:
            return num(entry->resolved);

        // Recur.
        case LSYMBOL:
            return num(lazy(entry));

        // Recur.
        case ESYMREF:
            return num(h_symref(entry));

        case LSYMREF:
            return num(resolve(entry));

        // Recur.
        case CUSREF:
        case NATIVE:
            return num(h_call(entry));

        // Attempt to convert string.
        case STRING:
            return entry->name ? h_str_to_num(entry->name) : 0;

        // Recur.
        case CONTXT:
            return num(resolve(entry));

        // Procedure line number.
        case CUSTOM:
            return entry->id;

        // A binding is reached only through its parameter, see lazy().
        case LAZY:
            break;
    }

    PANIC(entry);
    return 0;
}

//------------------------------------------------------------------------------
// Name:        tru
// Description: Get truth value of an entry. This implies resolving it, and, if
//              necessary, converting it. Non empty strings and non zero
//              numerical values are considered true, everything else false.
// Input:       entry_p entry:  An entry_t pointer to an object of any type.
// Return:      bool:           The truth value of the input.
//------------------------------------------------------------------------------
bool tru(entry_p entry)
{
    // Validate input.
    LG_ASSERT(entry, false);

    // Attempt to resolve it.
    entry_p val = resolve(entry);

    // Only numerals and strings can be true.
    return (((val->type == STRING && *(val->name)) ||
             (val->type == NUMBER && val->id)) && NOT_ERR);
}

//------------------------------------------------------------------------------
// Name:        h_str_opt
// Description: Convert OPTION to string.
// Input:       entry_p entry:  An entry_t pointer to a OPTION.
// Return:      char *:         String representation of the input.
//------------------------------------------------------------------------------
static char *h_str_opt(entry_p entry)
{
    switch(entry->id)
    {
        case OPT_APPEND:
        case OPT_CONFIRM:
        case OPT_DEFAULT:
        case OPT_DEST:
        case OPT_DISK:
        case OPT_INCLUDE:
        case OPT_NEWNAME:
        case OPT_PATTERN:
        case OPT_SETDEFAULTTOOL:
        case OPT_SETSTACK:
        case OPT_SOURCE:
        case OPT_OVERRIDE:
        case OPT_GETDEFAULTTOOL:
        case OPT_GETSTACK:
        case OPT_GETTOOLTYPE:
            return str(entry->children ? entry->children[0] : NULL);

       case OPT_HELP:
       case OPT_PROMPT:
           // Concatenate children of (help) and (prompt).
           free(entry->name);
           entry->name = get_chlstr(entry, false);

           if(!entry->name && PANIC(entry))
           {
               break;
           }

           // Return concatenated value.
           return entry->name;

       default:
           // Fall through for all other option types.
           break;
    }

    // Always return a valid string.
    return "";
}

//------------------------------------------------------------------------------
// Name:        h_str_num
// Description: Convert NUMBER to string.
// Input:       entry_p entry:  An entry_t pointer to a NUMBER.
// Return:      char *:         String representation of the input.
//------------------------------------------------------------------------------
static char *h_str_num(entry_p entry)
{
    // We already have a string if we've done this number before.
    if(!entry->name)
    {
        // Numbers can be LG_NUMLEN characters long.
        entry->name = DBG_ALLOC(malloc(LG_NUMLEN));
    }

    // Exit on OOM.
    LG_ASSERT(entry->name, "");

    // Create formatted string and return.
    snprintf(entry->name, LG_NUMLEN, "%d", (int) entry->id);
    return entry->name;
}

//------------------------------------------------------------------------------
// Name:        str
// Description: Get string representation of an entry. This implies resolving
//              it, and, if necessary, converting it.
// Input:       entry_p entry:  An entry_t pointer to an object of any type.
// Return:      char *:         String representation of the input.
//------------------------------------------------------------------------------
char *str(entry_p entry)
{
    // Validate input.
    LG_ASSERT(entry, "");

    switch(entry->type)
    {
        // Strings, dangles and function names can be returned directly.
        case DANGLE:
        case CUSTOM:
        case STRING:
            if(entry->name)
            {
                return entry->name;
            }
            break;

        // Options need special treatment.
        case OPTION:
            return h_str_opt(entry);

        // Recur.
        case ESYMBOL:
            return str(entry->resolved);

        // Recur.
        case LSYMBOL:
            return str(lazy(entry));

        // Recur.
        case ESYMREF:
            return str(h_symref(entry));

        case LSYMREF:
            return str(resolve(entry));

        // Recur.
        case CUSREF:
        case NATIVE:
            return str(h_call(entry));

        // Convert number to string.
        case NUMBER:
            return h_str_num(entry);

        // Recur.
        case CONTXT:
            return str(resolve(entry));

        // A binding is reached only through its parameter, see lazy().
        case LAZY:
            break;
    }

    PANIC(entry);
    return "";
}

//------------------------------------------------------------------------------
// Name:        retraced
// Description: Leave what is being executed up to a list whose statements a
//              (retrace) has run to the end: HALT stops each list on the way,
//              until invoke() gets back to that one, which is then done and
//              gives the value of the last statement that ran. The list keeps
//              that value as its mark in 'resolved', which a list (a CONTXT or
//              a procedure) has no other use for; invoke() takes it back.
// Input:       entry_p list:   The list, a CONTXT or a procedure.
//              entry_p val:    The value of the last statement, borrowed.
// Return:      -
//------------------------------------------------------------------------------
void retraced(entry_p list, entry_p val)
{
    list->resolved = val;
    HALT;
}

//------------------------------------------------------------------------------
// Name:        invoke
// Description: Evaluate all children of an entry. In most cases this implies
//              executing all executable children and return the return value of
//              the last executed function. If any of the functions fail, the
//              execution will be aborted.
// Input:       entry_p entry:  An entry_t pointer to a parent object.
// Return:      entry_p:        The last resolved value.
//------------------------------------------------------------------------------
entry_p invoke(entry_p entry)
{
    // Validate input.
    LG_ASSERT(entry, end());

    // Expect nothing.
    entry_p ret = end();
    entry_p *cur = entry->children;

    // Only a list can be marked by a (retrace), refer to retraced(). Other
    // entries, an option or a function, keep their own value in 'resolved'.
    bool list = entry->type == CONTXT || entry->type == CUSTOM;

    // Empty procedures are allowed, there might be no children at all.
    if(cur)
    {
        // Reesolve children and save the last return value.
        while(exists(*cur) && NOT_ERR)
        {
            // No HALT is pending, so a (retrace)'s mark on this list is from a
            // HALT that something cleared before it got back: drop it, or a
            // later HALT in the list, the user's abort, would be taken for it,
            // refer to retraced().
            if(list)
            {
                entry->resolved = NULL;
            }

            ret = resolve(*cur);
            cur++;
        }
    }

    // Take the mark back, whatever stopped the list: the value is borrowed,
    // and del() would free it with the list if it is one of its statements.
    entry_p val = NULL;

    if(list)
    {
        val = entry->resolved;
        entry->resolved = NULL;
    }

    // Back at the list a (retrace) ran to its end? It's done, go on after it.
    // Its HALT is a HALT, never the ERR_EXIT of an (exit), refer to QUIT.
    if(val && DID_HALT && NOT_EXIT)
    {
        ret = val;
        RESET;
    }

    // Return the last value.
    return ret;
}

//------------------------------------------------------------------------------
// Name:        h_err_rc
// Description: The outcome of an error that stopped the script: a FAIL if it
//              was out of memory or an internal error, else an ERROR, and why,
//              refer to run().
// Input:       entry_p contxt: The start symbol, refer to run().
//              outcome_t *out: The outcome.
// Return:      -
//------------------------------------------------------------------------------
static void h_err_rc(entry_p contxt, outcome_t *out)
{
    err_t err = error(NULL, 0, ERR_NONE, __func__);

    if(err == ERR_PANIC)
    {
        out->rc = 20;
        out->ioerr = ERROR_NO_FREE_STORE;
        return;
    }

    // A DOS error has put its code in @ioerr, refer to error().
    out->rc = 10;
    out->ioerr = error_code(err) == 4 ? get_num(contxt, "@ioerr") : 0;
}

//------------------------------------------------------------------------------
// Name:        run
// Description: Run script. Setup and teardown of everything, GUI included.
//              With the SYNTAX switch set, the script is not executed. We
//              only get here if it parsed, so there is nothing left to do.
//              The outcome, for main(), is an AmigaDOS return code: 0 (OK) if
//              the script ran to its end or ended itself, with (exit) or with
//              a (retrace) that has nowhere to go back to (refer to QUIT), 5
//              (WARN) if the user aborted it, 10 (ERROR) if an error or an
//              (abort) stopped it and 20 (FAIL) if it ran out of memory, had
//              an internal error or couldn't start the GUI, so that nothing
//              was run. A user's abort is a warning, as "Aborted by user" in
//              the Amiga User Interface Style Guide, and a missing resource a
//              failure, as "Couldn't open the clipboard" there. The CBM
//              Installer returns 0 in all cases (issue #12). With it goes the
//              AmigaDOS error code that tells why, for IoErr() and the Shell's
//              Why: ERROR_BREAK after the user's abort, ERROR_NO_FREE_STORE
//              when out of memory, the DOS error that stopped the script, else
//              0.
// Input:       entry_p entry:  The start symbol, refer to the parser.
//              outcome_t *out: The outcome, refer to main().
// Return:      -
//------------------------------------------------------------------------------
void run(entry_p entry, outcome_t *out)
{
    // Syntax check only. Nothing is executed and the GUI is never opened.
    if(arg_get(ARG_SYNTAX))
    {
        del(entry);
        return;
    }

    // Is there an 'effect' statement in there?
    entry_p status = native_exists(entry, n_effect);

    // i18n setup.
    locale_init();

    // Initialize GUI. Use a custom screen if an (effect) statement exists,
    // unless all of them are of the type none: the CBM installer then stays on
    // the Workbench screen. A later (effect) may change the screen. A picture
    // (backdrop) needs one too. The script is for the ARexx port, which reads
    // its variables.
    if(ui_init((status && (!effect_none(status) ||
               native_find(entry, n_effect, effect_none))) ||
               native_exists(entry, n_backdrop), entry))
    {
        // If an 'effect' statement exists, execute this first of all.
        if(status)
        {
            // Resolve 'effect' like a symbol.
            status = resolve(status);
        }

        // Execute the script unless 'effect' failed or halted.
        if(NOT_ERR && NOT_HALT)
        {
            status = invoke(entry);

            // Execute (onerror) on failure.
            if(DID_ERR && NOT_HALT)
            {
                // The installation failed, whatever (onerror) does.
                h_err_rc(entry, out);
                status = n_onerror(entry);
            }
        }

        // An error in (effect) is an ERROR too, and a HALT that the script
        // didn't make itself is the user's abort, a WARN, and a break, as
        // Ctrl-C in the Shell.
        if(!out->rc)
        {
            if(DID_ERR && NOT_HALT)
            {
                h_err_rc(entry, out);
            }
            else if(DID_HALT && NOT_EXIT)
            {
                out->rc = 5;
                out->ioerr = ERROR_BREAK;
            }
        }

        // Output what we have unless we're running from WB.
        if(arg_argc(-1))
        {
            puts(str(status));

            // Tests need strict output ordering.
            fflush(stdout);
        }

        // GUI teardown.
        ui_exit();
    }
    else
    {
        // Nothing was run.
        out->rc = 20;
    }

    // i18n and AST teardown.
    locale_exit();
    del(entry);
}
