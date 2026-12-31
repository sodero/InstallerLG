//------------------------------------------------------------------------------
// file.c:
//
// File operations
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "debug.h"
#include "error.h"
#include "eval.h"
#include "file.h"
#include "probe.h"
#include "resource.h"
#include "strop.h"
#include "ui.h"
#include "util.h"
#include <dirent.h>
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

#if defined(__MINGW32__)
#define mkdir(a, b) mkdir(a)
#endif

#ifdef AMIGA
#include <dos/dos.h>
#include <dos/dosasl.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/icon.h>
#include <workbench/workbench.h>
#ifdef __amigaos4__
#include <dos/obsolete.h>
#endif
#endif

//------------------------------------------------------------------------------
// What h_copy_meta() gives a copy, as h_fopen_look() found it on the source
// when it opened it (#274): one look at a copied file instead of two.
//------------------------------------------------------------------------------
typedef struct
{
    bool ok;                    // Filled in.
    int32_t prm;                // Protection bits.
    #if defined(AMIGA)
    struct DateStamp date;      // Date.
    char note[80];              // Comment, as fib_Comment.
    #endif
    bool same;                  // The copy has the bits already, see h_newprm.
} meta_t;

//------------------------------------------------------------------------------
// The protection bits a new file gets where n_copyfiles() copies to, found on
// the first file it makes there (#274). The file system decides them, the same
// each time (0, ----rwed, on FFS and RAM:), so a later new file whose source
// has those bits, the archive bit aside, has them already, and h_copy_meta()
// needn't set them: one DOS packet less a file. Only within n_copyfiles().
//------------------------------------------------------------------------------
static struct
{
    bool on;                    // In n_copyfiles().
    bool known;                 // prm is found.
    #if defined(AMIGA)
    int32_t prm;                // The bits of a new file.
    #endif
} h_newprm;

//------------------------------------------------------------------------------
// (expandpath <path>)
//     Expands a short path to its full path equivalent
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_expandpath(entry_p contxt)
{
    // One argument and options.
    C_SANE(1, contxt);

    // Short path. No need to check for ERR.
    const char *pth = str(C_ARG(1));

#if defined(AMIGA) && !defined(LG_TEST)
    // Lock whatever resource the argument corresponds to.
    BPTR lock = (BPTR) Lock(pth, ACCESS_READ);

    if(!lock)
    {
        // Empty string fallback.
        R_EST;
    }
#endif /* defined(AMIGA) && !defined(LG_TEST) */

    size_t len = buf_len();
    char *buf = buf_get(B_KEY);

    /* Unix path semantics. */
    if(opt(contxt, OPT_UNIX))
    {
        /* Absolute unix paths always begin with '/'. */
        *buf = '/';
        --len;
        ++buf;
    }

#if !defined(AMIGA) || defined(LG_TEST)
    strncpy(buf, pth, len);
#endif /* !defined(AMIGA) || defined(LG_TEST) */

#if defined(AMIGA) && !defined(LG_TEST)
    // Get full name from lock.
    if(!NameFromLock(lock, buf, len))
    {
        // Buffer overflow.
        ERR(ERR_OVERFLOW, buf_put(B_KEY));
        UnLock(lock);

        // Empty string fallback.
        R_EST;
    }

    UnLock(lock);
#endif /* defined(AMIGA) && !defined(LG_TEST) */

    /* Unix path semantics. */
    if(opt(contxt, OPT_UNIX))
    {
        /* Volumes are considered top directories. */
        char *col = strchr(buf, ':');

        if(col)
        {
            *col = *(col + 1) ? '/' : '\0';
        }
    }

    R_STR(DBG_ALLOC(strdup(buf_put(B_KEY))));
}

//------------------------------------------------------------------------------
// Name:        h_confirm
// Description: Ask user for confirmation (proceed / skip / abort).
// Input:       entry_p contxt:     The execution context.
//              const char *hlp:    Help text.
//              const char *msg:    Message format string.
//              ...:                Format string varargs.
// Return:      bool:               If confirmed 'true' else 'false'. Both
//                                  skip and abort will return 'false'.
//------------------------------------------------------------------------------
bool h_confirm(entry_p contxt, const char *hlp, const char *msg, ...)
{
    // Validate input.
    LG_ASSERT(contxt, false);

    va_list ap;

    // Format message string.
    va_start(ap, msg);
    vsnprintf(buf_get(B_KEY), buf_len(), msg, ap);
    va_end(ap);

    // Get confirmation. The page shows Back only after a (trace), refer to
    // opt().
    entry_p back = opt(contxt, OPT_BACK);
    inp_t grc = ui_confirm(buf_put(B_KEY), hlp, back != false);

    // Back runs the body of (back) instead of the command, as in the CBM
    // installer 44.10: the command is skipped and gives the value of the
    // body, refer to backed().
    if(back && grc == G_ABORT)
    {
        backed(contxt, resolve(back));
        return false;
    }

    // Abort halts, and nothing is done. HALT returns ERR_HALT, which is true,
    // so it can't be the answer.
    if(grc == G_ABORT || grc == G_EXIT)
    {
        HALT;
        return false;
    }

    // Proceed or skip.
    return grc == G_TRUE;
}

#if defined(AMIGA)
//------------------------------------------------------------------------------
// Name:        h_exists_amiga_type
// Description: h_exists amiga implementation.
// Input:       const char *name:   Path to file / dir.
// Return:      int32_t:            LG_NONE/LG_FILE/LG_DIR
//------------------------------------------------------------------------------
static int32_t h_exists_amiga_type(const char *name)
{
    struct FileInfoBlock *fib = (struct FileInfoBlock *)
           AllocDosObject(DOS_FIB, NULL);

    // Exit on OOM.
    LG_ASSERT(fib, LG_NONE);

    // Attempt to lock file or directory.
    BPTR lock = (BPTR) Lock(name, ACCESS_READ);
    int32_t type = LG_NONE;

    // Get information from lock.
    if(lock && Examine(lock, fib))
    {
        // ST_FILE (-3) ST_LINKFILE (-4)
        if(fib->fib_DirEntryType < 0)
        {
            // It's a file.
            type = LG_FILE;
        }
        // ST_ROOT (1) ST_USERDIR (2) ST_SOFTLINK (3) ST_LINKDIR (4)
        else if(fib->fib_DirEntryType > 0)
        {
            // It's a directory.
            type = LG_DIR;
        }
    }

    // Release lock to file, directory or nothing.
    UnLock(lock);

    FreeDosObject(DOS_FIB, fib);
    return type;
}
#else
//------------------------------------------------------------------------------
// Name:        h_exists_posix_type
// Description: h_exists posix implementation.
// Input:       const char *name:   Path to file / dir.
// Return:      int32_t:            LG_NONE/LG_FILE/LG_DIR
//------------------------------------------------------------------------------
static int32_t h_exists_posix_type(const char *name)
{
    struct stat fst;

    if(DBG_ZERO(stat(name, &fst)))
    {
        // No such file or directory.
        return LG_NONE;
    }

    // A file, a directory or something else.
    bool file = S_ISREG(fst.st_mode), dir = S_ISDIR(fst.st_mode);

    // Translate to Installer return values.
    return file ? LG_FILE : dir ? LG_DIR : LG_NONE;
}
#endif

//------------------------------------------------------------------------------
// Name:        h_exists
// Description: Get file / dir info. Return value according to the CBM Installer
//              documentation.
// Input:       entry_p contxt:     The execution context.
//              const char *name:   Path to file / dir.
// Return:      int32_t:            LG_NONE/LG_FILE/LG_DIR
//------------------------------------------------------------------------------
int32_t h_exists(const char *name)
{
    // NULL is a valid argument but this 'file' doesn't exist.
    if(!name)
    {
        return LG_NONE;
    }

    // Empty string = current dir.
    if(!(*name))
    {
        return LG_DIR;
    }

    #if defined(AMIGA)
    return h_exists_amiga_type(name);
    #else
    return h_exists_posix_type(name);
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_dirpart
// Description: Return a default of (askdir) and (askfile) as the CBM
//              installer's requester gives it back when the user leaves it as
//              it is. Used by both user interfaces.
// Input:       const char *path:   The default.
//              bool dir:           'true' for (askdir), 'false' for (askfile).
//              bool *vol:          Out: 'true' if the volume of the path
//                                  doesn't exist.
// Return:      const char *:       A file that exists: for (askfile) the path
//                                  itself, for (askdir) its dir. Else the
//                                  nearest existing dir of the path: the path
//                                  itself if it's a dir, else its nearest
//                                  existing parent; for (askfile), that dir
//                                  ending with '/' (unless it ends with ':'),
//                                  followed by the file part of a path that
//                                  doesn't exist. The path itself if no part
//                                  of it exists, and on other systems than
//                                  AmigaOS. Valid until the next call.
//------------------------------------------------------------------------------
const char *h_dirpart(const char *path, bool dir, bool *vol)
{
    *vol = false;

    #if defined(AMIGA) && !defined(LG_TEST)
    // The default, cut down in place.
    static char buf[1 << 10];

    // Copy path string.
    strncpy(buf, path, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    struct Process *prc = (struct Process *) FindTask(NULL);

    // Save current window ptr.
    APTR win = prc->pr_WindowPtr;

    // Disable auto request.
    prc->pr_WindowPtr = (APTR) -1L;

    // Like the CBM installer (44.10 0x1641c, 43.3 0x1444), cut a path that
    // doesn't exist down to its nearest existing parent.
    BPTR lock = (BPTR) Lock(buf, ACCESS_READ);
    bool found = lock != 0;

    while(*buf && !lock)
    {
        // Find path tail.
        char *tail = PathPart(buf);

        if(*tail == '\0')
        {
            // We've reached the end of the road, the volume, device or
            // assign doesn't exist.
            *buf = '\0';
            *vol = true;
        }
        else
        {
            // Cut of the tail and repeat.
            *tail = '\0';
            lock = (BPTR) Lock(buf, ACCESS_READ);
        }
    }

    // Is it a file that exists?
    bool file = false;

    if(found)
    {
        struct FileInfoBlock *fib = (struct FileInfoBlock *)
               AllocDosObject(DOS_FIB, NULL);

        if(fib)
        {
            // ST_FILE (-3) ST_LINKFILE (-4)
            file = Examine(lock, fib) && fib->fib_DirEntryType < 0;
            FreeDosObject(DOS_FIB, fib);
        }
    }

    // The CBM installer 44.10's (askdir) gives back the dir of a file that
    // exists ("SYS:S/Startup-Sequence" gives "SYS:S", "S:Startup-Sequence"
    // "S:"), its (askfile) the file as it is (the test machine's probes,
    // 2026-12-16).
    if(file && dir)
    {
        *(PathPart(buf)) = '\0';
    }

    // Release lock to file or directory.
    UnLock(lock);

    // Restore auto request.
    prc->pr_WindowPtr = win;

    // If no part of the path exists, it's kept as it is, like in the CBM
    // installer. Emptying it would turn a missing volume into the current
    // directory.
    if(!*buf)
    {
        return path;
    }

    // The CBM installer's (askfile) gives back a dir with a '/' at the end
    // and, if the path doesn't exist, the path's file part after it, in the
    // nearest dir that exists: "SYS:Libs" gives "SYS:Libs/",
    // "SYS:Libs/Charsets/" (missing) "SYS:Libs/", "SYS:Nosuch/file.txt"
    // "SYS:file.txt", and "SYS:Libs/nosuch.library" stays as it is. Its
    // (askdir) gives back the dir as it is (the test machine's probes with
    // 44.10, 2026-12-16).
    if(!dir && !file)
    {
        size_t len = strlen(buf);
        const char *name = found ? "" : (const char *) FilePart((STRPTR) path);
        const char *sep = buf[len - 1] == ':' ||
                          buf[len - 1] == '/' ? "" : "/";

        snprintf(buf + len, sizeof(buf) - len, "%s%s", sep, name);
    }

    return buf;
    #else
    // Elsewhere the path as it is.
    (void) dir;
    return path;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_vol_gone
// Description: Tell, without requesters, whether the device, volume or assign
//              of a path is missing. Every DOS call on a path whose volume is
//              missing puts up a 'Please insert volume' requester. The CBM
//              installer makes no more than a Lock() and a CreateDir() on the
//              destination of (copyfiles), (copylib) and (makedir) and stops
//              when they fail. After the first call, which gives the user the
//              chance to insert the volume, InstallerLG uses this to stop
//              instead of asking again and again (libjpeg8, HTMLread).
// Input:       const char *path:   The path.
// Return:      bool:               'true' if the path has a device, volume or
//                                  assign part that can't be locked.
//------------------------------------------------------------------------------
static bool h_vol_gone(const char *path)
{
    #if defined(AMIGA)
    const char *col = path ? strchr(path, ':') : NULL;

    // Relative paths and paths on the current volume (":x") have none.
    if(!col || col == path)
    {
        return false;
    }

    size_t len = (size_t) (col - path) + 1;
    char *vol = DBG_ALLOC(malloc(len + 1));

    if(!vol)
    {
        return false;
    }

    memcpy(vol, path, len);
    vol[len] = '\0';

    // No requesters while looking.
    struct Process *p = (struct Process *) FindTask(NULL);
    APTR w = p->pr_WindowPtr;
    p->pr_WindowPtr = (APTR) -1L;

    BPTR lock = (BPTR) Lock(vol, ACCESS_READ);

    p->pr_WindowPtr = w;
    free(vol);

    if(lock)
    {
        UnLock(lock);
        return false;
    }

    return true;
    #else
    (void) path;
    return false;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_fileonly
// Description: Get file part from full path.
// Input:       entry_p contxt:     The execution context.
//              const char *path:   Path to file.
// Return:      const char *:       On success, file part of path, otherwise an
//                                  empty string.
//------------------------------------------------------------------------------
static const char *h_fileonly(entry_p contxt, const char *path)
{
    // Validate input.
    LG_ASSERT(path, "");

    size_t len = strlen(path);

    // Do we have a string that doesn't look like a directory / volume?
    if(len-- && path[len] != '/' && path[len] != ':' )
    {
        // Back off until we find a delimiter or the beginning of the string.
        while(len && path[len - 1] != '/' && path[len - 1] != ':' )
        {
            len--;
        }

        // Return the new offset.
        return path + len;
    }

    // Empty string or dir / vol. Only fail if we're in 'strict' mode.
    if(get_num(contxt, "@strict"))
    {
        ERR(ERR_NOT_A_FILE, path);
    }

    // Always return a valid string.
    return "";
}

//------------------------------------------------------------------------------
// Name:        h_suffix
// Description: Append file / directory suffix.
// Input:       const char *name:     Name of file or directory.
//              const char *suffix:   Suffix to append.
// Return:      const char *:         File or directory with suffix.
//------------------------------------------------------------------------------
static char *h_suffix(const char *stem, const char *suffix)
{
    // Validate input.
    LG_ASSERT(stem && suffix, "");

    // Copy file or directory stem.
    strncpy(buf_get(B_KEY), stem, buf_len());
    size_t len = strlen(buf_get(B_KEY));

    // Chomp trailing slashes if any.
    while(len && *(buf_get(B_KEY) + len - 1) == '/')
    {
        len--;
    }

    // Don't append to devices or empty strings.
    if(!len || *(buf_get(B_KEY) + len - 1) == ':')
    {
        *buf_get(B_KEY) = '\0';
        return buf_put(B_KEY);
    }

    // If suffix is empty, return chomp:ed stem.
    if(*suffix == '\0')
    {
        *(buf_get(B_KEY) + len) = '\0';
        return buf_put(B_KEY);
    }

    // Append suffix to chomp:ed stem.
    snprintf(buf_get(B_KEY) + len, buf_len() - len, ".%s", suffix);
    return buf_put(B_KEY);
}

//------------------------------------------------------------------------------
// Name:        h_suffix_append
// Description: Append file / directory suffix and append the result to a
//              node list. If the resulting file / directory doesn't exist,
//              nothing will be appended.
// Input:       entry_p node:       List tail.
//              const char *suffix: Suffix to append.
// Return:      entry_p:            New tail.
//------------------------------------------------------------------------------
static pnode_p h_suffix_append(pnode_p node, const char *suffix)
{
    // Node should be the tail of the list.
    LG_ASSERT(node && !node->next, node);

    // Save type of the result, it might not be the same as the non suffixed
    // entry (e.g mydir -> mydir.info).
    int32_t type = h_exists(h_suffix(node->name, suffix));

    // Make sure that the source file / directory exists and that both source
    // and destination file / directories are valid as prefixes. They must be
    // non empty strings and volume names aren't allowed (e.g Work:.info).
    if(type == LG_NONE || !*h_suffix(node->copy, suffix) ||
       !*h_suffix(node->name, suffix))
    {
        return node;
    }

    // New list tail.
    pnode_p tail = node;

    // It's not necessary to check the return value.
    tail->next = DBG_ALLOC(calloc(1, sizeof(struct pnode_t)));

    // Exit on OOM.
    LG_ASSERT(tail->next, tail);

    // New list tail.
    tail = tail->next;
    tail->name = DBG_ALLOC(strdup(h_suffix(node->name, suffix)));
    tail->copy = DBG_ALLOC(strdup(h_suffix(node->copy, suffix)));
    tail->type = type;
    tail->along = true;

    return tail;
}

//------------------------------------------------------------------------------
// Name:        h_entry
// Description: Is this node a line of the (confirm) list? Like the CBM
//              installer (44.10), that lists the source's own entries, or the
//              (choices), one line each: not what is in a drawer, which goes
//              with it, nor the icon of a drawer or a .font file, which go
//              with the entry before them, nor what the scan left out.
// Input:       const struct pnode_t *node: Node of the (copyfiles) list.
// Return:      bool:                       'true' if so, 'false' otherwise.
//------------------------------------------------------------------------------
bool h_entry(const struct pnode_t *node)
{
    return node && node->top && !node->along && node->type != LG_NONE;
}

//------------------------------------------------------------------------------
// Name:        h_entry_name
// Description: The name of an entry of the (confirm) list, without the path
//              of the source, as the CBM installer shows it.
// Input:       const struct pnode_t *node: The entry (h_entry).
// Return:      const char *:               Its name.
//------------------------------------------------------------------------------
const char *h_entry_name(const struct pnode_t *node)
{
    const char *nam = node->name, *sep = nam;

    for(const char *chr = nam; *chr; chr++)
    {
        sep = (*chr == '/' || *chr == ':') ? chr + 1 : sep;
    }

    return *sep ? sep : nam;
}

//------------------------------------------------------------------------------
// Name:        h_entry_drop
// Description: Leave out an entry of the (confirm) list (h_entry) and all that
//              goes with it, up to the next entry: a drawer with all in it, its
//              icon, a .font file. Like the CBM installer, which copies each
//              entry that is kept as a whole, and nothing of the others.
// Input:       struct pnode_t *ent: The entry.
// Return:      int32_t:             The number of files left out.
//------------------------------------------------------------------------------
int32_t h_entry_drop(struct pnode_t *ent)
{
    int32_t cnt = 0;

    for(pnode_p cur = ent; cur && (cur == ent || !h_entry(cur));
        cur = cur->next)
    {
        cnt += cur->type == LG_FILE ? 1 : 0;
        cur->type = LG_NONE;
    }

    return cnt;
}

//------------------------------------------------------------------------------
// Name:        h_dir_special
// Description: Determine whether 'dir' is something we should recur into when
//              traversing directory trees.
// Input:       const char * dir:   Name of directory. name.
// Return:      bool:               If valid dir 'true', 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_dir_special(const char *dir)
{
#ifndef AMIGA
    // '.' and '..' aren't 'real' directories.
    return !strcmp(dir, ".") || !strcmp(dir, "..");
#else
    // Nothing to do.
    (void) dir;

    // '.' and '..' are 'real' on Amiga.
    return false;
#endif
}

//------------------------------------------------------------------------------
// Name:        h_dest_tackon
// Description: Join a destination directory of (copyfiles) or (copylib) and a
//              name in it. Like h_tackon, but a directory whose name ends in a
//              colon gets a '/': (dest "Work:d:") makes the directory "d:" on
//              Work:, and the CBM installer, working from a lock on it, copies
//              into it (GadToolsBox3's (dest "Sys:Prefs:")). Only the colon of
//              the device, volume or assign stands without one. (tackon) keeps
//              h_tackon's join: the CBM installer's gives "Work:d:x" too.
// Input:       entry_p contxt:     The execution context.
//              const char *dir:    The destination directory.
//              const char *name:   The name in it.
// Return:      char *:             The path, NULL on error.
//------------------------------------------------------------------------------
static char *h_dest_tackon(entry_p contxt, const char *dir, const char *name)
{
    size_t len = dir ? strlen(dir) : 0;

    // A colon at the end that isn't the first one ends a directory name.
    if(len > 1 && dir[len - 1] == ':' && strchr(dir, ':') != dir + len - 1)
    {
        char *sep = DBG_ALLOC(malloc(len + 2));

        if(!sep)
        {
            return NULL;
        }

        snprintf(sep, len + 2, "%s/", dir);
        char *ret = h_tackon(contxt, sep, name);
        free(sep);
        return ret;
    }

    return h_tackon(contxt, dir, name);
}

//------------------------------------------------------------------------------
// Name:        h_font_name
// Description: Whether a name is that of a font file, #?.font.
// Input:       const char *name:   The name.
// Return:      bool:               'true' if it ends with .font.
//------------------------------------------------------------------------------
static bool h_font_name(const char *name)
{
    size_t len = strlen(name);
    return len >= 5 && !strcasecmp(name + len - 5, ".font");
}

//------------------------------------------------------------------------------
// Name:        h_filetree
// Description: Decl. needed by h_choices(). See description further down.
//------------------------------------------------------------------------------
static pnode_p h_filetree(entry_p contxt, const char *srt, const char *src,
                          const char *dst, entry_p files, entry_p fonts,
                          entry_p choices, entry_p pattern, entry_p infos,
                          size_t dep);

//------------------------------------------------------------------------------
// Name:        h_choices
// Description: Helper for h_filetree handling (choices). Generating a complete
//              file / directory tree with source and destination tuples.
// Input:       entry_p contxt:     The execution context.
//              entry_p choices:    * List of files.
//              entry_p fonts:      * Include fonts.
//              entry_p infos:      * Include icons.
//                                  * Refer to the Installer.guide.
//              const char *src:    Source directory.
//              const char *dst:    Destination directory.
// Return:      entry_p:            A linked list of file and dir pairs.
//------------------------------------------------------------------------------
static pnode_p h_choices(entry_p contxt, entry_p choices, entry_p fonts,
                         entry_p infos, const char *src, const char *dst)
{
    // Validate input.
    LG_ASSERT(contxt && choices && choices->children && src && dst, NULL);

    // Unless the parser is broken, we will have >= one child.
    entry_p *chl = choices->children;

    // Create head node.
    pnode_p node = DBG_ALLOC(calloc(1, sizeof(struct pnode_t))), head = node;

    // Exit on OOM.
    LG_ASSERT(node, NULL);

    // We already know the type of the first element; it's a directory.
    node->name = DBG_ALLOC(strdup(src));
    node->copy = DBG_ALLOC(strdup(dst));
    node->type = LG_DIR;

    // Not necessary to check the return value.
    node->next = DBG_ALLOC(calloc(1, sizeof(struct pnode_t)));
    node = node->next;

    // Iterate over all files / dirs.
    while(node)
    {
        // Resolve current file.
        const char *f_nam = str(*chl);

        // Build source <-> dest pair.
        node->name = DBG_ALLOC(h_tackon(contxt, src, f_nam));
        node->copy = DBG_ALLOC(h_dest_tackon(contxt, dst,
                                             h_fileonly(contxt, f_nam)));
        node->type = h_exists(node->name);
        node->pos = POS_WITH;
        node->top = true;

        // Next file.
        chl++;

        // A missing file or directory stays in the list. Like the CBM
        // installer, n_copyfiles copies the ones before it and then stops
        // with an error, (optional "nofail") or not. Only a missing
        // (source) is skipped with "nofail" (see h_filetree).

        int32_t type = node->type;
        const char *name = node->name, *copy = node->copy;

        // Create .info and .font nodes if necessary. No need to check node
        // pointer. Bounce and PANIC in h_suffix_append.
        // The icon of a file is copied with it by h_copyfile().
        // Like the CBM installer, the icon of a drawer is its name as written
        // with .info appended: "Dir/" has none, Dir/.info would be in it.
        pnode_p own = node;
        size_t len = strlen(f_nam);
        node = infos && type == LG_DIR && (!len || f_nam[len - 1] != '/') ?
               h_suffix_append(node, "info") : node;
        node->pos = node != own ? POS_SELF : node->pos;
        node->top = true;
        node = fonts ? h_suffix_append(node, "font") : node;
        node->top = true;

        // Traverse (old, if info or font) directory if applicable.
        if(type == LG_DIR && !h_dir_special(f_nam))
        {
            // Get tree of subdirectory. Don't promote (choices). Choices are
            // at the top, so the drawer is too.
            node->next = h_filetree
            (
                contxt, src, name, copy, NULL, NULL, NULL, NULL, infos, 0
            );

            // Fast forward to the end of the list.
            while(node->next)
            {
                node = node->next;
            }
        }

        // If there are more files, allocate memory for the next node.
        if(exists(*chl))
        {
            // Not necessary to check the return value.
            node->next = DBG_ALLOC(calloc(1, sizeof(struct pnode_t)));
        }

        // Next element.
        node = node ? node->next : node;
    }

    // List complete.
    return head;
}

//------------------------------------------------------------------------------
// Name:        h_dclose
// Description: Safe directory close.
// Input:       DIR **dir:     Pointer to directory handle.
// Return:      -
//------------------------------------------------------------------------------
static void h_dclose(DIR **dir)
{
    // Validate input.
    LG_ASSERT(dir, LG_VOID);

    // NULL is allowed.
    if(*dir)
    {
        (void) closedir(*dir);
        *dir = NULL;
    }
}

//------------------------------------------------------------------------------
// Name:        h_filetree_exists
// Description: Helper for h_filetree_type. The type of an entry that a scan of
//              its directory listed: as h_exists(), but on the Amiga an entry
//              that can't be locked because another program holds it
//              (ERROR_OBJECT_IN_USE) is a file. The CBM installer 44.10 takes
//              the type from its directory scan, so such a file is copied,
//              and the copy fails and stops the script: "Problem with source
//              file/drawer". InstallerLG left it out without a word, as if it
//              weren't there (GeNe1_1Demo copying the root of a volume where a
//              file was open for writing).
// Input:       const char *src:    The directory entry.
// Return:      int32_t:            LG_NONE, LG_FILE or LG_DIR.
//------------------------------------------------------------------------------
static int32_t h_filetree_exists(const char *src)
{
    int32_t type = h_exists(src);

    #if defined(AMIGA) && !defined(LG_TEST)
    if(type == LG_NONE)
    {
        // Listed but not there? Held by another program, then.
        BPTR lock = (BPTR) Lock(src, ACCESS_READ);

        if(lock)
        {
            UnLock(lock);
        }
        else if(IoErr() == ERROR_OBJECT_IN_USE)
        {
            type = LG_FILE;
        }
    }
    #endif

    return type;
}

//------------------------------------------------------------------------------
// Name:        h_filetree_type
// Description: Helper for h_filetree. The type of a directory entry, or
//              LG_NONE if it doesn't match the pattern.
// Input:       entry_p pattern:    * File / dir pattern.
//              const char *src:    The directory entry.
//              int32_t known:      Its type if the directory listing gave it
//                                  (LG_FILE or LG_DIR), or LG_NONE to look.
// Return:      int32_t:            LG_NONE, LG_FILE or LG_DIR.
//------------------------------------------------------------------------------
static int32_t h_filetree_type(entry_p pattern, const char *src, int32_t known)
{
    // File or directory?
    if(!pattern)
    {
        return known != LG_NONE ? known : h_filetree_exists(src);
    }

    // Like the CBM installer, match the pattern against the name of the
    // entry, not its path (44.10 0x60c0 and 43.3 0x83aa: ParsePatternNoCase()
    // and MatchPatternNoCase() on fib_FileName). InstallerLG matched the
    // source path and the pattern against the path of the entry, so
    // wildcards in the path, e.g. a volume with a '#' in its name, made the
    // pattern match nothing.
    const char *pat = str(pattern);
    int32_t type = LG_NONE;

    #if defined(AMIGA) && !defined(LG_TEST)
    const char *nam = (const char *) FilePart((STRPTR) src);

    // The CBM implementation restricts pattern length to 64.
    // MatchPattern() can use a lot of stack if patterns are
    // long. To preserve stack, keep the static pattern size
    // but increase it to whatever buf_len() is.
    LONG w = ParsePatternNoCase((STRPTR) pat, buf_get(B_KEY), buf_len());

    // Use string comparison if we don't have any wildcards.
    if(w == 0 && strcasecmp(pat, nam) == 0)
    {
        // Get type of match.
        type = known != LG_NONE ? known : h_filetree_exists(src);
    }
    // Use pattern matching if we have any wildcards.
    else if(w > 0 && MatchPatternNoCase(buf_get(B_KEY), (STRPTR) nam))
    {
        // Get type of match.
        type = known != LG_NONE ? known : h_filetree_exists(src);
    }
    else
    {
        // Not a match.
        type = LG_NONE;
    }
    #else
    // Get rid of warning and increase test coverage.
    snprintf(buf_get(B_KEY), buf_len(), "%s", pat);
    type = known != LG_NONE ? known : h_filetree_exists(src);
    #endif

    // Unlock buffer.
    buf_put(B_KEY);

    return type;
}

//------------------------------------------------------------------------------
// Name:        h_filetree_skip
// Description: Helper for h_filetree. Whether to leave a directory entry out:
//              a file named .info, which the CBM installer copies only when
//              the entries of the source are matched against a (pattern), and,
//              with (infos), the icon of an entry that is copied. That icon
//              goes with its entry, like in the CBM installer: h_copyfile()
//              copies the icon of a file and h_filetree() adds the icon of a
//              directory after it. Otherwise it would be copied twice, the
//              second time undoing (noposition). Also like the CBM installer
//              (0x84ba), with (files) the icon of a file is left out, (infos)
//              or not, whether the file is copied or not. (files) gets here
//              with a (pattern), or with (all) when (confirm) applies, see
//              prune_opt() in util.c.
// Input:       const char *src:    The directory entry.
//              const char *nam:    Its name.
//              entry_p files:      * Files only.
//              entry_p pattern:    * File / dir pattern.
//              entry_p infos:      * Include icons.
// Return:      bool:               'true' if the entry is left out.
//------------------------------------------------------------------------------
static bool h_filetree_skip(const char *src, const char *nam, entry_p files,
                            entry_p pattern, entry_p infos)
{
    // A file named .info, the icon of no entry (Workbench 1.x kept that of
    // the drawer there). The CBM installer leaves it out of a drawer copied
    // as a whole, such as with (all) and in a drawer that a (pattern)
    // matches (44.10 0xe2a, 43.3 0x557a; VTrainer_v42), but copies it when
    // it matches the (pattern) itself (44.10 on the test machine, (infos)
    // or not; MaxonCAD v2.5). InstallerLG left it out with a (pattern) too.
    // A (pattern) is only used for the entries of the source, h_filetree()
    // doesn't pass it on to the drawers in it.
    if(!strcmp(nam, ".info"))
    {
        return !pattern;
    }

    size_t len = strlen(src);

    // Only icons, and only with (infos) or (files).
    if((!infos && !files) || len <= 5 ||
       strcasecmp(src + len - 5, ".info"))
    {
        return false;
    }

    // The entry the icon belongs to.
    char *own = DBG_ALLOC(strdup(src));

    if(!own)
    {
        // Out of memory, keep it.
        return false;
    }

    own[len - 5] = '\0';

    // Is it copied?
    int32_t type = infos ? h_filetree_type(pattern, own, LG_NONE) : LG_NONE;

    // Is it a file? With (files), neither (infos) nor the (pattern) matter.
    bool skip = type == LG_FILE || (type == LG_DIR && !files) ||
                (files && h_exists(own) == LG_FILE);
    free(own);

    return skip;
}

//------------------------------------------------------------------------------
// What h_filetree() finds of the icons in a drawer: the files of the drawer,
// and the names that its icons belong to (a file named as one with .info), so
// that h_filetree_icons() can tell each file if it has one and (infos) needn't
// look (#274). If there's no memory for it, the files are left to look.
//------------------------------------------------------------------------------
typedef struct
{
    char **name;                // Names of icons without .info.
    size_t names, maxn;
    pnode_p *file;              // The files of the drawer.
    size_t files, maxf;
    bool lost;                  // Out of memory.
} hicon_t;

//------------------------------------------------------------------------------
// Name:        h_filetree_grow
// Description: Make room for one more element in an array of hicon_t.
// Input:       void **arr:         The array.
//              size_t *max:        Its size, in elements.
//              size_t used:        The number of elements in it.
//              size_t len:         The size of an element.
// Return:      bool:               'true' if there's room, else 'false'.
//------------------------------------------------------------------------------
static bool h_filetree_grow(void **arr, size_t *max, size_t used, size_t len)
{
    if(used < *max)
    {
        return true;
    }

    size_t new = *max ? *max * 2 : 16;
    void *mem = realloc(*arr, new * len);

    if(!mem)
    {
        return false;
    }

    *arr = mem;
    *max = new;
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_filetree_icon
// Description: Note an entry of a drawer for h_filetree_icons(): a file in
//              the copy, or an icon, a file whose name ends in .info.
// Input:       hicon_t *icn:       What is found so far.
//              const char *src:    The entry.
//              int32_t known:      Its type, if the listing tells, see
//                                  h_dir_next().
//              pnode_p file:       Its node if it's a file that is copied,
//                                  or NULL.
// Return:      -
//------------------------------------------------------------------------------
static void h_filetree_icon(hicon_t *icn, const char *src, int32_t known,
                            pnode_p file)
{
    if(icn->lost)
    {
        return;
    }

    if(file)
    {
        if(!h_filetree_grow((void **) &icn->file, &icn->maxf, icn->files,
                            sizeof(pnode_p)))
        {
            icn->lost = true;
            return;
        }

        icn->file[icn->files++] = file;
        return;
    }

    size_t len = strlen(src);

    // Only files named something.info, as h_copyfile() looks for.
    if(len <= 5 || strcasecmp(src + len - 5, ".info") ||
       (known != LG_NONE ? known : h_exists(src)) != LG_FILE)
    {
        return;
    }

    char *own = DBG_ALLOC(strdup(src));

    if(!own || !h_filetree_grow((void **) &icn->name, &icn->maxn,
                                icn->names, sizeof(char *)))
    {
        free(own);
        icn->lost = true;
        return;
    }

    own[len - 5] = '\0';
    icn->name[icn->names++] = own;
}

//------------------------------------------------------------------------------
// Names compared as the file system does: on the Amiga without case.
//------------------------------------------------------------------------------
static int h_filetree_cmp(const void *a, const void *b)
{
    #if defined(AMIGA)
    return strcasecmp(*(char * const *) a, *(char * const *) b);
    #else
    return strcmp(*(char * const *) a, *(char * const *) b);
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_filetree_icons
// Description: Tell each file of a drawer that h_filetree() has read if it has
//              an icon, see pnode_t, and free what h_filetree_icon() noted.
// Input:       hicon_t *icn:       What it noted.
// Return:      -
//------------------------------------------------------------------------------
static void h_filetree_icons(hicon_t *icn)
{
    if(!icn->lost)
    {
        if(icn->names)
        {
            qsort(icn->name, icn->names, sizeof(char *), h_filetree_cmp);
        }

        for(size_t i = 0; i < icn->files; i++)
        {
            pnode_p cur = icn->file[i];

            cur->scanned = true;
            cur->icon = icn->names && bsearch(&cur->name, icn->name,
                        icn->names, sizeof(char *), h_filetree_cmp);
        }
    }

    for(size_t i = 0; i < icn->names; i++)
    {
        free(icn->name[i]);
    }

    free(icn->name);
    free(icn->file);
}

//------------------------------------------------------------------------------
// A directory read by h_filetree(). On the Amiga with Examine() and ExNext():
// each entry's FileInfoBlock gives its type, protection bits and date with its
// name, where readdir() gave only the name and each entry was looked at again,
// a Lock() and an Examine() for its type and again for its copy (#274).
// Elsewhere with opendir() and readdir().
//------------------------------------------------------------------------------
typedef struct
{
    #if defined(AMIGA) && !defined(LG_TEST)
    BPTR lock;
    struct FileInfoBlock *fib;
    #else
    DIR *dir;
    #endif
} hdir_t;

//------------------------------------------------------------------------------
// Name:        h_dir_open
// Description: Open a directory for h_dir_next().
// Input:       hdir_t *hdr:        The directory.
//              const char *src:    Its name.
// Return:      bool:               'true' if it can be read.
//------------------------------------------------------------------------------
static bool h_dir_open(hdir_t *hdr, const char *src)
{
    #if defined(AMIGA) && !defined(LG_TEST)
    hdr->fib = (struct FileInfoBlock *) AllocDosObject(DOS_FIB, NULL);
    hdr->lock = hdr->fib ? (BPTR) Lock(src, ACCESS_READ) : (BPTR) 0;

    if(hdr->lock && Examine(hdr->lock, hdr->fib))
    {
        return true;
    }

    UnLock(hdr->lock);
    hdr->lock = (BPTR) 0;

    if(hdr->fib)
    {
        FreeDosObject(DOS_FIB, hdr->fib);
        hdr->fib = NULL;
    }

    return false;
    #else
    hdr->dir = DBG_DOPEN(opendir(src));
    return hdr->dir != NULL;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_dir_next
// Description: The next entry of a directory opened by h_dir_open().
// Input:       hdir_t *hdr:        The directory.
//              int32_t *type:      LG_FILE or LG_DIR if the listing tells,
//                                  LG_NONE if the entry must be looked at: a
//                                  soft link, or anything but on the Amiga.
//              struct pnode_t *fnd: Gets the protection bits and date of a
//                                  plain file without a comment (met), see
//                                  pnode_t.
// Return:      const char *:       Its name, valid until the next call, or
//                                  NULL when there are no more.
//------------------------------------------------------------------------------
static const char *h_dir_next(hdir_t *hdr, int32_t *type, struct pnode_t *fnd)
{
    *type = LG_NONE;
    fnd->met = false;

    #if defined(AMIGA) && !defined(LG_TEST)
    if(!ExNext(hdr->lock, hdr->fib))
    {
        // No more entries, or an error: readdir() stopped there too.
        return NULL;
    }

    const struct FileInfoBlock *fib = hdr->fib;

    // Files are < 0. Directories are > 0, but a soft link says nothing of
    // what it points to: h_exists() follows it.
    *type = fib->fib_DirEntryType < 0 ? LG_FILE :
            fib->fib_DirEntryType > 0 && fib->fib_DirEntryType != ST_SOFTLINK ?
            LG_DIR : LG_NONE;

    // The bits and date of a plain file. A hard link (ST_LINKFILE) has those of
    // its entry here, while h_fopen() looks at the file it links to.
    if(fib->fib_DirEntryType == ST_FILE && !*fib->fib_Comment)
    {
        fnd->met = true;
        fnd->prm = fib->fib_Protection;
        fnd->date[0] = fib->fib_Date.ds_Days;
        fnd->date[1] = fib->fib_Date.ds_Minute;
        fnd->date[2] = fib->fib_Date.ds_Tick;
    }

    return (const char *) fib->fib_FileName;
    #else
    const struct dirent *entry = DBG_ADDR(readdir(hdr->dir));
    return entry ? entry->d_name : NULL;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_dir_close
// Description: Close a directory opened by h_dir_open().
// Input:       hdir_t *hdr:        The directory.
// Return:      -
//------------------------------------------------------------------------------
static void h_dir_close(hdir_t *hdr)
{
    #if defined(AMIGA) && !defined(LG_TEST)
    UnLock(hdr->lock);
    hdr->lock = (BPTR) 0;

    if(hdr->fib)
    {
        FreeDosObject(DOS_FIB, hdr->fib);
        hdr->fib = NULL;
    }
    #else
    h_dclose(&hdr->dir);
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_filetree
// Description: Generate a complete file / directory tree with source and
//              destination tuples. Used by n_copyfiles.
// Input:       entry_p contxt:     The execution context.
//              const char *srt:    Source root.
//              const char *src:    Source directory / file.
//              const char *dst:    Destination directory.
//              entry_p files:      * Files only.
//              entry_p fonts:      * Skip fonts.
//              entry_p choices:    * List of files.
//              entry_p pattern:    * File / dir pattern.
//              entry_p infos:      * Include icons (choices).
//                                  * Refer to the Installer.guide.
//              size_t dep:         How many drawers deep this call is, 0 at
//                                  the top. No deeper than LG_MAXDEP.
// Return:      entry_p:            A linked list of file and dir pairs.
//------------------------------------------------------------------------------
static pnode_p h_filetree(entry_p contxt, const char *srt, const char *src,
                          const char *dst, entry_p files, entry_p fonts,
                          entry_p choices, entry_p pattern, entry_p infos,
                          size_t dep)
{
    // Validate input.
    LG_ASSERT(src && dst, NULL);

    int32_t type = h_exists(src);

    // Like the CBM installer, a missing source stops the copy before anything
    // is made, also with (choices).
    if(type == LG_NONE)
    {
        if(!opt(contxt, OPT_NOFAIL))
        {
            // We shouldn't ignore this failure.
            ERR(ERR_NO_SUCH_FILE_OR_DIR, src);
        }

        // It's neither a directory or a file.
        return NULL;
    }

    // File enumeration. Like the CBM installer, (choices) is only read with a
    // drawer as source; a file is copied on its own, whatever the choices say.
    if(choices && type == LG_DIR)
    {
        // No need for recursion. Handle enumerations separately.
        return h_choices(contxt, choices, fonts, infos, src, dst);
    }

    char *n_src = NULL, *n_dst = NULL;

    // Entries of the source itself, not of a drawer in it, which is copied as
    // a whole, see POS_WITH.
    bool top = !strcmp(srt, src);

    // Like the CBM installer, (fonts) matters when the entries of the source
    // are picked one by one: with a (pattern), or with (all) when (confirm)
    // applies (0x1ef4). The .font files are left out of the matches (0x82d8),
    // and each entry that is copied brings its own .font file (0x1dde). (all)
    // without (confirm) copies the whole source, .font files and all.
    bool pick = top && fonts &&
                (pattern || (opt(contxt, OPT_ALL) && opt(contxt, OPT_CONFIRM)));

    // Is source a directory?
    if(type == LG_DIR)
    {
        hdir_t dir;
        hicon_t icons = { .lost = false };

        if(!h_dir_open(&dir, src))
        {
            // Could not read from dir.
            ERR(ERR_READ_DIR, src);
            return NULL;
        }

        // Create head node.
        pnode_p node = DBG_ALLOC(calloc(1, sizeof(struct pnode_t))),
                head = node;

        if(node)
        {
            // What the listing tells of the entry, see h_dir_next().
            struct pnode_t fnd = { .met = false };
            int32_t known = LG_NONE;
            const char *ent = h_dir_next(&dir, &known, &fnd);

            // The type of the first element is known; it's a directory. The
            // icon of the directory itself isn't copied, only its contents,
            // like in the CBM installer: a new destination gets a default
            // icon (h_makedir_dest) and an existing one keeps its own.
            node->name = DBG_ALLOC(strdup(src));
            node->copy = DBG_ALLOC(strdup(dst));
            node->type = LG_DIR;

            // Iterate over all entries in the source directory.
            while(ent)
            {
                // Create the source destination tuple
                n_src = DBG_ALLOC(h_tackon(contxt, src, ent)),
                n_dst = DBG_ALLOC(h_dest_tackon(contxt, dst, ent));

                if(!n_src || !n_dst)
                {
                    // Out of memory.
                    free(n_src);
                    free(n_dst);
                    break;
                }

                // File or directory, if it matches the pattern?
                type = h_filetree_type(pattern, n_src, known);

                // The icon of a file, for (infos), see h_filetree_icons().
                if(infos)
                {
                    h_filetree_icon(&icons, n_src, known, NULL);
                }

                // Some entries are left out.
                if(type != LG_NONE && (h_filetree_skip(n_src, ent, files,
                   pattern, infos) || (pick && h_font_name(ent))))
                {
                    type = LG_NONE;
                }

                // Recur if we have a directory.
                if(type == LG_DIR)
                {
                    // Unless the (files) option is set.
                    if(!files && !h_dir_special(ent))
                    {
                        // Keep track of recursion depth.
                        if(dep < LG_MAXDEP)
                        {
                            // Get subdirectory tree. Don't promote (choices),
                            // dirs will be considered files. Don't promote
                            // pattern, if we have a dir match, everything in
                            // that dir should be copied.
                            node->next = h_filetree(contxt, srt, n_src, n_dst,
                                                    files, fonts, NULL, NULL,
                                                    infos, dep + 1);

                            // Its first node is the drawer itself.
                            if(node->next)
                            {
                                node->next->top = top;
                            }

                            // Fast forward to the end of the list.
                            while(node->next)
                            {
                                node = node->next;
                            }

                            // With (infos) the icon of the directory goes
                            // with it (see h_filetree_skip).
                            if(infos)
                            {
                                struct pnode_t icn = { .name = n_src,
                                                       .copy = n_dst,
                                                       .type = LG_DIR,
                                                       .pos = POS_NONE };

                                (void) h_suffix_append(&icn, "info");

                                if(icn.next)
                                {
                                    icn.next->pos = top ? POS_SELF : POS_NONE;
                                    icn.next->top = top;
                                }

                                node->next = icn.next;
                                node = node->next ? node->next : node;
                            }

                            // So does its .font file, see 'pick' above.
                            if(pick)
                            {
                                struct pnode_t fnt = { .name = n_src,
                                                       .copy = n_dst,
                                                       .type = LG_DIR,
                                                       .pos = POS_NONE };

                                (void) h_suffix_append(&fnt, "font");

                                if(fnt.next)
                                {
                                    fnt.next->top = true;
                                }

                                node->next = fnt.next;
                                node = node->next ? node->next : node;
                            }
                        }
                        else
                        {
                            // This is not a realistic path.
                            ERR(ERR_MAX_DEPTH, contxt->name);
                        }
                    }

                    // No need to store directory names.
                    free(n_src);
                    free(n_dst);
                }
                else
                {
                    node->next = DBG_ALLOC(calloc(1,
                                           sizeof(struct pnode_t)));

                    if(!node->next && PANIC(contxt))
                    {
                        free(n_src);
                        free(n_dst);
                        break;
                    }

                    node->next->type = type;
                    node->next->name = n_src;
                    node->next->copy = n_dst;
                    node->next->pos = top ? POS_WITH : POS_NONE;
                    node->next->top = top;
                    node->next->dir = head;

                    // Has it an icon? See h_filetree_icons().
                    if(infos && type == LG_FILE)
                    {
                        h_filetree_icon(&icons, NULL, LG_NONE, node->next);
                    }

                    // What the listing found, for the copy.
                    if(type == LG_FILE && fnd.met)
                    {
                        node->next->met = true;
                        node->next->prm = fnd.prm;
                        memcpy(node->next->date, fnd.date, sizeof(fnd.date));
                    }

                    node = node->next;

                    // Its .font file goes with it, see 'pick' above, but only
                    // if it is copied: an entry left out brings nothing, like
                    // in the CBM installer (0x1dde runs after each entry it
                    // copies).
                    node = pick && type != LG_NONE ?
                           h_suffix_append(node, "font") : node;
                    node->top = top;
                }

                // Get next entry.
                ent = h_dir_next(&dir, &known, &fnd);
            }

            // Only a whole listing tells which files have icons: not after a
            // break above, nor when ExNext() stopped on an error.
            #if defined(AMIGA) && !defined(LG_TEST)
            icons.lost = icons.lost || ent != NULL ||
                         IoErr() != ERROR_NO_MORE_ENTRIES;
            #else
            icons.lost = icons.lost || ent != NULL;
            #endif

            // Which of its files have icons.
            h_filetree_icons(&icons);
        }

        // No more entries.
        h_dir_close(&dir);

        // The list is complete.
        return head;
    }

    // Is source a file?
    if(type == LG_FILE)
    {
        pnode_p file = DBG_ALLOC(calloc(1, sizeof(struct pnode_t))),
                head = DBG_ALLOC(calloc(1, sizeof(struct pnode_t)));

        if(head && file)
        {
            n_src = DBG_ALLOC(h_pathonly(src));
            n_dst = DBG_ALLOC(strdup(dst));

            if(n_src && n_dst)
            {
                // The destination of the head element will be a directory
                // even though the source is a file (see h_pathonly() above.
                // We need somewhere to put the file.
                head->type = LG_DIR;
                head->next = file;
                head->name = n_src;
                head->copy = n_dst;

                // Create destination file path.
                n_src = DBG_ALLOC(strdup(src));
                n_dst = DBG_ALLOC(h_dest_tackon(contxt, dst,
                                                h_fileonly(contxt, src)));

                if(n_src && n_dst)
                {
                    // The second element in the list will be the file.
                    file->type = LG_FILE;
                    file->name = n_src;
                    file->copy = n_dst;
                    file->pos = POS_WITH;
                    file->top = true;

                    if(!fonts)
                    {
                        // The list is complete.
                        return head;
                    }

                    // Font file = name + .font.
                    snprintf(buf_get(B_KEY), buf_len(), "%s.font", n_src);

                    if(h_exists(buf_get(B_KEY)) == LG_FILE)
                    {
                        pnode_p font = DBG_ALLOC(calloc(1, sizeof(struct pnode_t)));

                        if(font)
                        {
                            font->name = DBG_ALLOC(strdup(buf_get(B_KEY)));
                            font->copy = DBG_ALLOC(h_dest_tackon(contxt, dst,
                                         h_fileonly(contxt, buf_get(B_KEY))));

                            // Add the font to the list.
                            if(font->name && font->copy)
                            {
                                font->type = LG_FILE;
                                font->top = true;
                                font->along = true;
                                file->next = font;

                                // Unlock before return.
                                buf_put(B_KEY);

                                // The list is complete.
                                return head;
                            }

                            free(font->name);
                            free(font->copy);
                            free(font);
                        }
                    }

                    // Name no longer needed.
                    buf_put(B_KEY);

                    // The list is complete.
                    return head;
                }

                free(head->name);
                free(head->copy);
            }
        }

        free(head);
        free(file);
    }

    free(n_src);
    free(n_dst);

    return NULL;
}

//------------------------------------------------------------------------------
// File permissions.
//------------------------------------------------------------------------------
#define POSIX_READ_MASK S_IRUSR
#define POSIX_WRITE_MASK S_IWUSR
#define POSIX_EXEC_MASK S_IXUSR
#define POSIX_RWX_MASK (POSIX_READ_MASK | POSIX_WRITE_MASK | POSIX_EXEC_MASK)

#define READ_MASK   (1 << 3)
#define WRITE_MASK  (1 << 2)
#define EXEC_MASK   (1 << 1)
#define DELETE_MASK (1 << 0)

#if !defined(AMIGA)

/* From the OS4 SDK */
#define FIBB_OTR_READ    15 /* Other: file is readable */
#define FIBB_OTR_WRITE   14 /* Other: file is writable */
#define FIBB_OTR_EXECUTE 13 /* Other: file is executable */
#define FIBB_OTR_DELETE  12 /* Other: prevent file from being deleted */
#define FIBB_GRP_READ    11 /* Group: file is readable */
#define FIBB_GRP_WRITE   10 /* Group: file is writable */
#define FIBB_GRP_EXECUTE  9 /* Group: file is executable */
#define FIBB_GRP_DELETE   8 /* Group: prevent file from being deleted */

#define FIBB_HOLD         7 /* (V50) hold loaded program in cli resident list */
#define FIBB_SCRIPT       6 /* program is a script (execute) file */
#define FIBB_PURE         5 /* program is reentrant and rexecutable */
#define FIBB_ARCHIVE      4 /* cleared whenever file is changed */
#define FIBB_READ         3 /* ignored by old filesystem */
#define FIBB_WRITE        2 /* ignored by old filesystem */
#define FIBB_EXECUTE      1 /* ignored by system, used by Shell */
#define FIBB_DELETE       0 /* prevent file from being deleted */

#define FIBF_OTR_READ    (1L<<FIBB_OTR_READ)
#define FIBF_OTR_WRITE   (1L<<FIBB_OTR_WRITE)
#define FIBF_OTR_EXECUTE (1L<<FIBB_OTR_EXECUTE)
#define FIBF_OTR_DELETE  (1L<<FIBB_OTR_DELETE)
#define FIBF_GRP_READ    (1L<<FIBB_GRP_READ)
#define FIBF_GRP_WRITE   (1L<<FIBB_GRP_WRITE)
#define FIBF_GRP_EXECUTE (1L<<FIBB_GRP_EXECUTE)
#define FIBF_GRP_DELETE  (1L<<FIBB_GRP_DELETE)

#define FIBF_HOLD        (1L<<FIBB_HOLD)
#define FIBF_SCRIPT      (1L<<FIBB_SCRIPT)
#define FIBF_PURE        (1L<<FIBB_PURE)
#define FIBF_ARCHIVE     (1L<<FIBB_ARCHIVE)
#define FIBF_READ        (1L<<FIBB_READ)
#define FIBF_WRITE       (1L<<FIBB_WRITE)
#define FIBF_EXECUTE     (1L<<FIBB_EXECUTE)
#define FIBF_DELETE      (1L<<FIBB_DELETE)

//------------------------------------------------------------------------------
// 8 7 6 5 4 3 2 1  <- Bit number
// h s p a r w e d  <- corresponding protection flag
// ^ ^ ^ ^ ^ ^ ^ ^
// | | | | | | | |
// | | | | | | | +- |
// | | | | | | +--- | 0 = flag set
// | | | | | +----- | 1 = flag clear
// | | | | +------- |
// | | | |
// | | | |
// | | | +--------- |
// | | +----------- | 0 = flag clear
// | +------------- | 1 = flag set
// +--------------- |
//------------------------------------------------------------------------------

//------------------------------------------------------------------------------
// Name:        h_perm_amiga_to_posix
// Description: Convert Amiga file permissions to POSIX file permissions.
// Input:       int32_t amiga:     Amiga file permission mask.
// Return:      mode_t:            POSIX file permission mask.
//------------------------------------------------------------------------------
static inline mode_t h_perm_amiga_to_posix(int32_t amiga)
{
    mode_t posix = 0;

    /* User read. */
    if((amiga & FIBF_READ) == 0)
    {
        posix |= S_IRUSR;
    }

    /* User write. */
    if((amiga & FIBF_WRITE) == 0)
    {
        posix |= S_IWUSR;
    }

    /* User execute. */
    if((amiga & FIBF_EXECUTE) == 0)
    {
        posix |= S_IXUSR;
    }

    /* Group read. */
    if((amiga & FIBF_GRP_READ) != 0)
    {
        posix |= S_IRGRP;
    }

    /* Group write. */
    if((amiga & FIBF_GRP_WRITE) != 0)
    {
        posix |= S_IWGRP;
    }

    /* Group execute. */
    if((amiga & FIBF_GRP_EXECUTE) != 0)
    {
        posix |= S_IXGRP;
    }

    /* Other read. */
    if((amiga & FIBF_OTR_READ) != 0)
    {
        posix |= S_IROTH;
    }

    /* Other write. */
    if((amiga & FIBF_OTR_WRITE) != 0)
    {
        posix |= S_IWOTH;
    }

    /* Other execute. */
    if((amiga & FIBF_OTR_EXECUTE) != 0)
    {
        posix |= S_IXOTH;
    }

    return posix;
}

//------------------------------------------------------------------------------
// Name:        h_perm_posix_to_amiga
// Description: Convert POSIX file permissions to Amiga file permissions.
// Input:       mode_t posix:      POSIX file permission mask.
// Return:      int32_t:           Amiga file permission mask.
//------------------------------------------------------------------------------
static inline int32_t h_perm_posix_to_amiga(mode_t posix)
{
    /* User delete set. See above. */
    int32_t amiga = 0;

    /* User read. */
    if((posix & S_IRUSR) == 0)
    {
        amiga |= FIBF_READ;
    }
   
    /* User write. */
    if((posix & S_IWUSR) == 0)
    {
        amiga |= FIBF_WRITE;
    }

    /* User execute. */
    if((posix & S_IXUSR) == 0)
    {
        amiga |= FIBF_EXECUTE;
    }

    /* Group read. */
    if((posix & S_IRGRP) != 0)
    {
        amiga |= FIBF_GRP_READ;
    }

    /* Group write. */
    if((posix & S_IWGRP) != 0)
    {
        amiga |= FIBF_GRP_WRITE | FIBF_GRP_DELETE;
    }

    /* Group execute. */
    if((posix & S_IXGRP) != 0)
    {
        amiga |= FIBF_GRP_EXECUTE;
    }

    /* Other read. */
    if((posix & S_IROTH) != 0)
    {
        amiga |= FIBF_OTR_READ;
    }

    /* Other write. */
    if((posix & S_IWOTH) != 0)
    {
        amiga |= FIBF_OTR_WRITE | FIBF_OTR_DELETE;
    }

    /* Other execute. */
    if((posix & S_IXOTH) != 0)
    {
        amiga |= FIBF_OTR_EXECUTE;
    }

    return amiga;
}
#endif

#if defined(AMIGA)
//------------------------------------------------------------------------------
// Name:        h_protect_get_amiga
// Description: Used by h_protect_get to get file / dir protection bits. Amiga
//              implementation supporting delete protection.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   File / dir.
//              int32_t *mask:      Pointer to the result.
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_protect_get_amiga(entry_p contxt, const char *file, int32_t *mask)
{
    #ifdef LG_TEST
    (void) contxt;
    #endif

    struct FileInfoBlock *fib = (struct FileInfoBlock *)
           AllocDosObject(DOS_FIB, NULL);

    // Exit on OOM.
    LG_ASSERT(fib, false);

    // Attempt to lock file / directory. As in Installer 44.10 (0x6460), ""
    // is the current directory.
    BPTR lock = (BPTR) Lock(file, ACCESS_READ);

    // Fill up FIB.
    if(lock && Examine(lock, fib))
    {
        *mask = fib->fib_Protection;

        // Release lock and free FIB.
        FreeDosObject(DOS_FIB, fib);
        UnLock(lock);

        return true;
    }

    // Release lock and free FIB.
    FreeDosObject(DOS_FIB, fib);
    UnLock(lock);

    // Only fail if we're in 'strict' mode (and not in test mode). Else the
    // callers return -1, as Installer 44.10 does (0x643a).
    #ifndef LG_TEST
    if(get_num(contxt, "@strict"))
    {
        ERR(ERR_GET_PERM, file);
    }
    #endif

    return false;
}
#else
//------------------------------------------------------------------------------
// Name:        h_protect_get_posix
// Description: Used by h_protect_get to get file / dir protection bits. POSIX
//              implementation without delete protection support.
// Input:       const char *file:   File / dir.
//              int32_t *mask:      Pointer to the result.
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_protect_get_posix(const char *file, int32_t *mask)
{
    struct stat fst;

    // Get POSIX file / dir permission. "" is the current directory, as on
    // the Amiga.
    if(DBG_ZERO(stat(*file ? file : ".", &fst)))
    {
        // Could not get file / dir permission.
        return false;
    }

    /* Filter out anything but standard permissions. */
    fst.st_mode &= S_IRWXU | S_IRWXG | S_IRWXO;

    // Report permissions in Amiga format.
    *mask = h_perm_posix_to_amiga(fst.st_mode);

    return true;
}
#endif

//------------------------------------------------------------------------------
// Name:        h_protect_get
// Description: Utility function used by n_protect and n_copyfiles to get file /
//              dir protection bits.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   File / dir.
//              int32_t *mask:      Pointer to the result.
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_protect_get(entry_p contxt, const char *file, int32_t *mask)
{
    // Validate input.
    LG_ASSERT(contxt && mask && file, false);

    // Delete protection support only on Amiga.
    #if defined(AMIGA)
    return h_protect_get_amiga(contxt, file, mask);
    #else
    return h_protect_get_posix(file, mask);
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_protect_set
// Description: Utility function used by n_protect and n_copyfiles to set file /
//              dir protection bits.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   File / dir.
//              int32_t mask:       Protection bits
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_protect_set(entry_p contxt, const char *file, int32_t mask)
{
    // Validate input.
    LG_ASSERT(contxt && file, false);

    // On non Amiga systems, or in test mode, this is a stub.
    #if defined(AMIGA)
    size_t len = strlen(file);

    // Filter out volumes.
    if(len && file[len - 1] != ':')
    {
        // Only fail if we're in 'strict' mode (and not in test mode).
        #ifndef LG_TEST
        if(!SetProtection(file, mask) && get_num(contxt, "@strict"))
        {
            ERR(ERR_SET_PERM, file);
            return false;
        }
        #else
        (void) SetProtection(file, mask);
        #endif
    }
    #else
    (void) chmod(file, h_perm_amiga_to_posix(mask));
    #endif

    return true;
}

//------------------------------------------------------------------------------
// Name:        h_copy_comment
// Description: Copy file / directory comment.
// Input:       entry_p contxt:    The execution context.
//              const char *src:   File / directory comment source.
//              const char *dst:   File / directory comment destination.
// Return:      bool:              On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_copy_comment(entry_p contxt, const char *src, const char *dst)
{
    // Validate input.
    LG_ASSERT(contxt && src && dst, false);

    #if defined(AMIGA) && !defined(LG_TEST)
    struct FileInfoBlock *fib = (struct FileInfoBlock *)
           AllocDosObject(DOS_FIB, NULL);

    // Exit on OOM.
    LG_ASSERT(fib, false);

    // Attempt to lock file or directory.
    BPTR lock = (BPTR) Lock(src, ACCESS_READ);
    bool done = false;

    // Get comment from lock.
    if(lock && Examine(lock, fib))
    {
        done = SetComment(dst, fib->fib_Comment);
    }

    // Release lock and free info block.
    UnLock(lock);
    FreeDosObject(DOS_FIB, fib);

    return done;
    #else
    // File comments don't exist on non Amigas.
    return true;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_copy_meta
// Description: Give a copy the protection bits, comment and date of its source,
//              like the CBM installer does after closing each file it copies
//              (0x5464, 0x566c; 44.10 0xd02) and each drawer inside a drawer it
//              copies, when its contents are done (0x585c): the protection
//              bits with the archive bit cleared, the comment only if there is
//              one, and the date. One Examine() of the source for all three,
//              or none if the caller has them from opening it.
// Input:       entry_p contxt:    The execution context.
//              const char *src:   The source file / directory.
//              const char *dst:   The copy.
//              const meta_t *met: The source's bits, comment and date, or
//                                 NULL (or not ok) to look them up.
// Return:      -
//------------------------------------------------------------------------------
static void h_copy_meta(entry_p contxt, const char *src, const char *dst,
                        const meta_t *met)
{
    if(met && met->ok)
    {
        if(!met->same)
        {
            (void) h_protect_set(contxt, dst, met->prm & ~FIBF_ARCHIVE);
        }

        #if defined(AMIGA) && !defined(LG_TEST)
        if(*met->note)
        {
            (void) SetComment(dst, (STRPTR) met->note);
        }

        (void) SetFileDate(dst, (struct DateStamp *) &met->date);
        #endif

        return;
    }

    #if defined(AMIGA)
    struct FileInfoBlock *fib = (struct FileInfoBlock *)
           AllocDosObject(DOS_FIB, NULL);

    if(!fib)
    {
        return;
    }

    BPTR lock = *src ? (BPTR) Lock(src, ACCESS_READ) : (BPTR) 0;

    if(lock && Examine(lock, fib))
    {
        UnLock(lock);
        lock = (BPTR) 0;

        (void) h_protect_set(contxt, dst, fib->fib_Protection & ~FIBF_ARCHIVE);

        #ifndef LG_TEST
        if(*fib->fib_Comment)
        {
            (void) SetComment(dst, fib->fib_Comment);
        }

        (void) SetFileDate(dst, &fib->fib_Date);
        #endif
    }
    #ifndef LG_TEST
    else if(get_num(contxt, "@strict"))
    {
        // As h_protect_get() does.
        ERR(ERR_GET_PERM, src);
    }
    #endif

    UnLock(lock);
    FreeDosObject(DOS_FIB, fib);
    #else
    int32_t prm = 0;

    // File comments and dates aren't copied on non Amigas.
    if(h_protect_get(contxt, src, &prm))
    {
        (void) h_protect_set(contxt, dst, prm & ~FIBF_ARCHIVE);
    }
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_copyfile_reset
// Description: Reset icon position. Like the CBM installer (0x548c), the icon
//              is that of the name up to the first ".info" in the last part of
//              the icon's name: X for X.info, but A for A.info.txt.info, which
//              has no icon in most cases, so nothing changes then.
// Input:       entry_p contxt:   The execution context.
//              const char *icon: Icon (with the .info suffix).
// Return:      inp_t:            G_TRUE / G_FALSE / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copyfile_reset(entry_p contxt, const char *icon)
{
    char *name = DBG_ALLOC(strdup(icon));

    if(!name && PANIC(contxt))
    {
        return G_ERR;
    }

    // The last part of the name.
    char *part = name, *chr = name;

    for(; *chr; chr++)
    {
        part = (*chr == '/' || *chr == ':') ? chr + 1 : part;
    }

    // Cut at the first ".info" in it.
    chr = strstr(part, ".info");

    if(!chr)
    {
        // Not an icon.
        free(name);
        return G_TRUE;
    }

    *chr = '\0';
    inp_t grc = G_TRUE;

    #if defined(AMIGA) && !defined(LG_TEST)
    // Read from icon, .info suffix shouldn't be there.
    struct DiskObject *obj = (struct DiskObject *) GetDiskObject((STRPTR) name);

    if(obj)
    {
        // Reset icon position.
        obj->do_CurrentX = NO_ICON_POSITION;
        obj->do_CurrentY = NO_ICON_POSITION;

        // Save changes to the .info file.
        if(!PutDiskObject((STRPTR) name, obj))
        {
            grc = G_FALSE;
        }

        FreeDiskObject(obj);
    }
    #else
    OUT("R:%s\n", name);
    #endif

    free(name);
    return grc;
}

//------------------------------------------------------------------------------
// The icon that (infos) copies with a file in a drawer that (copyfiles) copies
// as a whole isn't logged, see h_copyfile() and pnode_t. Like the CBM
// installer, that of an entry of its list is, as a line of its own.
//------------------------------------------------------------------------------
static const struct pnode_t h_quiet = { .met = false, .top = false };

//------------------------------------------------------------------------------
// Name:        h_copybuf
// Description: Give a stream of a file copy a large buffer. The C library
//              reads and writes a file through its stream buffer, a block of
//              its size at a time. With BUFSIZ, 1 KB in libnix, a large file
//              took one DOS packet per KB each way, and InstallerLG copied 3-4
//              times slower than the CBM installer (RetroArchCores, 405 MB,
//              on the test machine). Must be called before the first read or
//              write. If there's no memory for it, the stream keeps the buffer
//              it has.
// Input:       FILE *file:     An open stream, or NULL.
// Return:      FILE *:         The stream.
//------------------------------------------------------------------------------
static FILE *h_copybuf(FILE *file)
{
    if(file)
    {
        (void) setvbuf(file, NULL, _IOFBF, LG_CPYBUF);
    }

    return file;
}

//------------------------------------------------------------------------------
// Name:        h_copybuf_new
// Description: A buffer to copy files through, see h_copyfile_with(): as large
//              as the streams' buffers (h_copybuf), one read and one write a
//              block, or half that, and so on down to BUFSIZ, if there isn't
//              room for it.
// Input:       size_t *len:    Its size, when there is one.
// Return:      char *:         The buffer, to free, or NULL if out of memory.
//------------------------------------------------------------------------------
static char *h_copybuf_new(size_t *len)
{
    for(size_t siz = LG_CPYBUF; siz >= BUFSIZ; siz /= 2)
    {
        char *buf = DBG_ALLOC(malloc(siz));

        if(buf)
        {
            *len = siz;
            return buf;
        }
    }

    return NULL;
}

//------------------------------------------------------------------------------
// Name:        h_delete_perm
// Description: Decl. needed by h_copyfile(). See description further down.
//------------------------------------------------------------------------------
static bool h_delete_perm(const char *name);

//------------------------------------------------------------------------------
// Name:        h_fopen_type, h_fopen_as, h_fopen_look
// Description: Decl. needed by h_copyfile(). See description further down.
//------------------------------------------------------------------------------
static int32_t h_fopen_type(const char *name, int32_t *prm, meta_t *met);
static FILE *h_fopen_as(entry_p contxt, const char *name, const char *mode,
                        bool force, int32_t type, int32_t prm);
static FILE *h_fopen_look(entry_p contxt, const char *name, const char *mode,
                          bool force, meta_t *met);

//------------------------------------------------------------------------------
// Name:        h_delete_perm_bits
// Description: h_delete_perm() of a file or dir whose protection bits are
//              known, from h_fopen_type(): on the Amiga without looking again
//              (#274).
// Input:       const char *name:   File / dir to check.
//              int32_t prm:        Its protection bits.
// Return:      bool:               'true' if deletable, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_delete_perm_bits(const char *name, int32_t prm)
{
    #if defined(AMIGA)
    (void) name;
    return (prm & FIBF_DELETE) == 0 && (prm & FIBF_WRITE) == 0;
    #else
    // The bits don't say it elsewhere, as h_delete_perm() explains.
    (void) prm;
    return h_delete_perm(name);
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_copyfile
// Description: Copy file. Helper used by n_copyfiles and n_copylib.
// Input:       entry_p contxt:     The execution context.
//              const char *src:    Source file.
//              const char *dst:    Destination file.
//              bool bck:           Enable back mode.
//              bool sln:           Silent mode.
//              bool pos:           (noposition) resets the icon copied with
//                                  the file, see POS_WITH.
//              const struct pnode_t *fnd: What the directory scan found on
//                                  the source (met), or NULL.
//              char *buf:          The buffer to copy through, from
//                                  h_copybuf_new(). Not used again before the
//                                  copy is done: the icon is copied after it.
//              size_t len:         Its size.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copyfile_with(entry_p contxt, const char *src, const char *dst,
    bool bck, bool sln, bool pos, const struct pnode_t *fnd, char *buf,
    size_t len)
{
    // Validate input.
    LG_ASSERT(contxt && src && dst && buf && len, G_ERR);

    // GUI return code.
    inp_t grc = G_TRUE;

    // Show GUI unless we're in silent mode.
    if(!sln)
    {
        grc = ui_copyfiles_setcur(src, opt(contxt, OPT_NOGAUGE) != NULL, bck);
    }

    // Prepare GUI unless we're in silent mode as used by copylib.
    if((grc != G_TRUE) && HALT)
    {
        h_log(contxt, tr(S_ACPY), src, dst);
        return grc;
    }

    meta_t met = { .ok = false };
    FILE *file = NULL;

    if(fnd && fnd->met)
    {
        // The directory scan has the bits and date of the source, and it has
        // no comment: no need to look again (#274). As h_fopen() does without
        // force, a file that is protected from reading isn't opened.
        met.ok = true;
        met.prm = fnd->prm;

        #if defined(AMIGA)
        met.date.ds_Days = fnd->date[0];
        met.date.ds_Minute = fnd->date[1];
        met.date.ds_Tick = fnd->date[2];
        met.note[0] = '\0';
        #endif

        file = (met.prm & READ_MASK) == 0 ? DBG_FOPEN(fopen(src, "r")) : NULL;
    }
    else
    {
        file = DBG_FOPEN(h_fopen_look(contxt, src, "r", false, &met));
    }

    file = h_copybuf(file);
    size_t cnt = file ? fread(buf, 1, len, file) : 0;
    int err = file ? DBG_ZERO(ferror(file)) : 0;

    if(!file || err)
    {
        // The source handle might be open.
        h_fclose(&file);

        if(opt(contxt, OPT_NOFAIL))
        {
            // Ignore failure.
            h_log(contxt, tr(S_NCPY), src, dst);
            return G_TRUE;
        }

        // Fail for real.
        ERR(ERR_READ_FILE, src);
        return G_FALSE;
    }

    // Nothing to do if source and destination are the same.
    if(!strcmp(src, dst))
    {
        h_fclose(&file);
        return G_TRUE;
    }

    // One look at the destination (#274): is it there, and its protection
    // bits, for the check below and for opening it. Looked at again only if
    // the bits are changed below. None in a drawer that this (copyfiles) has
    // made, where nothing was (pnode_t), unless the file can't be made there:
    // one that this copy has written under the same name, a name cut to 30
    // characters on FFS or one that differs only in case, may be protected.
    bool look = !fnd || !fnd->dir || !fnd->dir->fresh, retry = false;
    int32_t dpr = 0, dty;
    FILE *dest = NULL;

    do
    {
        dty = look ? h_fopen_type(dst, &dpr, NULL) : LG_NONE;
        bool again = false;

        // Is there an existing destination file that is protected from writing
        // or deletion? Like (delete), look at the protection bits: on the
        // Amiga, access() passes such a file, and (force) and (askuser) never
        // got a say. The CBM installer asks "The file ... is protected from
        // deletion. Can the file be deleted and/or overwritten?" there (issue
        // #265).
        if(dty != LG_NONE && !h_delete_perm_bits(dst, dpr))
        {
            // No need to ask if only (force).
            if(opt(contxt, OPT_FORCE) && !opt(contxt, OPT_ASKUSER))
            {
                // Unprotect file.
                (void) chmod(dst, POSIX_RWX_MASK);
                again = true;
            }
            else
            // Confirm if (askuser) unless we're running in novice mode and
            // (force) at the same time.
            if(opt(contxt, OPT_ASKUSER) && (opt(contxt, OPT_FORCE) ||
               get_level(contxt) != LG_NOVICE))
            {
                if(h_confirm(contxt, "", tr(S_OWRT), dst))
                {
                    // Unprotect file.
                    (void) chmod(dst, POSIX_RWX_MASK);
                    again = true;
                }
                else
                {
                    // Skip file or abort.
                    h_fclose(&file);
                    return DID_HALT ? G_ABORT : G_TRUE;
                }
            }
        }

        // Create / overwrite file.
        dest = h_copybuf(DBG_FOPEN(again ? h_fopen(contxt, dst, "w", false) :
                         h_fopen_as(contxt, dst, "w", false, dty, dpr)));

        // Not made without a look? Then once more with one, see above.
        retry = !dest && !look;
        look = true;
    }
    while(retry);

    if(!dest)
    {
        // The source handle is open.
        h_fclose(&file);

        if(opt(contxt, OPT_NOFAIL) || opt(contxt, OPT_OKNODELETE))
        {
            // Ignore failure.
            h_log(contxt, tr(S_NCPY), src, dst);
            return G_TRUE;
        }

        // Fail for real.
        ERR(ERR_WRITE_FILE, dst);
        return G_FALSE;
    }

    // Read and write until there is nothing more to read.
    while(cnt)
    {
        if(fwrite(buf, 1, cnt, dest) == cnt)
        {
            // Update GUI unless we're in silent mode.
            if(!sln)
            {
                grc = ui_copyfiles_setcur(NULL, opt(contxt, OPT_NOGAUGE) != NULL, bck);
            }

            if(grc == G_TRUE)
            {
                cnt = fread(buf, 1, len, file);
            }
            else
            {
                // Aborted or quit by the user. Like the CBM installer, which
                // keeps only whole files (44.10, the test machine,
                // 2026-12-23), remove what was written of this one, unless
                // it was all written: nothing is left to read, also when
                // the file ends at a block's end.
                if(fgetc(file) != EOF)
                {
                    h_fclose(&dest);
                    (void) remove(dst);
                }

                break;
            }
        }
        else
        {
            if(opt(contxt, OPT_NOFAIL) || opt(contxt, OPT_OKNODELETE))
            {
                // Ignore failure.
                h_log(contxt, tr(S_NCPY), src, dst);
                grc = G_TRUE;
            }
            else
            {
                ERR(ERR_WRITE_FILE, dst);
                grc = G_FALSE;
            }
            break;
        }
    }

    // Close input and output files.
    h_fclose(&file);
    h_fclose(&dest);

    // The number of bytes read and not written should be zero.
    if(cnt)
    {
        // Reported / ignored error or user abort.
        return grc;
    }

    // Write to the log file (if logging is enabled). Of (copyfiles) only the
    // entries of its list, like the CBM installer (#274).
    if(!fnd || fnd->top)
    {
        h_log(contxt, tr(S_CPYD), src, dst);
    }

    // Are we going to copy the icon as well?
    if(opt(contxt, OPT_INFOS))
    {
        // The source icon. Not in a static buffer: the recursive call below
        // builds its own names, and with a shared buffer it went on with
        // X.info.info and skipped the protection bits and comment of X.info.
        size_t nln = strlen(src) + sizeof(".info");
        char *icon = DBG_ALLOC(malloc(nln));

        if(!icon && PANIC(contxt))
        {
            return G_ERR;
        }

        snprintf(icon, nln, "%s.info", src);

        // Only if it exists, it's not an error if it's missing. The directory
        // scan has seen the icons of the files it found (#274).
        if(fnd && fnd->scanned ? fnd->icon : h_exists(icon) == LG_FILE)
        {
            // The destination icon.
            nln = strlen(dst) + sizeof(".info");
            char *copy = DBG_ALLOC(malloc(nln));

            if(!copy && PANIC(contxt))
            {
                free(icon);
                return G_ERR;
            }

            snprintf(copy, nln, "%s.info", dst);

            // Recur to copy icon. If info.[...].info exist, they will all be
            // copied as well.
            grc = h_copyfile_with(contxt, icon, copy, bck, sln, false,
                                  fnd && !fnd->top ? &h_quiet : NULL, buf,
                                  len);

            // Reset icon position?
            if(grc == G_TRUE && pos && opt(contxt, OPT_NOPOSITION))
            {
                grc = h_copyfile_reset(contxt, copy);
            }

            free(copy);
        }

        free(icon);
    }

    // A new file: has it got the source's bits already? See h_newprm.
    #if defined(AMIGA)
    if(h_newprm.on && dty == LG_NONE && met.ok)
    {
        if(h_newprm.known)
        {
            met.same = (met.prm & ~FIBF_ARCHIVE) == h_newprm.prm;
        }
        else
        {
            // Without an error if it can't be read: then the bits are set
            // as always.
            h_newprm.known = h_fopen_type(dst, &h_newprm.prm, NULL) ==
                             LG_FILE;
        }
    }
    #endif

    // Preserve file permissions, comment and date. Like the CBM installer,
    // clear the archive bit: the copy is a new file that hasn't been
    // archived. As the source was when it was opened.
    h_copy_meta(contxt, src, dst, &met);

    // Reset error codes if necessary.
    if(DID_ERR)
    {
        if(opt(contxt, OPT_NOFAIL))
        {
            // Clear errors.
            RESET;
        }
        else
        {
            // Fail for real.
            grc = G_ABORT;
        }
    }

    // Unknown status.
    return grc;
}

//------------------------------------------------------------------------------
// Name:        h_copyfile
// Description: h_copyfile_with() through a buffer of its own, for one file and
//              its icon, as (copylib) copies. (copyfiles) has one for all its
//              files.
// Input:       As h_copyfile_with(), without buf and len.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copyfile(entry_p contxt, const char *src, const char *dst,
    bool bck, bool sln, bool pos, const struct pnode_t *fnd)
{
    size_t len = 0;
    char *buf = h_copybuf_new(&len);

    if(!buf && PANIC(contxt))
    {
        // Out of memory.
        return G_ERR;
    }

    inp_t grc = h_copyfile_with(contxt, src, dst, bck, sln, pos, fnd, buf,
                                len);
    free(buf);
    return grc;
}

//------------------------------------------------------------------------------
// Name:        h_makedir_create_icon
// Description: Give a directory the default drawer icon, unless it already has
//              one that can be read. The icon is the name with '.info'
//              appended. A name that is empty or ends in '/' or ':' gets
//              none: its icon would be a file named .info, which is never a
//              valid icon.
// Input:       entry_p contxt:     The execution context.
//              const char *dst:    The directory.
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_makedir_create_icon(entry_p contxt, const char *dst)
{
    // Validate input.
    LG_ASSERT(dst, false);

    // Never a file named .info, the icon of nothing (the user, 2026-12-14:
    // "a .info is never a valid icon"). The callers name the drawer itself:
    // h_makedir() and h_makedir_dest().
    size_t dln = strlen(dst);

    if(!dln || dst[dln - 1] == '/' || dst[dln - 1] == ':')
    {
        return true;
    }

    // Name of the icon file.
    size_t len = strlen(dst) + sizeof(".info");
    char *icn = DBG_ALLOC(malloc(len));

    if(!icn && PANIC(contxt))
    {
        return false;
    }

    snprintf(icn, len, "%s.info", dst);

    // Don't overwrite existing icons.
    bool done = h_exists(icn) == LG_FILE;

    #if defined(AMIGA) && !defined(LG_TEST)
    // Like the CBM installer (0x4ab0), keep an existing icon only if it can
    // be read; otherwise write the default drawer icon over it. An icon that
    // this icon.library can't read, e.g. a PNG file on AmigaOS 3.1, would
    // leave the drawer without an icon that can be shown.
    if(done)
    {
        struct DiskObject *old = (struct DiskObject *)
                                 GetDiskObject((STRPTR) dst);
        if(old)
        {
            FreeDiskObject(old);
        }
        else
        {
            done = false;
        }
    }
    #endif

    if(!done)
    {
        #if defined(AMIGA) && !defined(LG_TEST)
        // Get the default drawer icon from the OS.
        struct DiskObject *obj = (struct DiskObject *)
                                 GetDefDiskObject(WBDRAWER);
        if(obj)
        {
            // No position, like the CBM installer.
            obj->do_CurrentX = NO_ICON_POSITION;
            obj->do_CurrentY = NO_ICON_POSITION;

            // Create new .info.
            done = PutDiskObject((STRPTR) dst, obj);
            FreeDiskObject(obj);
        }
        #else
        FILE *obj = DBG_FOPEN(h_fopen(contxt, icn, "w", true));

        if(obj)
        {
            done = fputs("icon", obj) != EOF;
            h_fclose(&obj);
        }
        #endif
    }

    free(icn);

    // Success or I/O error.
    return done;
}

//------------------------------------------------------------------------------
// Name:        h_mkdir
// Description: Make one directory. On an Amiga with CreateDir() alone, as the
//              CBM installer does: the C library's mkdir() set the group and
//              other bits from its mode on top of it, so (protect) of a drawer
//              made by InstallerLG gave 65280 (0xff00) where 44.10 gives 0
//              (the test machine, 2026-12-17).
// Input:       const char *dir:    Directory to be created.
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_mkdir(const char *dir)
{
    #if defined(AMIGA)
    BPTR lock = (BPTR) CreateDir(dir);

    if(!lock)
    {
        return false;
    }

    UnLock(lock);
    return true;
    #else
    return !DBG_ZERO(mkdir(dir, 0777));
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_makedir_first
// Description: h_makedir_path helper, for when the last directory of 'dst' could
//              not be made although its parent was found: through a multi-
//              assign, such as LOCALE: on MorphOS (System:Locale and
//              System:MorphOS/Locale), the parent may be in one of the later
//              directories, where MorphOS's CreateDir() doesn't look. Make each
//              part again from the top, ignoring those that fail as they are
//              there already, so that the missing ones are made in the first
//              directory, as MorphOS's Installer does, and try again (#404).
//              AmigaOS 3's CreateDir() finds the parent, so it doesn't get here.
// Input:       const char *dst:    Directory to be created.
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_makedir_first(const char *dst)
{
    char *buf = buf_get(B_KEY);
    strncpy(buf, dst, buf_len());

    for(size_t ndx = 0; buf[ndx]; ndx++)
    {
        if(buf[ndx] == '/')
        {
            buf[ndx] = '\0';
            (void) h_mkdir(buf);
            buf[ndx] = '/';
        }
    }

    buf_put(B_KEY);
    return h_mkdir(dst);
}

//------------------------------------------------------------------------------
// Name:        h_makedir_path
// Description: Create directory and all its parent directories.
// Input:       const char *dst:    Directory to be created.
//              bool *made:         Set if the directory is made here, if not
//                                  NULL.
// Return:      bool:               On success 'true', else 'false'.
//------------------------------------------------------------------------------
static bool h_makedir_path(const char *dst, bool *made)
{
    if(h_exists(dst) == LG_DIR)
    {
        // Nothing to do,
        return true;
    }

    // If the volume is missing, the call above has asked for it already.
    if(h_vol_gone(dst))
    {
        return false;
    }

    // Create working copy.
    char *buf = buf_get(B_KEY);
    strncpy(buf, dst, buf_len());

    // Create all directories one by one.
    for(size_t ndx = 0; buf[ndx]; ndx++)
    {
        // Find separator or end of string.
        if(buf[ndx] == '/')
        {
            // Terminate string.
            buf[ndx] = '\0';

            // Create directory if it doesn't exist.
            if(h_exists(buf) == LG_NONE && !h_mkdir(buf))
            {
                buf_put(B_KEY);
                return false;
            }

            // Reinstate separator.
            buf[ndx] = '/';
        }
    }

    // Unlock buffer.
    buf_put(B_KEY);

    // The path as a whole exists or the final directory needs to be created.
    if(h_exists(dst) == LG_DIR)
    {
        return true;
    }

    if(!h_mkdir(dst) && !h_makedir_first(dst))
    {
        return false;
    }

    if(made)
    {
        *made = true;
    }

    return true;
}

//------------------------------------------------------------------------------
// Name:        h_makedir
// Description: Create directory / icon / tree of directories.
// Input:       entry_p contxt:     The execution context.
//              const char *dst:    The directory.
// Return:      bool:               'true' on success, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_makedir(entry_p contxt, const char *dst)
{
    // Validate input.
    LG_ASSERT(dst, false);

    // Make full path if it doesn't exist.
    if(!h_makedir_path(dst, NULL))
    {
        return false;
    }

    // Create icons if (infos) is set. Ignore errors. Like the CBM installer,
    // every drawer in the path that has no icon gets one, from the first to
    // the last, also those that were there before. a/b/ is a/b, volumes and
    // assigns get none, nor do "." and "..".
    if(opt(contxt, OPT_INFOS))
    {
        char *nam = DBG_ALLOC(strdup(h_suffix(dst, "")));

        if(!nam && PANIC(contxt))
        {
            return false;
        }

        for(size_t ndx = 0, beg = 0; ; ndx++)
        {
            char chr = nam[ndx];

            // The end of a drawer name.
            if(chr == '/' || chr == '\0')
            {
                nam[ndx] = '\0';

                if(ndx > beg && strcmp(nam + beg, ".") &&
                   strcmp(nam + beg, ".."))
                {
                    (void) h_makedir_create_icon(contxt, nam);
                }

                nam[ndx] = chr;
                beg = ndx + 1;
            }
            // A volume or an assign.
            else if(chr == ':')
            {
                beg = ndx + 1;
            }

            if(!chr)
            {
                break;
            }
        }

        free(nam);
    }

    return true;
}

//------------------------------------------------------------------------------
// Name:        h_dest_icon
// Description: The drawer whose icon a (copyfiles) destination gets. The CBM
//              installer names the icon after the destination as written
//              (0x4ab0, called by (copyfiles) at 0x2120, 0x2290 and 0x2530 in
//              43.3, whatever the name): "SYS:Prefs/" gets SYS:Prefs/.info,
//              "C:" C:.info, and "" goes to icon.library as it is, .info in
//              the current drawer on AmigaOS 3.1 and that drawer's own icon on
//              3.9. A file named .info is never a valid icon (the user,
//              2026-12-14), so InstallerLG names the drawer itself: trailing
//              '/' dropped, "" by the current drawer's full name, and ""
//              (no icon) for a volume or an assign, as (makedir) does.
// Input:       const char *dst:    The destination as given.
// Return:      char *:             The drawer, "" for none, NULL if out of
//                                  memory.
//------------------------------------------------------------------------------
static char *h_dest_icon(const char *dst)
{
    // Validate input.
    LG_ASSERT(dst, NULL);

    char *cur = NULL;

    // The current drawer by its full name. If it can't be found, no icon.
    if(!*dst)
    {
        char *buf = buf_get(B_KEY);

        #if defined(AMIGA) && !defined(LG_TEST)
        BPTR lock = (BPTR) Lock((STRPTR) "", ACCESS_READ);

        if(lock)
        {
            if(NameFromLock(lock, buf, buf_len()))
            {
                cur = DBG_ALLOC(strdup(buf));
            }

            UnLock(lock);
        }
        #else
        if(DBG_ADDR(getcwd(buf, buf_len())) == buf)
        {
            cur = DBG_ALLOC(strdup(buf));
        }
        #endif

        buf_put(B_KEY);

        if(!cur)
        {
            return DBG_ALLOC(strdup(""));
        }
    }

    // Without trailing '/', "" for a volume or an assign.
    char *nam = DBG_ALLOC(strdup(h_suffix(cur ? cur : dst, "")));
    free(cur);
    return nam;
}

//------------------------------------------------------------------------------
// Name:        h_makedir_dest
// Description: Create the destination directory of (copyfiles) and, if (infos)
//              is set, its icon, the icon of the drawer itself: "SYS:Prefs/"
//              gets SYS:Prefs.info, "" (the current drawer) the icon of that
//              drawer by its full name, and a volume or an assign none. See
//              h_dest_icon().
// Input:       entry_p contxt:     The execution context.
//              const char *dst:    The directory.
//              bool *made:         Set if the directory is made here.
// Return:      bool:               'true' on success, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_makedir_dest(entry_p contxt, const char *dst, bool *made)
{
    // Validate input.
    LG_ASSERT(dst, false);

    // Make full path if it doesn't exist.
    if(!h_makedir_path(dst, made))
    {
        return false;
    }

    // Create icon if (infos) is set. Ignore errors.
    if(opt(contxt, OPT_INFOS))
    {
        char *nam = h_dest_icon(dst);

        if(!nam && PANIC(contxt))
        {
            return false;
        }

        (void) h_makedir_create_icon(contxt, nam);
        free(nam);
    }

    return true;
}

//------------------------------------------------------------------------------
// Name:        h_preserve_metainfo
// Description: Attempt to preserve permissions, comments and dates for a dir
//              tree.
// Input:       entry_p contxt:     The execution context.
//              pnode_p head:       Head of directory tree list.
// Return:      -
//------------------------------------------------------------------------------
static void h_preserve_metainfo(entry_p contxt, pnode_p head)
{
    // Not the head, the destination itself: like the CBM installer (0x56fa),
    // which sets those of each drawer inside the source, the destination keeps
    // its own. For a file the head is the drawer the file is in, whose bits
    // and comment went to the destination, such as LIBS:, on every copy.
    for(pnode_p cur = head ? head->next : NULL; cur; cur = cur->next)
    {
        // Only directories. File meta info is preserved by h_copyfile().
        if(cur->type == LG_DIR)
        {
            h_copy_meta(contxt, cur->name, cur->copy, NULL);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        h_dest_real
// Description: Get the real path of the destination of (copyfiles) and
//              (copylib). Like the CBM installer, which works from a lock on
//              the destination, this follows multi-directory assigns to the
//              directory that is there: with LOCALE: = SYS:Locale +
//              MUI:Locale, LOCALE:Catalogs/deutsch is MUI:Locale/Catalogs/
//              deutsch if only MUI:Locale has it, while new subdirectories of
//              LOCALE:Catalogs go to SYS:Locale/Catalogs. Writing through the
//              assign would only try SYS:Locale. Of a destination that doesn't
//              exist, the nearest existing parent is resolved.
// Input:       entry_p contxt:     The execution context.
//              const char *dst:    The destination.
// Return:      char *:             The real path of the destination, or (if
//                                  nothing of it can be resolved, and on non
//                                  Amiga systems) a copy of it as given. NULL
//                                  on OOM.
//------------------------------------------------------------------------------
static char *h_dest_real(entry_p contxt, const char *dst)
{
    // Validate input.
    LG_ASSERT(contxt && dst, NULL);

    #if defined(AMIGA)
    // Only paths with a device, volume or assign. Paths relative to the parent
    // directory are left as they are.
    if(strchr(dst, ':') && !strstr(dst, "//"))
    {
        char *pre = DBG_ALLOC(strdup(dst));

        if(!pre)
        {
            return NULL;
        }

        // No requesters for missing volumes while looking.
        struct Process *p = (struct Process *) FindTask(NULL);
        APTR w = p->pr_WindowPtr;
        p->pr_WindowPtr = (APTR) -1L;

        // Cut the path at its separators, from the end, until what's left is
        // an existing directory.
        size_t len = strlen(pre);

        while(len && h_exists(pre) != LG_DIR)
        {
            while(len && pre[len - 1] != '/' && pre[len - 1] != ':')
            {
                len--;
            }

            // Keep the colon, cut the slash.
            if(len && pre[len - 1] == '/')
            {
                len--;
            }

            // Don't try the same thing twice.
            if(pre[len] == '\0')
            {
                break;
            }

            pre[len] = '\0';
        }

        BPTR lock = len ? (BPTR) Lock(pre, ACCESS_READ) : (BPTR) NULL;
        char *res = NULL;

        if(lock)
        {
            char *buf = buf_get(B_KEY);

            if(NameFromLock(lock, buf, buf_len()))
            {
                // The rest of the path, without separator.
                const char *rst = dst + len;
                rst += *rst == '/' ? 1 : 0;

                res = *rst ? DBG_ALLOC(h_tackon(contxt, buf, rst)) :
                             DBG_ALLOC(strdup(buf));
            }

            buf_put(B_KEY);
            UnLock(lock);
        }

        // Restore the requesters.
        p->pr_WindowPtr = w;
        free(pre);

        if(res)
        {
            return res;
        }
    }
    #endif

    return DBG_ALLOC(strdup(dst));
}

//------------------------------------------------------------------------------
// (copyfiles (prompt..) (help..) (source..) (dest..) (newname..) (choices..)
//     (all) (pattern..) (files) (infos) (confirm..) (safe) (optional
//     <option> <option> ...) (delopts <option> <option> ...) (nogauge))
//
//     copy files (and subdir's by default).  files option say NO
//     subdirectories
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_copyfiles(entry_p contxt)
{
    // One or more arguments / options.
    C_SANE(1, contxt);

    entry_p prompt     = opt(contxt, OPT_PROMPT),
            help       = opt(contxt, OPT_HELP),
            source     = opt(contxt, OPT_SOURCE),
            dest       = opt(contxt, OPT_DEST),
            newname    = opt(contxt, OPT_NEWNAME),
            choices    = opt(contxt, OPT_CHOICES),
            all        = opt(contxt, OPT_ALL),
            pattern    = opt(contxt, OPT_PATTERN),
            infos      = opt(contxt, OPT_INFOS),
            confirm    = opt(contxt, OPT_CONFIRM),
            safe       = opt(contxt, OPT_SAFE),
            fonts      = opt(contxt, OPT_FONTS),
            back       = opt(contxt, OPT_BACK),
            nofail     = opt(contxt, OPT_NOFAIL),
            files      = opt(contxt, OPT_FILES);

    // The (pattern) (choices) and (all) options are mutually exclusive.
    if((pattern && (choices || all)) || (choices && (pattern || all)) ||
       (all && (choices || pattern)))
    {
        ERR(ERR_OPTION_MUTEX, "pattern/choices/all");
        R_EST;
    }

    // The (fail) (nofail) and (oknodelete) options may be combined. Like in
    // the CBM installer, (nofail) wins over (fail).

    // We need a source and a destination dir.
    if(!source || !dest)
    {
        ERR(ERR_MISSING_OPTION, source ? "dest" : "source");
        R_EST;
    }

    const char *src = str(source), *dst = str(dest),
               *nnm = newname ? str(newname) : NULL;

    // Like the CBM installer, stop if working out an option failed, such as
    // too many values, (dest "a" "b"), or (dest (tackon "a")).
    if(DID_ERR)
    {
        R_EST;
    }

    // If source is a directory (all)/(choices)/(pattern) are needed.
    int32_t stp = h_exists(src);

    if(stp == LG_DIR && !all && !choices && !pattern)
    {
        ERR(ERR_MISSING_OPTION, "all/choices/pattern");
        R_EST;
    }

    // A non safe operation in pretend mode always succeeds, once its source
    // is there: like the CBM installer 44.10, a dry run stops at a missing
    // source as a real one does (see h_filetree), after asking for its
    // volume if that's missing.
    if(get_num(contxt, "@pretend") && !safe)
    {
        if(stp == LG_NONE && !nofail)
        {
            ERR(ERR_NO_SUCH_FILE_OR_DIR, src);
        }

        R_STR(DBG_ALLOC(strdup(dst)));
    }

    // Does the destination already exist? This is the only call on it that
    // may ask for a missing volume.
    bool dex = h_exists(dst) == LG_DIR,
         gone = !dex && h_vol_gone(dst);

    #if !defined(AMIGA)
    // Allow overwriting (ignore volumes), keeping the other bits. Not on an
    // Amiga: the CBM installer leaves the protection bits of the destination
    // as they are (0x596e; 44.10 0x13c0), and SetProtection() there cleared
    // its archive bit and the rest on every call.
    struct stat dst_st;
    size_t dln = strlen(dst);

    if(dex && dln && dst[dln - 1] != ':' && !stat(dst, &dst_st))
    {
        (void) chmod(dst, (dst_st.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO)) |
                          POSIX_RWX_MASK);
    }
    #endif

    // The real path of the destination, see h_dest_real.
    char *rdst = h_dest_real(contxt, dst);

    if(!rdst && PANIC(contxt))
    {
        R_STR(DBG_ALLOC(strdup(dst)));
    }

    // Traverse source directory and create destination strings.
    pnode_p tree = h_filetree(contxt, src, src, rdst, files, fonts, choices,
                              pattern, infos, 0);
    if(!tree)
    {
        // I/O error or out of memory. Status set by h_filetree. The CBM
        // installer always returns (dest).
        free(rdst);
        R_STR(DBG_ALLOC(strdup(dst)));
    }

    // Like the CBM installer (0x596e), (all) without (confirm) copies the
    // source as a whole: (noposition) resets nothing.
    for(pnode_p all_cur = tree; all && !confirm && all_cur;
        all_cur = all_cur->next)
    {
        all_cur->pos = POS_NONE;
    }

    // Start from the top.
    pnode_p cur = tree;

    // Replace file name if single file and the 'newname' option is set
    if(newname && cur->next && cur->type == LG_DIR &&
       cur->next->type == LG_FILE && !cur->next->next)
    {
        free(cur->next->copy);
        cur->next->copy = DBG_ALLOC(h_dest_tackon(contxt, rdst, nnm));
    }

    // Not needed anymore, the tree has its own copies.
    free(rdst);

    // Initialize GUI, set up file lists, events, and so on.
    inp_t grc = ui_copyfiles_start(prompt ? str(prompt) : NULL, confirm ?
                                    str(help) : NULL, cur, confirm != false,
                                    back != false);

    // Start copy unless skip / abort / back.
    if(grc == G_TRUE)
    {
        // Set if the destination can't be made: then nothing of the tree
        // exists, and its drawers get no comments or protection bits.
        bool nodest = false;

        // Like the CBM installer (0x5172 in 0x52c8 and 0x59da), the
        // destination is made, with its icon, when the first entry is copied:
        // if nothing is copied, nothing is made. (all) without (confirm)
        // makes it first (0x596e).
        bool made = false;

        // A drawer of the list, logged once all in it is copied: like the
        // CBM installer, as one line, not a line for each file (#274).
        const struct pnode_t *top = NULL;

        // Like the CBM installer, (all) without (confirm) copies a drawer as
        // a whole, and logs that as one line (44.10, the test machine).
        bool whole = all && !confirm && stp == LG_DIR;

        for(pnode_p ent = tree; whole && ent; ent = ent->next)
        {
            ent->top = false;
        }

        // The bits of a new file there are found anew, see h_newprm.
        h_newprm.on = true;
        h_newprm.known = false;

        // One buffer to copy all the files through, not one for each: a copy
        // of many files on a machine with little memory shouldn't take and
        // give back 64 KB for every one of them.
        size_t len = 0;
        char *buf = h_copybuf_new(&len);

        if(!buf && PANIC(contxt))
        {
            // Out of memory.
            grc = G_ERR;
        }

        // For all files / dirs in list, copy / create.
        for(; cur && grc == G_TRUE; cur = cur->next)
        {
            // The drawer before it is done.
            if(top && cur->top)
            {
                h_log(contxt, tr(S_CPYD), top->name, top->copy);
                top = NULL;
            }

            // Make the destination first. Only it gets a default drawer icon,
            // like in the CBM installer; subdirectories get the icons they
            // have. The icon of an existing destination is named after the
            // destination as given, not its real path, without a trailing
            // '/' (h_dest_icon()).
            if(!made && (cur == tree ? all && !confirm : cur->type != LG_NONE))
            {
                made = true;

                if(gone || !h_makedir_dest(contxt, dex ? dst : tree->copy,
                                           &tree->fresh))
                {
                    // Like the CBM installer, skip the copy without a word if
                    // the destination can't be made and (nofail) is set, e.g.
                    // when its volume is missing.
                    if(nofail)
                    {
                        h_log(contxt, tr(S_NCPY), src, dst);
                    }
                    else
                    {
                        ERR(ERR_WRITE_DIR, dst);
                    }

                    // Like the CBM installer, which ends the copy when the
                    // destination can't be made (0x5172 in 0x52c8 and 0x59da),
                    // touch nothing of the tree, with or without (nofail).
                    // Setting comments and protection bits on drawers that
                    // were never made asked for a missing volume once per
                    // call (dCN_MT20, FAME:Doors).
                    nodest = true;
                    grc = G_FALSE;
                    break;
                }
            }

            // Copy file / create dir / skip if non existing. The destination
            // itself is made above.
            if(cur == tree)
            {
                continue;
            }

            if(cur->type == LG_FILE)
            {
                grc = h_copyfile_with(contxt, cur->name, cur->copy,
                                      back != false, false,
                                      cur->pos == POS_WITH, cur, buf, len);

                // The icon of a drawer copied on its own loses its position
                // with (noposition) too, like in the CBM installer.
                if(grc == G_TRUE && cur->pos == POS_SELF &&
                   opt(contxt, OPT_NOPOSITION))
                {
                    grc = h_copyfile_reset(contxt, cur->copy);
                }
            }
            else if(cur->type == LG_DIR && !h_makedir_path(cur->copy,
                                                           &cur->fresh))
            {
                ERR(ERR_WRITE_DIR, cur->copy);
                grc = G_FALSE;
            }
            else if(cur->type == LG_DIR && cur->top)
            {
                // Logged when what's in it is copied, see above.
                top = cur;
            }
            else if(cur->type == LG_NONE && choices &&
                    h_exists(cur->name) == LG_NONE)
            {
                // A missing (choices) entry. Entries left out by the
                // directory scan are in the list too, but they exist.
                ERR(ERR_NO_SUCH_FILE_OR_DIR, cur->name);
                grc = G_FALSE;
            }
        }

        // Done copying.
        free(buf);

        // The last drawer of the list is done too.
        if(top && grc == G_TRUE)
        {
            h_log(contxt, tr(S_CPYD), top->name, top->copy);
        }

        // Or the whole source.
        if(whole && made && !nodest && grc == G_TRUE)
        {
            h_log(contxt, tr(S_CPYC), src, dst);
        }

        // Preserve comments and permissions of directories. Permissions needs
        // to be set after all files are copied / directories are created, or
        // else we could make the copy fail by disabling write permissions.
        if(made && !nodest)
        {
            h_preserve_metainfo(contxt, tree);
        }

        h_newprm.on = false;
    }

    // GUI and event teardown.
    ui_copyfiles_end();

    // Back return value.
    entry_p bck = NULL;

    // FIXME
    if(grc != G_TRUE)
    {
        // Is the back option available?
        if(back)
        {
            // On abort execute.
            if(grc == G_ABORT)
            {
                bck = resolve(back);
            }
        }

        // Abort halts. Back runs the body of (back) instead, and the script
        // goes on, as in the CBM installer 44.10 (issue #348).
        if((grc == G_ABORT && !bck) || grc == G_EXIT)
        {
            HALT;
        }
    }

    cur = tree;

    // Free list of files / dirs.
    while(cur)
    {
        tree = cur;
        free(cur->name);
        free(cur->copy);
        cur = cur->next;
        free(tree);
    }

    // Return resolved (back) if it exists.
    if(bck)
    {
        return bck;
    }

    // Success or failure. The CBM installer always returns (dest).
    R_STR(DBG_ALLOC(strdup(dst)));
}

//------------------------------------------------------------------------------
// Name:        h_copylib_known_none
// Description: Prompt and copy without overwriting anything. Source version is
//              known, or unknown (LG_NOVER or 0). Options must be validated
//              before calling this function. Used by h_copylib_none.
//
// Prompt example:
//
// Version to install: 12.3
// There is no currently installed version
//
// Input:       entry_p contxt:     The execution context.
//              const char *src:    Source file.
//              const char *dst:    Destination file.
//              int32_t ver:        Source version.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copylib_known_none(entry_p contxt, const char *src,
    const char *dst,
                                  int32_t ver)
{
    // Unknown version (none found, or 0).
    if(ver == LG_NOVER || !ver)
    {
        if(!h_confirm(contxt, "", "%s\n\n%s: %s\n%s\n\n%s: %s",
           str(opt(contxt, OPT_PROMPT)), tr(S_VINS), tr(S_VUNK), tr(S_NINS),
           tr(S_DDRW), str(opt(contxt, OPT_DEST))))
        {
            // No confirmation.
            return G_FALSE;
        }
    }
    else
    {
        // Major and minor version.
        int32_t maj = ver >> 16, min = ver & 0xffff;

        if(!h_confirm(contxt, "", "%s\n\n%s: %d.%d\n%s\n\n%s: %s",
           str(opt(contxt, OPT_PROMPT)), tr(S_VINS), maj, min, tr(S_NINS),
           tr(S_DDRW), str(opt(contxt, OPT_DEST))))
        {
            // No confirmation.
            return G_FALSE;
        }
    }

    // User confirmed. Go ahead and copy file.
    return h_copyfile(contxt, src, dst, false, true, true, NULL);
}

//------------------------------------------------------------------------------
// Name:        h_copylib_none
// Description: Prompt and copy without overwriting anything, whether the
//              source version is known or not. Options must be validated
//              before calling this function.
//
// Input:       entry_p contxt:     The execution context.
//              const char *src:    Source file.
//              const char *dst:    Destination file.
//              bool dfile:         The destination, (dest), is a file.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copylib_none(entry_p contxt, const char *src, const char *dst,
                            bool dfile)
{
    // Get source file version.
    int32_t ver = h_getversion_file(src);

    // A (dest) that is a file holds nothing, so the version installed there
    // is 0 in the CBM installer 44.10 (0x1175e), and a file of unknown
    // version, also 0 there, isn't newer: nothing is done and nothing is
    // asked (the user, 2026-12-20, #182: "It should do the same as 44.10").
    // A file with a version goes on to the copy, which fails (#165).
    if(dfile && (ver == LG_NOVER || !ver))
    {
        return G_FALSE;
    }

    // With nothing installed, a file of unknown version is copied too (the
    // user, 2026-12-20, issue #171: "Copy versionless when destination is
    // missing"). The CBM installer 44.10 counts an unknown version as 0, the
    // version of a missing file, and copies only now and then, when its
    // version reader returns something else (#83).
    if(!opt(contxt, OPT_CONFIRM))
    {
        // No confirmation needed.
        return h_copyfile(contxt, src, dst, false, true, true, NULL);
    }

    // Source version is known, or unknown.
    return h_copylib_known_none(contxt, src, dst, ver);
}

//------------------------------------------------------------------------------
// Name:        h_copylib_unknown_known
// Description: Prompt and copy with file overwrite. Destination version is
//              known but source version is unknown. Options must be validated
//              before calling this function.
//
// Prompt example:
//
// Version to install: Unknown version
// Version currently installed: 12.3
//
// Input:       entry_p contxt:     The execution context.
//              const char *src:    Source file.
//              const char *dst:    Destination file.
//              int32_t ver:        Destination file version.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copylib_unknown_known(entry_p contxt, const char *src,
    const char *dst,
                                     int32_t ver)
{
    // Destination major and minor version.
    int32_t maj = ver >> 16, min = ver & 0xffff;

    if(!h_confirm(contxt, "", "%s\n\n%s: %s\n%s: %d.%d\n\n%s: %s",
       str(opt(contxt, OPT_PROMPT)), tr(S_VINS), tr(S_VUNK), tr(S_VCUR),
       maj, min, tr(S_DDRW), str(opt(contxt, OPT_DEST))))
    {
        // No confirmation.
        return G_FALSE;
    }

    // User confirmed. Go ahead and copy file.
    return h_copyfile(contxt, src, dst, false, true, true, NULL);
}

//------------------------------------------------------------------------------
// Name:        h_copylib_ask_unknown
// Description: Ask whether to install a file of a known version where the
//              installed one's version is unknown. Options must be validated
//              before calling this function.
//
// Prompt example:
//
// Version to install: 12.3
// Version currently installed: Unknown version
//
// Input:       entry_p contxt:     The execution context.
//              int32_t ver:        Source file version.
// Return:      bool:               true if confirmed, false otherwise.
//------------------------------------------------------------------------------
static bool h_copylib_ask_unknown(entry_p contxt, int32_t ver)
{
    // Source major and minor version.
    int32_t maj = ver >> 16, min = ver & 0xffff;

    return h_confirm(contxt, "", "%s\n\n%s: %d.%d\n%s: %s\n\n%s: %s",
           str(opt(contxt, OPT_PROMPT)), tr(S_VINS), maj, min, tr(S_VCUR),
           tr(S_VUNK), tr(S_DDRW), str(opt(contxt, OPT_DEST)));
}

//------------------------------------------------------------------------------
// Name:        h_copylib_known_unknown
// Description: Prompt and copy with file overwrite. Source version is known but
//              destination version is unknown. Options must be validated before
//              calling this function.
//
// Prompt example:
//
// Version to install: 12.3
// Version currently installed: Unknown version
//
// Input:       entry_p contxt:     The execution context.
//              const char *src:          Source file.
//              const char *dst:          Destination file.
//              int32_t ver:        Source file version.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copylib_known_unknown(entry_p contxt, const char *src,
    const char *dst, int32_t ver)
{
    // Copy the file if the user confirms.
    return h_copylib_ask_unknown(contxt, ver) ?
           h_copyfile(contxt, src, dst, false, true, true, NULL) : G_FALSE;
}

//------------------------------------------------------------------------------
// Name:        h_copylib_dir
// Description: n_copylib helper: the destination has a drawer of the file's
//              name. Like the CBM installer 44.10, the drawer counts as an
//              installed file without a version, 0. A file with a version is
//              newer, so it is copied (with (confirm), after asking as for a
//              file of unknown version): the icon first with (infos), then
//              the file, which can't be written over the drawer. That stops
//              the script unless (optional "nofail"), as "Couldn't copy
//              file" does in 44.10 (the user, 2026-12-21, #191: "Fail like
//              44.10"). A file without a version isn't newer: nothing is
//              done.
// Input:       entry_p contxt:     The execution context.
//              const char *src:    Source file.
//              const char *dst:    Destination, a drawer.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copylib_dir(entry_p contxt, const char *src, const char *dst)
{
    // Get source file version.
    int32_t ver = h_getversion_file(src);

    if(ver == LG_NOVER || !ver)
    {
        // Not newer than the drawer's 0.
        return G_FALSE;
    }

    if(opt(contxt, OPT_CONFIRM) && !h_copylib_ask_unknown(contxt, ver))
    {
        // No confirmation.
        return G_FALSE;
    }

    if(opt(contxt, OPT_INFOS))
    {
        // The icon, if there is one, goes first, as in 44.10.
        size_t isz = strlen(src) + sizeof(".info"),
               csz = strlen(dst) + sizeof(".info");
        char *icon = DBG_ALLOC(malloc(isz)), *copy = DBG_ALLOC(malloc(csz));

        if((!icon || !copy) && PANIC(contxt))
        {
            free(icon);
            free(copy);
            return G_ERR;
        }

        snprintf(icon, isz, "%s.info", src);
        snprintf(copy, csz, "%s.info", dst);

        inp_t grc = h_exists(icon) == LG_FILE ?
                    h_copyfile(contxt, icon, copy, false, true, false, NULL) :
                    G_TRUE;

        // Reset icon position?
        if(grc == G_TRUE && h_exists(icon) == LG_FILE &&
           opt(contxt, OPT_NOPOSITION))
        {
            grc = h_copyfile_reset(contxt, copy);
        }

        free(icon);
        free(copy);

        if(grc != G_TRUE)
        {
            return grc;
        }
    }

    // The copy, which fails: the destination is a drawer.
    return h_copyfile(contxt, src, dst, false, true, true, NULL);
}

//------------------------------------------------------------------------------
// Name:        h_copylib_known_known
// Description: Prompt and copy with file overwrite. Source and destination
//              versions are known. Options must be validated before calling
//              this function.
//
// Prompt example:
//
// Version to install: 12.3
// Version currently installed: 45.6
//
// Input:       entry_p contxt:     The execution context.
//              const char *src:    Source file.
//              const char *dst:    Destination file.
//              int32_t old:        Source file version.
//              int32_t new:        Destination file version.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copylib_known_known(entry_p contxt, const char *src,
    const char *dst,
                                   int32_t old, int32_t new)
{
    // Source and destination files major and minor versions.
    int32_t nmj = new >> 16, nmn = new & 0xffff, omj = old >> 16,
            omn = old & 0xffff;

    if(!h_confirm(contxt, "", "%s\n\n%s: %d.%d\n%s: %d.%d\n\n%s: %s",
       str(opt(contxt, OPT_PROMPT)), tr(S_VINS), nmj, nmn, tr(S_VCUR), omj, omn,
       tr(S_DDRW), str(opt(contxt, OPT_DEST))))
    {
        // No confirmation.
        return G_FALSE;
    }

    // User confirmed. Go ahead and copy file.
    return h_copyfile(contxt, src, dst, false, true, true, NULL);
}

//------------------------------------------------------------------------------
// Name:        h_copylib_file
// Description: Copy with file overwrite. Used by n_copylib. Options must be
//              validated before calling this function. If necessary user will
//              be prompted for confirmation.
// Input:       entry_p contxt:     The execution context.
//              const char *src:    Source file.
//              const char *dst:    Destination file.
//              int32_t ver:        Source file version.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
static inp_t h_copylib_file(entry_p contxt, const char *src,
    const char *dst)
{
    // Get version of source and destination file.
    int32_t old = h_getversion_file(dst), new = h_getversion_file(src),
    // Like the CBM installer, count unknown versions as 0.
            onm = old == LG_NOVER ? 0 : old, nnm = new == LG_NOVER ? 0 : new;

    if(nnm == onm)
    {
        // Same version, or both unknown. Nothing to do, and nothing to ask.
        return G_FALSE;
    }

    if(!opt(contxt, OPT_CONFIRM))
    {
        // No confirmation. Copy file if it's newer than the destination.
        return nnm > onm ?
               h_copyfile(contxt, src, dst, false, true, true, NULL) : G_FALSE;
    }

    if(new == LG_NOVER)
    {
        // Destination version is known, source version is not.
        return h_copylib_unknown_known(contxt, src, dst, old);
    }

    if(old == LG_NOVER)
    {
        // Source version is known, destination version is not.
        return h_copylib_known_unknown(contxt, src, dst, new);
    }

    // Source and destination versions are known but differ.
    return h_copylib_known_known(contxt, src, dst, old, new);
}

//------------------------------------------------------------------------------
// (copylib (prompt..) (help..) (source..) (dest..) (newname..) (infos)
//     (confirm) (safe) (optional <option> <option> ...) (delopts <option>
//     <option> ...) (nogauge))
//
//     install a library if newer version
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_copylib(entry_p contxt)
{
    // One or more arguments / options.
    C_SANE(1, contxt);

    entry_p prompt     = opt(contxt, OPT_PROMPT),
            help       = opt(contxt, OPT_HELP),
            source     = opt(contxt, OPT_SOURCE),
            dest       = opt(contxt, OPT_DEST);

    // The (fail) (nofail) and (oknodelete) options may be combined, like in
    // the CBM installer.

    // We always need a prompt and help since trying to overwrite new files
    // with older ones will force a confirm if we're in expert mode. In sloppy
    // mode we'll always have them, but they will be empty if not provided. This
    // is how the CBM installer behaves, despite what the documentation says.
    if(!source || !dest || !prompt || !help)
    {
        ERR(ERR_MISSING_OPTION, source ? dest ? prompt ? "help" : "prompt" :
                                                         "dest" : "source");
        R_NUM(LG_FALSE);
    }

    entry_p newname = opt(contxt, OPT_NEWNAME);
    const char *src = str(source), *dst = str(dest),
               *nnm = newname ? str(newname) : NULL;

    // Like the CBM installer, stop if working out an option failed, such as
    // too many values, (dest "a" "b"), or (dest (tackon "a")).
    if(DID_ERR)
    {
        R_NUM(LG_FALSE);
    }

    // Does the source file exist?
    int32_t stp = h_exists(src);

    if(stp == LG_NONE)
    {
        // A missing source is an error, (optional "nofail") or not, like in
        // the CBM installer ("Can't open file").
        ERR(ERR_NO_SUCH_FILE_OR_DIR, src);
        R_NUM(LG_FALSE);
    }

    if(stp != LG_FILE)
    {
        // Only fail if we're in 'strict' mode.
        if(get_num(contxt, "@strict"))
        {
            ERR(ERR_NOT_A_FILE, src);
        }

        // Fail silently.
        R_NUM(LG_FALSE);
    }

    // Destination type.
    int32_t type = h_exists(dst);
    bool dfile = type == LG_FILE;

    // A non safe operation in pretend mode always succeeds.
    if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
    {
        R_NUM(LG_TRUE);
    }

    // Destination must be a directory in strict mode.
    if(type == LG_FILE && get_num(contxt, "@strict"))
    {
        ERR(ERR_NOT_A_DIR, dst);
        R_NUM(LG_FALSE);
    }

    // Otherwise, like the CBM installer 44.10, a destination that is a file
    // is not a reason to stop here (0x11830: it's locked as if a drawer, and
    // nothing is installed in it). With no version to install there's
    // nothing to do (h_copylib_none); otherwise the copy into it below
    // fails, and stops the script unless (optional "nofail"): "Couldn't
    // copy file" in 44.10.

    // The real path of the destination, see h_dest_real. Like in the CBM
    // installer, the version of the old file is the one in that directory.
    char *rdst = h_dest_real(contxt, dst);

    if(!rdst && PANIC(contxt))
    {
        R_NUM(LG_FALSE);
    }

    if(type == LG_NONE)
    {
        // Clang scan-build dead code false positive.
        #ifndef __clang_analyzer__
        // Create non-existing directory. If its volume is missing, the
        // h_exists() above has asked for it already.
        if(h_vol_gone(dst) || !h_makedir_path(rdst, NULL))
        {
            // Permission problems.
            ERR(ERR_WRITE_DIR, dst);
            free(rdst);
            R_NUM(LG_FALSE);
        }
        #endif
        // Log the success.
        h_log(contxt, tr(S_CRTD), dst);
    }

    // Destination file, old name and new path or new name and new path.
    char *name = DBG_ALLOC(h_dest_tackon(contxt, rdst, nnm ? nnm :
                                         h_fileonly(contxt, src)));

    free(rdst);

    if(!name && PANIC(contxt))
    {
        R_NUM(LG_FALSE);
    }

    // Get 'name' type info.
    type = h_exists(name);

    // There is no way to abort a file copy, but we need to handle the GUI
    // return values anyway.
    inp_t grc = G_FALSE;

    // Are we overwriting anything?
    if(type == LG_NONE)
    {
        // No we're not overwriting anything.
        grc = h_copylib_none(contxt, src, name, dfile);
    }
    else
    // It's a file.
    if(type == LG_FILE)
    {
        grc = h_copylib_file(contxt, src, name);
    }
    // It's a dir: the copy fails, as in 44.10 (#191).
    else
    {
        grc = h_copylib_dir(contxt, src, name);
    }

    // Free memory allocated by h_tackon.
    free(name);

    // Translate return code.
    R_NUM((grc == G_TRUE) ? LG_TRUE : LG_FALSE);
}

//------------------------------------------------------------------------------
// Name:        h_delete_info
// Description: Delete .info file. Helper used by h_delete_file.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   File whose .info to delete.
// Return:      int32_t:            LG_TRUE / LG_FALSE.
//------------------------------------------------------------------------------
static int32_t h_delete_info(entry_p contxt, const char *file)
{
    // Do we have an .info file?
    const char *info = h_suffix(file, "info");

    if(h_exists(info) == LG_FILE)
    {
        // Set write permission and delete file.
        mode_t perm = POSIX_WRITE_MASK;

        if(DBG_ZERO(chmod(info, perm)) || DBG_ZERO(remove(info)))
        {
            ERR(ERR_DELETE_FILE, info);
            return LG_FALSE;
        }

        // The info file has been deleted.
        h_log(contxt, tr(S_DLTD), info);
    }

    // Succeed if .info deleted or non existent.
    return LG_TRUE;
}

//------------------------------------------------------------------------------
// Name:        h_delete_perm
// Description: Check for file / dir delete permission.
// Input:       const char *name:   File / dir to check.
// Return:      bool:               'true' if deletable, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_delete_perm(const char *name)
{
    #if defined(AMIGA)
    struct FileInfoBlock *fib = (struct FileInfoBlock *)
           AllocDosObject(DOS_FIB, NULL);

    // Exit on OOM.
    LG_ASSERT(fib, false);

    // Attempt to lock file or directory.
    BPTR lock = (BPTR) Lock(name, ACCESS_READ);
    bool perm = false;

    // Get information from lock.
    if(lock && Examine(lock, fib))
    {
        perm = (fib->fib_Protection & FIBF_DELETE) == 0 &&
               (fib->fib_Protection & FIBF_WRITE) == 0;
    }

    // Release lock and free info block.
    UnLock(lock);
    FreeDosObject(DOS_FIB, fib);

    return perm;
    #else
    // Proper delete protection doesn't exist on non Amigas.
    return DBG_ZERO(access(name, W_OK)) == 0;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_delete_file
// Description: Delete file. Helper used by n_delete.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   File to delete.
// Return:      int32_t:            LG_TRUE / LG_FALSE.
//------------------------------------------------------------------------------
static int32_t h_delete_file(entry_p contxt, const char *file)
{
    // Validate input.
    LG_ASSERT(file, LG_FALSE);

    // If (force) is used, give permissions so that delete can succeed.
    if(opt(contxt, OPT_FORCE))
    {
        (void) chmod(file, POSIX_RWX_MASK);
    }
    else
    {
        if(!h_delete_perm(file))
        {
            if(!opt(contxt, OPT_ASKUSER))
            {
                // Fail silently just like the original.
                return LG_FALSE;
            }

            // Ask for confirmation if we're not running in novice mode.
            if(get_level(contxt) != LG_NOVICE &&
               h_confirm(contxt, "", tr(S_DWRT), file))
            {
                // Give permissions so that delete can succeed.
                (void) chmod(file, POSIX_RWX_MASK);
            }
            else
            {
                // Halt is set by h_confirm. Skip will result in nothing.
                return LG_FALSE;
            }
        }
    }

    if(remove(file))
    {
        // Could not delete file.
        ERR(ERR_DELETE_FILE, file);
        return LG_FALSE;
    }

    // The file has been deleted.
    h_log(contxt, tr(S_DLTD), file);

    // Delete .info file or LG_TRUE.
    return opt(contxt, OPT_INFOS) ? h_delete_info(contxt, file) : LG_TRUE;
}

//------------------------------------------------------------------------------
// Name:        h_delete_dir
// Description: Delete directory. Helper used by n_delete.
// Input:       entry_p contxt:     The execution context.
//              const char *name:   Directory to delete.
// Return:      int32_t:            LG_TRUE / LG_FALSE.
//------------------------------------------------------------------------------
static int32_t h_delete_dir(entry_p contxt, const char *name)
{
    // Validate input.
    LG_ASSERT(name, LG_FALSE);

    if(!opt(contxt, OPT_FORCE) && !h_delete_perm(name))
    {
        // Do we need to ask for confirmation?
        if(!opt(contxt, OPT_ASKUSER))
        {
            // Exit silently.
            return LG_FALSE;
        }

        // Ask for confirmation if we're not running in novice mode.
        if(get_level(contxt) == LG_NOVICE ||
           !h_confirm(contxt, "", tr(S_DWRD), name))
        {
            // Halt will be set by h_confirm. Skip will result in nothing.
            return LG_FALSE;
        }
    }

    // Give permissions so that delete can succeed. No need to check the return
    // value since errors will be caught below.
    (void) chmod(name, POSIX_RWX_MASK);

    if(DBG_ZERO(rmdir(name)))
    {
        if(!opt(contxt, OPT_ALL))
        {
            // Fail silently.
            return LG_FALSE;
        }

        DIR *dir = DBG_DOPEN(opendir(name));

        // Permission to read?
        if(dir)
        {
            const struct dirent *entry = DBG_ADDR(readdir(dir));

            // Find all files in the directory.
            while(entry)
            {
                // Create full path.
                char *path = DBG_ALLOC(h_tackon(contxt, name, entry->d_name));

                // Is it a file?
                if(path && h_exists(path) == LG_FILE)
                {
                    // Delete it.
                    (void) h_delete_file(contxt, path);
                }

                // Free full path.
                free(path);

                // Get next entry.
                entry = DBG_ADDR(readdir(dir));
            }

            // Restart from the beginning.
            rewinddir(dir);
            entry = DBG_ADDR(readdir(dir));

            // Find all subdirectories in the directory.
            while(entry)
            {
                if(h_dir_special(entry->d_name))
                {
                    // Get next entry.
                    entry = DBG_ADDR(readdir(dir));
                    continue;
                }

                // Create full path.
                char *path = DBG_ALLOC(h_tackon(contxt, name, entry->d_name));

                // Is it a directory?
                if(path && h_exists(path) == LG_DIR)
                {
                    // Recur into subdirectory.
                    (void) h_delete_dir(contxt, path);
                }

                // Free full path.
                free(path);

                // Get next entry.
                entry = DBG_ADDR(readdir(dir));
            }

            // Close the (by now, hopefully) empty dir.
            h_dclose(&dir);
        }

        if(DBG_ZERO(rmdir(name)))
        {
            // Fail silently.
            return LG_FALSE;
        }
    }

    // Delete the icon as well?
    if(!opt(contxt, OPT_INFOS))
    {
        // No, we're done.
        return LG_TRUE;
    }

    // Info = file + .info.
    snprintf(buf_get(B_KEY), buf_len(), "%s.info", name);
    const char *info = buf_put(B_KEY);

    // We're done if there's no icon.
    if(h_exists(info) != LG_FILE)
    {
        return LG_TRUE;
    }

    // Set permissions so that delete can succeed.
    (void) chmod(info, POSIX_RWX_MASK);

    // Delete the info file.
    if(!DBG_ZERO(remove(info)))
    {
        h_log(contxt, tr(S_DLTD), info);
        return LG_TRUE;
    }

    // Fail silently.
    return LG_FALSE;
}

//------------------------------------------------------------------------------
// Name:        h_delete_pattern
// Description: Delete file / dir matching pattern. Helper used by n_delete.
// Input:       entry_p contxt:     The execution context.
//              const char *pat:    Pattern.
// Return:      int32_t:            LG_TRUE / LG_FALSE.
//------------------------------------------------------------------------------
static int32_t h_delete_pattern(entry_p contxt, const char *pat)
{
    // Validate input.
    LG_ASSERT(contxt && pat, LG_FALSE);

    // Pattern matching is only done on Amiga systems in non test mode.
    #if defined(AMIGA) && !defined(LG_TEST)
    struct AnchorPath *apt = calloc(1, sizeof(struct AnchorPath) + PATH_MAX);

    // Exit on OOM.
    LG_ASSERT(apt, LG_FALSE);

    apt->ap_Strlen = PATH_MAX;
    bool done = true;

    // For all matches, invoke the appropriate function for deletion.
    for(int err = MatchFirst(pat, apt); !err; err = MatchNext(apt))
    {
        // ST_FILE (-3) ST_LINKFILE (-4)
        if(apt->ap_Info.fib_DirEntryType < 0)
        {
            if(!h_delete_file(contxt, apt->ap_Buf))
            {
                // Break out on trouble / user abort.
                done = false;
                break;
            }
        }
        else
        // ST_ROOT (1) ST_USERDIR (2) ST_SOFTLINK (3) ST_LINKDIR (4)
        if(apt->ap_Info.fib_DirEntryType > 0)
        {
            if(!h_delete_dir(contxt, apt->ap_Buf))
            {
                // Break out on trouble / user abort.
                done = false;
                break;
            }
        }
    }

    // Free all resources.
    MatchEnd(apt);
    free(apt);

    // Like the CBM installer (0x176e4), only a match that can't be deleted
    // is a failure. A MatchFirst() / MatchNext() error, e.g. a pattern in a
    // drawer that doesn't exist, means that there's nothing (more) to delete.
    if(done)
    {
        return LG_TRUE;
    }

    // Breaks will take us here.
    ERR(ERR_DELETE_FILE, pat);
    return LG_FALSE;
    #else
    // On non Amiga systems this is a stub.
    return LG_TRUE;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_delete
// Description: Delete file / dir.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   The file / dir.
// Return:      int32_t:            LG_TRUE / LG_FALSE / ERR_PANIC.
//------------------------------------------------------------------------------
static int32_t h_delete(entry_p contxt, const char *file)
{
    switch(h_exists(file))
    {
        case LG_NONE:
            h_log(contxt, tr(S_NSFL), file);
            return LG_FALSE;

        case LG_FILE:
            return h_delete_file(contxt, file);

        case LG_DIR:
            return h_delete_dir(contxt, file);

        default:
            return PANIC(contxt);
    }
}

//------------------------------------------------------------------------------
// (delete file (help..) (prompt..) (confirm..)
//     (infos) (optional <option> <option> ...) (all)
//     (delopts <option> <option> ...) (safe))
//
//     delete file
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_delete(entry_p contxt)
{
    // One argument and options.
    C_SANE(1, contxt);
    int32_t status = LG_TRUE;

    // Delete all files leading up to the first option
    for(size_t ndx = 1; NOT_ERR && exists(C_ARG(ndx)) &&
        C_ARG(ndx)->type != OPTION; ndx++)
    {
        const char *file = str(C_ARG(ndx));

        #if defined(AMIGA) && !defined(LG_TEST)
        int wild = ParsePatternNoCase(file, buf_raw(), buf_len());
        #else
        // No patterns on other systems.
        int wild = 0;
        #endif

        // 0 == no pattern, 1 == pattern, -1 == buffer overflow.
        if(wild < 0)
        {
            ERR(ERR_OVERFLOW, file);
            R_NUM(LG_FALSE);
        }

        // Return on abort or if the user doesn't confirm when (confirm) is set.
        if(opt(contxt, OPT_CONFIRM) && !h_confirm(contxt,
           str(opt(contxt, OPT_HELP)), "%s", str(opt(contxt, OPT_PROMPT))))
        {
            R_NUM(LG_FALSE);
        }

        // Succeed immediately if non-safe in pretend mode.
        if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
        {
            R_NUM(LG_TRUE);
        }

        // Delete verbatim or matching files.
        status = wild ? h_delete_pattern(contxt, file) :
                        h_delete(contxt, file);
    }

    // Success or failure.
    R_NUM(status);
}

//------------------------------------------------------------------------------
// (exists <filename> (noreq))
//     0 if no, 1 if file, 2 if dir
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_exists(entry_p contxt)
{
    // One argument and option.
    C_SANE(1, contxt);

    // Suppress volume requester. Despite what the CBM documentation says,
    // requesters are always suppressed. Let's follow the documentation in
    // strict mode and the implementation in sloppy mode.
    if(!get_num(contxt, "@strict") || opt(contxt, OPT_NOREQ) ||
        opt(contxt, OPT_QUIET))
    {
#if defined(AMIGA)
        struct Process *p = (struct Process *) FindTask(NULL);

        // Save the current window ptr.
        APTR w = p->pr_WindowPtr;

        // Disable auto request.
        p->pr_WindowPtr = (APTR) -1L;
#endif /* AMIGA */

        // Get type (file / dir / 0)
        int32_t res = h_exists(str(C_ARG(1)));

#if defined(AMIGA)
        // Restore auto request.
        p->pr_WindowPtr = w;
#endif /* AMIGA */

        R_NUM(res);
    }

    // Get type (file / dir / 0)
    R_NUM(h_exists(str(C_ARG(1))));
}

//------------------------------------------------------------------------------
// (fileonly <path>)
//     return file part of path (see pathonly)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_fileonly(entry_p contxt)
{
    // One argument and no options.
    C_SANE(1, NULL);

    // Implementation in helper function.
    R_STR(DBG_ALLOC(strdup(h_fileonly(contxt, str(C_ARG(1))))));
}

//------------------------------------------------------------------------------
// Name:        h_foreach_cmp
// Description: Compare two entries of (foreach) as the CBM installer does:
//              files before drawers, then the names, byte by byte as unsigned
//              chars, with a-z taken as A-Z and no other case folding (its
//              compare at 0x185fc).
// Input:       pnode_p one:    An entry with a name.
//              pnode_p two:    Another entry with a name.
// Return:      int:            < 0, 0 or > 0 if one goes before, with or after
//                              two.
//------------------------------------------------------------------------------
static int h_foreach_cmp(pnode_p one, pnode_p two)
{
    #if defined(AMIGA) && !defined(LG_TEST)
    // A negative fib_DirEntryType is a file.
    int dir_one = one->type >= 0, dir_two = two->type >= 0;
    #else
    int dir_one = one->type == LG_DIR, dir_two = two->type == LG_DIR;
    #endif

    if(dir_one != dir_two)
    {
        return dir_one - dir_two;
    }

    const unsigned char *n_one = (const unsigned char *) one->name;
    const unsigned char *n_two = (const unsigned char *) two->name;

    for(;; n_one++, n_two++)
    {
        int c_one = (*n_one >= 'a' && *n_one <= 'z') ? *n_one - ('a' - 'A') :
                    *n_one;
        int c_two = (*n_two >= 'a' && *n_two <= 'z') ? *n_two - ('a' - 'A') :
                    *n_two;

        if(c_one != c_two || !c_one)
        {
            return c_one - c_two;
        }
    }
}

//------------------------------------------------------------------------------
// Name:        h_foreach_sort
// Description: Sort the entries of (foreach) as the CBM installer does. It
//              reads the drawer in the order the filesystem gives, and inserts
//              each entry before the first one that goes after it (0x858c-
//              0x8606, compare h_foreach_cmp), so entries that compare equal
//              keep that order. Entries without a name go last.
// Input:       pnode_p head:   The entries, in the order they were read.
// Return:      pnode_p:        The same entries, sorted.
//------------------------------------------------------------------------------
static pnode_p h_foreach_sort(pnode_p head)
{
    pnode_p out = NULL, nameless = NULL;
    pnode_p *last = &nameless;

    while(head)
    {
        pnode_p cur = head;
        head = head->next;
        cur->next = NULL;

        // Entries without a name are skipped by (foreach); keep them last.
        if(!cur->name)
        {
            *last = cur;
            last = &cur->next;
            continue;
        }

        // Insert before the first entry that goes after this one.
        pnode_p *pos = &out;

        while(*pos && h_foreach_cmp(*pos, cur) <= 0)
        {
            pos = &(*pos)->next;
        }

        cur->next = *pos;
        *pos = cur;
    }

    // Append the entries without a name.
    last = &out;

    while(*last)
    {
        last = &(*last)->next;
    }

    *last = nameless;
    return out;
}

//------------------------------------------------------------------------------
// (foreach <dir> <pattern> <statements>)
//     do for entries in directory
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_foreach(entry_p contxt)
{
    // Three arguments and no options.
    C_SANE(3, NULL);

    // Pattern matching is not done on non-Amiga systems and not in test mode.
    #if defined(AMIGA) && !defined(LG_TEST)
    const char *pt = str(C_ARG(2));
    #endif

    // Open dir and assume failure.
    const char *dname = str(C_ARG(1));
    DIR *dir = DBG_DOPEN(opendir(dname));
    pnode_p top = NULL;
    bool err = true;

    // Permission to read?
    if(dir)
    {
        // Use global buffer.
        char *cwd = buf_raw();
        const struct dirent *ent = DBG_ADDR(readdir(dir));

        // Save current working directory and enter the directory <drawer name>
        if(DBG_ADDR(getcwd(cwd, buf_len())) == cwd && !DBG_ZERO(chdir(dname)))
        {
            // Allocate memory for the start node.
            pnode_p cur;
            top = DBG_ALLOC(calloc(1, sizeof(struct pnode_t)));

            #if defined(AMIGA) && !defined(LG_TEST)
            // This file info block will be used for all files and subdirs.
            struct FileInfoBlock *fib = (struct FileInfoBlock *)
                   AllocDosObject(DOS_FIB, NULL);

            // Use cur as a gatekeeper. If set to NULL, nothing will take place
            // except clean ups.
            cur = fib ? top : NULL;
            #else
            // No pattern matching = no fib.
            cur = top;
            #endif

            // The dir might be empty but that's not an error.
            err = false;

            // Iterate over all entries in dir.
            while(ent && cur && !err)
            {
                // Name of file / dir.
                const char *name = ent->d_name;

                if(!h_dir_special(name))
                {
                    #if defined(AMIGA) && !defined(LG_TEST)
                    // The dir is not empty, we should be able to go all the way
                    // here. Assume failure.
                    err = true;

                    // Lock and get information we need from the current entry.
                    BPTR lock = (BPTR) Lock(name, ACCESS_READ);

                    if(lock)
                    {
                        if(Examine(lock, fib))
                        {
                            // If lock / examine failed cur->name will be NULL.
                            cur->type = fib->fib_DirEntryType;
                            cur->name = DBG_ALLOC(strdup(name));

                            // We're good. PANIC:s will be caught further down.
                            err = false;
                        }

                        UnLock(lock);
                    }
                    #else
                    cur->type = h_exists(name);
                    cur->name = DBG_ALLOC(strdup(name));
                    #endif

                    // Empty name indicates a PANIC if the locking failed.
                    if(!cur->name)
                    {
                        // Reset cur to NULL will generate a PANIC further down.
                        if(!err)
                        {
                            cur = NULL;
                        }

                        // Always bail out.
                        break;
                    }
                }

                // Get next entry.
                ent = DBG_ADDR(readdir(dir));

                // Need to check for cur->name or else the filtering of '.'
                // and '..' would not work, we would get entries without names.
                if(ent && cur->name)
                {
                    cur->next = DBG_ALLOC(calloc(1, sizeof(struct pnode_t)));
                    cur = cur->next;
                }
            }

            #if defined(AMIGA) && !defined(LG_TEST)
            // If dir is empty, fib will be NULL.
            if(fib)
            {
                FreeDosObject(DOS_FIB, fib);
            }
            #endif

            if(!cur && PANIC(contxt))
            {
                err = true;
            }

            // Go back where we started.
            (void) chdir(cwd);
        }

        // Done.
        h_dclose(&dir);
    }

    // Like the CBM installer 44.10, a file rather than a drawer is not an
    // error, but an empty drawer: there is nothing to go through (#197). A
    // missing drawer is an error.
    if(err && !top && h_exists(dname) == LG_FILE)
    {
        err = false;
    }

    if(err)
    {
        // We could end up here for a number of reasons. More details perhaps?
        ERR(ERR_READ_DIR, dname);
    }

    // Like the CBM installer, go through the entries in a fixed order, files
    // before drawers and names without regard to case, not in the order the
    // filesystem lists them (the up-opmui installer).
    top = h_foreach_sort(top);

    // Iterate over the entire list of files / dirs and free entries one by one.
    // If the pattern matches the current entry, set variables and execute what
    // we have in argument 3.
    while(top)
    {
        bool skip = err;
        pnode_p old = top;

        // 'Export' name and type info if we have a name.
        if(top->name)
        {
            #if defined(AMIGA) && !defined(LG_TEST)
            if(!err)
            {
                // Use global buffer.
                char *buf = buf_raw();

                // Parse pattern.
                switch(ParsePatternNoCase(pt, buf, buf_len()))
                {
                    // If we have any wildcards, try to match.
                    case 1:
                        skip = !MatchPatternNoCase(buf, top->name);
                        break;

                    // If no wildcards, do a simple string comparison.
                    case 0:
                        skip = strcmp(top->name, pt);
                        break;

                    // Could not parse pattern.
                    default:
                        err = true;
                }
            }
            #endif

            // We always export, for memory management reasons.
            set_num(contxt, "@each-type", (int32_t) top->type);
            set_str(contxt, "@each-name", top->name);

            if(!skip)
            {
                // Execute the code contained in the third argument.
                (void) invoke(C_ARG(3));
            }
        }

        // Free current entry and proceed with the next.
        top = top->next;
        free(old);
    }

    // Success or failure.
    // Like the CBM installer 44.10, (foreach) has no value of its own: an
    // empty string, whether the body ran or not (#208).
    R_EST;
}

#if defined(AMIGA)
//------------------------------------------------------------------------------
// Name:        h_assign_exists
// Description: Find out if there is an assign of a given name.
// Input:       const char *asn:    The name of the assign, without colon.
// Return:      bool:               'true' if it exists, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_assign_exists(const char *asn)
{
    struct DosList *dl = (struct DosList *) LockDosList(LDF_ASSIGNS | LDF_READ);
    bool res = dl && FindDosEntry(dl, asn, LDF_ASSIGNS);
    UnLockDosList(LDF_ASSIGNS | LDF_READ);
    return res;
}
#endif /* AMIGA */

//------------------------------------------------------------------------------
// (makeassign <assign> [<path>] (safe)) ; note: <assign> doesn't need `:''
//     create an assignment
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_makeassign(entry_p contxt)
{
    // One or more arguments and option.
    C_SANE(1, contxt);

    // Succeed immediately if non-safe in pretend mode.
    if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
    {
        R_NUM(LG_TRUE);
    }

    // The name of the assign.
    const char *asn = str(C_ARG(1));
    int32_t res = LG_FALSE;

    // Are we going to create an assign?
    if(exists(C_ARG(2)) && C_ARG(2)->type != OPTION)
    {
        // The destination.
        const char *dst = str(C_ARG(2));

        // Did we get a lock on the destination?
        bool got = false;

#if defined(AMIGA)
        BPTR lock = (BPTR) Lock(dst, ACCESS_READ);
        if(lock)
        {
            got = true;

            // Create the assign. After this the lock will be owned by the OS.
            if(AssignLock(asn, lock))
            {
                res = LG_TRUE;
            }
            // On failure we own the lock and therefore need to unlock it.
            else
            {
                UnLock(lock);
            }
        }
#else /* !AMIGA */
        // No assigns on other systems: the destination is there, and the
        // assign is made.
        got = true;
        res = LG_TRUE;
#endif /* AMIGA */

        // Log the outcome.
        h_log(contxt, res ? tr(S_ACRT) : tr(S_ACRE), asn, dst);

        // Like the CBM installer, go on when the assign can't be made, e.g.
        // when its name is the name of a mounted volume such as the install
        // disk. Not being able to lock the destination is still an error.
        if(got && !res && !get_num(contxt, "@strict"))
        {
            R_NUM(LG_FALSE);
        }
    }
    else
    {
#if defined(AMIGA)
        struct Process *p = (struct Process *) FindTask(NULL);

        // Save the current window ptr.
        APTR w = p->pr_WindowPtr;

        // Disable auto request.
        p->pr_WindowPtr = (APTR) -1L;

        // Like the CBM installer, remove the assign by its name. The name is
        // not a path; "Homer" is the assign Homer:, not a file in the current
        // directory. It's not an error if there is no such assign.
        res = AssignLock(asn, (BPTR) NULL) || !h_assign_exists(asn) ?
              LG_TRUE : LG_FALSE;

        if(!get_num(contxt, "@strict"))
        {
            // Always succeed in sloppy mode.
            res = LG_TRUE;
        }

        // Restore auto request.
        p->pr_WindowPtr = w;
#else /* !AMIGA */
        // No assigns on other systems: it's removed.
        res = LG_TRUE;
#endif /* AMIGA */

        // Log the outcome.
        h_log(contxt, res ? tr(S_ADEL) : tr(S_ADLE), asn);
    }

    // Clang scan-build dead code true positive.
    if(!res)
    {
        // Could not create / rm assign / get lock.
        ERR(ERR_ASSIGN, str(C_ARG(1)));
    }

    // Failure or success.
    R_NUM(res);
}

//------------------------------------------------------------------------------
// (makedir <name> (prompt..) (help..) (infos) (confirm..) (safe))
//     make a directory
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_makedir(entry_p contxt)
{
    // One argument and options.
    C_SANE(1, contxt);

    // Return on abort or if the user doesn't confirm when (confirm) is set.
    if(opt(contxt, OPT_CONFIRM) && !h_confirm(contxt,
       str(opt(contxt, OPT_HELP)), "%s", str(opt(contxt, OPT_PROMPT))))
    {
        R_NUM(LG_FALSE);
    }

    // Succeed immediately if non-safe in pretend mode.
    if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
    {
        R_NUM(LG_TRUE);
    }

    // The directory to be created.
    const char *dir = str(C_ARG(1));

    // Create directory.
    if(!h_makedir(contxt, dir))
    {
        // Could not create directory.
        ERR(ERR_WRITE_DIR, dir);
        R_NUM(LG_FALSE);
    }

    // Directory created.
    R_NUM(LG_TRUE);
}

//------------------------------------------------------------------------------
// Name:        h_protect_arg_get
// Description: n_protect get file pemission mask.
// Input:       entry_p contxt: The execution context.
// Return:      int32_t:        The resulting bitmask.
//------------------------------------------------------------------------------
static int32_t h_protect_arg_get(entry_p contxt)
{
    // Test (override) option.
    entry_p override = opt(contxt, OPT_OVERRIDE);

    if(override)
    {
        // Ignore file.
        return num(override);
    }

    // ----rwed.
    int32_t msk = 0;

    // Get is (safe). Like Installer 44.10 (0x643a, 0x9610), -1 when the bits
    // can't be read, of a missing file for instance. Before, 0 (----rwed).
    return h_protect_get(contxt, str(C_ARG(1)), &msk) ? msk : -1;
}

//------------------------------------------------------------------------------
// Name:        h_protect_mask
// Description: n_protect helper generating bitmasks from '+rw..' like strings.
//              Like the CBM installer (44.10: 0x965e, 43.3: 0xab98), the
//              string changes the current bits, also without a leading '+'
//              or '-': it starts in '+' mode, so "s" adds the script bit and
//              keeps rwed. InstallerLG used to treat such a string as the
//              whole mask, as the Protect command does: (protect "Freds"
//              "s") left -s------ where the CBM installer leaves -s--rwed
//              (FrexxEd's installer). Letters in either case. 'g' and 'o'
//              make the r, w, e and d after them the group (bits 9-12)
//              or other (13-16) ones; '+', '-', 's', 'p' and 'a' go back
//              to the owner's. The 'h' flag is an InstallerLG extension;
//              the CBM installer ignores it.
// Input:       const char *flags: Permission deltas.
//              int32_t cms:       Current bitmask.
// Return:      int32_t:           The resulting bitmask.
//------------------------------------------------------------------------------
static int32_t h_protect_mask(const char *flags, int32_t cms)
{
    // Start with current mask.
    size_t len = strlen(flags);
    int32_t msk = cms;

    // Parser state, '+' until a '-'.
    bool add = true;

    // Owner (0), group (8) or other (12) rwed bits.
    int sft = 0;

    // Invert 1-4 in the name of sanity.
    msk ^= 0x0f;

    for(size_t i = 0; i < len; i++)
    {
        // Temp mask.
        int32_t bit = 0;

        // Letters in either case.
        int chr = (flags[i] >= 'A' && flags[i] <= 'Z') ? flags[i] | 0x20 : flags[i];

        // Identify protection bit.
        switch(chr)
        {
            case '+': add = true; sft = 0; break;
            case '-': add = false; sft = 0; break;
            case 'g': sft = 8; break;
            case 'o': sft = 12; break;
            case 'h': bit = 1 << 7; sft = 0; break;
            case 's': bit = 1 << 6; sft = 0; break;
            case 'p': bit = 1 << 5; sft = 0; break;
            case 'a': bit = 1 << 4; sft = 0; break;
            case 'r': bit = 1 << (3 + sft); break;
            case 'w': bit = 1 << (2 + sft); break;
            case 'e': bit = 1 << (1 + sft); break;
            case 'd': bit = 1 << (0 + sft); break;
            default: break;
        }

        // Add or remove.
        msk = add ? (msk | bit) : (msk & ~bit);
    }

    // Invert 1-4 in the name of Amiga.
    msk ^= 0x0f;

    return msk;
}

//------------------------------------------------------------------------------
// Name:        h_protect_delta
// Description: n_protect delta setter.
// Input:       entry_p contxt:    The execution context.
//              const char *flags: Permission deltas.
//              const char *file:  Filename.
// Return:      int32_t:           The resulting bitmask.
//------------------------------------------------------------------------------
static int32_t h_protect_delta(entry_p contxt, const char *flags,
    const char *file)
{
    // Test (override) option.
    entry_p override = opt(contxt, OPT_OVERRIDE);
    int32_t msk = 0;

    if(override)
    {
        // Use override instead of file flags.
        msk = num(override);
    }
    else
    if(!h_protect_get(contxt, file, &msk))
    {
        // As h_protect_arg_get.
        return -1;
    }

    // Apply permission string to mask.
    msk = h_protect_mask(flags, msk);

    // Apply final mask to file unless pretend mode is active.
    if(opt(contxt, OPT_SAFE) || !get_num(contxt, "@pretend"))
    {
        (void) h_protect_set(contxt, file, msk);
    }

    // Return final mask.
    return msk;
}

//------------------------------------------------------------------------------
// Name:        h_protect_arg_set
// Description: n_protect setter dispatch.
// Input:       entry_p contxt: The execution context.
// Return:      int32_t:        The resulting bitmask.
//------------------------------------------------------------------------------
static int32_t h_protect_arg_set(entry_p contxt)
{
    // Resolve once only. Used both as number and string below.
    entry_p val = resolve(C_ARG(2));

    int32_t msk = num(val);
    const char *file = str(C_ARG(1));

    // Non-strings and strings that can be treated like non-zero numbers are
    // used as absolute permission values.
    if(msk || val->type != STRING)
    {
        // Installer 44.10 reads the bits first in this form too (0x95fe) and
        // returns -1, setting nothing, when that fails (0x9610).
        int32_t cur = 0;

        if(!opt(contxt, OPT_OVERRIDE) && !h_protect_get(contxt, file, &cur))
        {
            return -1;
        }

        // Apply mask to file unless pretend mode is active.
        if(opt(contxt, OPT_SAFE) || !get_num(contxt, "@pretend"))
        {
            (void) h_protect_set(contxt, file, msk);
        }

        return msk;
    }

    // All other strings are interpreted as '+hspa-r' and so on.
    return h_protect_delta(contxt, str(val), file);
}

//------------------------------------------------------------------------------
// (protect <file> [<string of flags to change>] [<dec. mask>] <parameters>)
//     get/set file protection flags
//
// 8 7 6 5 4 3 2 1  <- Bit number
// h s p a r w e d  <- corresponding protection flag
// ^ ^ ^ ^ ^ ^ ^ ^
// | | | | | | | |
// | | | | | | | +- |
// | | | | | | +--- | 0 = flag set
// | | | | | +----- | 1 = flag clear
// | | | | +------- |
// | | | |
// | | | |
// | | | +--------- |
// | | +----------- | 0 = flag clear
// | +------------- | 1 = flag set
// +--------------- |
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_protect(entry_p contxt)
{
    // One or more arguments.
    C_SANE(1, contxt);

    size_t args = 0;

    // Get number of arguments leading up to the first option.
    while(exists(C_ARG(args + 1)) && C_ARG(args + 1)->type != OPTION)
    {
        args++;
    }

    // File name only. Get file permissions.
    if(args == 1)
    {
        R_NUM(h_protect_arg_get(contxt));
    }

    // Assert a non-broken parser
    LG_ASSERT(args == 2, end());

    // File name and permission mask / delta. Set file permissions.
    R_NUM(h_protect_arg_set(contxt));
}

//------------------------------------------------------------------------------
// Name:        h_fopen_new
// Description: Make a file that isn't there and open it for writing. On the
//              Amiga it is made with Open(MODE_NEWFILE), as the CBM installer
//              and 53.2 make it, so that it gets the file system's own
//              protection bits: a file the C library makes has no 'e' on OS 4.
// Input:       const char *name:   File name.
// Return:      FILE *:             File handle on success, NULL otherwise.
//------------------------------------------------------------------------------
static FILE *h_fopen_new(const char *name)
{
    // Validate input.
    LG_ASSERT(name, NULL);

#if defined(AMIGA) && !defined(LG_TEST)
    BPTR fhd = (BPTR) Open(name, MODE_NEWFILE);

    if(!fhd)
    {
        return NULL;
    }

    // Write to the empty file with "r+": it keeps the bits it was made with.
    // Not "w" or "a": on OS 4 the C library gives a file the bits of its own
    // mode (no 'e') whenever it opens one to create, if need be.
    Close(fhd);
    FILE *fil = DBG_FOPEN(fopen(name, "r+"));

    if(!fil)
    {
        // Leave nothing behind.
        (void) remove(name);
    }

    return fil;
#else
    return DBG_FOPEN(fopen(name, "w"));
#endif
}

//------------------------------------------------------------------------------
// Name:        h_startup_cmp
// Description: n_startup helper: does a line begin with a marker? Like the CBM
//              installer (strnicmp, 0x8c2c), ignore the case of a-z only and
//              compare no more than the length of the marker.
// Input:       const char *lin: The line, terminated.
//              const char *mrk: The marker.
//              size_t len:      The length of the marker.
// Return:      bool:            'true' if the line begins with the marker.
//------------------------------------------------------------------------------
static bool h_startup_cmp(const char *lin, const char *mrk, size_t len)
{
    for(size_t i = 0; i < len; i++)
    {
        int c_l = (unsigned char) lin[i], c_m = (unsigned char) mrk[i];
        c_l = (c_l >= 'a' && c_l <= 'z') ? c_l - ('a' - 'A') : c_l;
        c_m = (c_m >= 'a' && c_m <= 'z') ? c_m - ('a' - 'A') : c_m;

        if(c_l != c_m)
        {
            return false;
        }

        if(!c_l)
        {
            break;
        }
    }

    return true;
}

//------------------------------------------------------------------------------
// Name:        h_name_kept
// Description: The name of a file that is there, as its directory keeps it:
//              'fln' with the last part in the case it was made with, e.g.
//              's:User-Startup' for 's:user-startup'. A file replaced by
//              delete and rename takes the name it is renamed to, so rename
//              onto this one: the CBM installer and Installer 53.2 write such a
//              file in place, and it keeps its name. Only the case may differ,
//              so a link is left as it is.
// Input:       const char *fln: The file name.
// Return:      char *: A new string, a copy of 'fln' if there is no such file.
//                      NULL on OOM.
//------------------------------------------------------------------------------
static char *h_name_kept(const char *fln)
{
    char *name = DBG_ALLOC(strdup(fln));
#if defined(AMIGA) && !defined(LG_TEST)
    struct FileInfoBlock *fib = name ? (struct FileInfoBlock *)
           AllocDosObject(DOS_FIB, NULL) : NULL;
    BPTR lock = fib ? (BPTR) Lock(fln, ACCESS_READ) : (BPTR) NULL;
    const char *own = (const char *) FilePart((STRPTR) fln);

    if(lock && Examine(lock, fib) && fib->fib_DirEntryType < 0 &&
       strcasecmp((const char *) fib->fib_FileName, own) == 0)
    {
        // The path as written, then the name as the directory has it.
        size_t dir = (size_t) (own - fln);
        size_t len = dir + strlen((const char *) fib->fib_FileName) + 1;
        char *kept = DBG_ALLOC(malloc(len));

        if(kept)
        {
            snprintf(kept, len, "%.*s%s", (int) dir, fln,
                     (const char *) fib->fib_FileName);
            free(name);
            name = kept;
        }
    }

    UnLock(lock);

    if(fib)
    {
        FreeDosObject(DOS_FIB, fib);
    }
#endif
    return name;
}

//------------------------------------------------------------------------------
// Name:        h_startup_put
// Description: n_startup helper: write a line and a line feed.
// Input:       char *out:       Where to write.
//              const char *lin: The line.
//              size_t len:      The length of the line.
// Return:      char *:          Where to write next.
//------------------------------------------------------------------------------
static char *h_startup_put(char *out, const char *lin, size_t len)
{
    memcpy(out, lin, len);
    out[len] = '\n';
    return out + len + 1;
}

//------------------------------------------------------------------------------
// Name:        h_startup_merge
// Description: n_startup helper: put an entry in the startup file the way the
//              CBM installer does (0xfb6c), line by line. The entry begins at
//              the first line starting with ';BEGIN ' and the name, ignoring
//              case and anything after the name. It ends at the next line
//              starting with ';END ', whatever name follows, or at the next
//              line starting with ';BEGIN ', which is kept. With new lines,
//              the old ';BEGIN' and ';END' lines are kept as they are and the
//              lines between them replaced; without, the entry is removed.
//              Without an entry, a new one is added at the end, empty when
//              there are no lines. Every line of the result ends with a line
//              feed. InstallerLG used to look for ';BEGIN name' and ';END name'
//              anywhere, case sensitive, and added a second entry when the old
//              one had another case (';BEGIN OS4EMU' for OS4Emu).
// Input:       char *old:       The old file, terminated. Changed.
//              char *out:       The new file, big enough.
//              const char *app: The name of the entry.
//              const char *cmd: The lines of the entry.
//              size_t cpy:      The length of cmd, without its last line feed.
//              bool cmds:       There are lines (a (command)).
// Return:      -
//------------------------------------------------------------------------------
static void h_startup_merge(char *old, char *out, const char *app,
                            const char *cmd, size_t cpy, bool cmds)
{
    const size_t aln = strlen(app);

    // 0: before the entry, 1: in it, 2: after it.
    int blk = 0;

    for(char *lin = old, *nxt; *lin; lin = nxt)
    {
        // Terminate the line. The last one may have no line feed.
        const char *eol = strchr(lin, '\n');
        size_t len = eol ? (size_t) (eol - lin) : strlen(lin);
        nxt = lin + len + (eol ? 1 : 0);
        lin[len] = '\0';

        if(h_startup_cmp(lin, ";BEGIN ", 7))
        {
            // The beginning of the entry.
            if(!blk && h_startup_cmp(lin + 7, app, aln))
            {
                if(cmds)
                {
                    out = h_startup_put(out, lin, len);
                    out = h_startup_put(out, cmd, cpy);
                }

                blk = 1;
                continue;
            }

            // Another entry ends this one.
            blk = blk ? 2 : 0;
        }
        else if(blk == 1)
        {
            // The end of the entry. What is in it goes.
            if(h_startup_cmp(lin, ";END ", 5))
            {
                if(cmds)
                {
                    out = h_startup_put(out, lin, len);
                }

                blk = 2;
            }

            continue;
        }

        out = h_startup_put(out, lin, len);
    }

    // No entry. Add one at the end.
    if(!blk)
    {
        memcpy(out, ";BEGIN ", 7);
        out = h_startup_put(out + 7, app, aln);

        if(cmds)
        {
            out = h_startup_put(out, cmd, cpy);
        }

        memcpy(out, ";END ", 5);
        out = h_startup_put(out + 5, app, aln);
    }

    *out = '\0';
}

//------------------------------------------------------------------------------
// (startup (prompt..) (command..))
//     add a command to the boot scripts (startup-sequence, user-startup)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_startup(entry_p contxt)
{
    // Two or more arguments / options.
    C_SANE(2, contxt);

    const char *app = str(C_ARG(1));

    entry_p command  = opt(contxt, OPT_COMMAND),
            help     = opt(contxt, OPT_HELP),
            prompt   = opt(contxt, OPT_PROMPT);

    // Expect failure.
    D_NUM = LG_FALSE;

    // We need somewhere to put it. Like the CBM installer, accept a missing
    // (command): an entry of that name is then removed, or an empty one
    // added. Scripts use that to remove an entry that an older version wrote.
    if(!*app && ERR(ERR_INVALID_APP, app))
    {
        R_NUM(LG_FALSE);
    }

    // Return on abort or if the user doesn't confirm when (confirm) is set or
    // when the user level is expert.
    if((opt(contxt, OPT_CONFIRM) ||
        get_level(contxt) == LG_EXPERT) &&
        !h_confirm(contxt, str(help), "%s", str(prompt)))
    {
        R_NUM(LG_FALSE);
    }

    // We're done if executing in pretend mode.
    if(get_num(contxt, "@pretend"))
    {
        R_NUM(LG_TRUE);
    }

    // Gather and merge all (command) strings.
    char *cmd = get_optstr(contxt, OPT_COMMAND);

    if(!cmd && PANIC(contxt))
    {
        R_NUM(LG_FALSE);
    }

    const char *fln = get_str(contxt, "@user-startup");
    size_t cpy = strlen(cmd);

    // The CBM installer chomps one (and only one) line feed if it exists.
    if(cpy && cmd[cpy - 1] == '\n')
    {
        cpy--;
    }

    char *buf = NULL;

    // We don't need to write yet.
    FILE *inp = DBG_FOPEN(h_fopen(contxt, fln, "r", false));
    bool made = false;

    // If the file doesn't exist, try to create it.
    if(!inp && h_exists(fln) == LG_NONE)
    {
        inp = h_fopen_new(fln);
        made = inp != NULL;

        // If successful, close and reopen as read only.
        if(inp)
        {
            h_fclose(&inp);
            inp = DBG_FOPEN(h_fopen(contxt, fln, "r", false));
        }
    }

    if(inp)
    {
        // Seek to the end so that we can use ftell below to get the size of
        // the file.
        if(!DBG_ZERO(fseek(inp, 0L, SEEK_END)))
        {
            size_t osz = (size_t) ftell(inp);

            // The old file, terminated, and the new one. Worst case: the old
            // file + a line feed after its last line + header and footer and
            // their line feeds + the command and its line feed + terminating 0.
            char *old = DBG_ALLOC(calloc(osz + 1, 1));
            buf = DBG_ALLOC(calloc(osz + 2 * (strlen(";BEGIN ") + strlen(app))
                                   + cpy + 4, 1));

            if(old && buf)
            {
                // Read the whole file in one go.
                if(!fseek(inp, 0L, SEEK_SET) &&
                    fread(old, 1, osz, inp) == osz)
                {
                    // Without a (command) there are no lines for the entry.
                    h_startup_merge(old, buf, app, cmd, cpy, command || *cmd);
                }
                else
                {
                    // Read problem, error will be set further down if
                    // buf == NULL.
                    free(buf);
                    buf = NULL;
                }
            }
            else
            {
                free(buf);
                buf = NULL;
                PANIC(contxt);
            }

            free(old);
        }

        // Reading done.
        h_fclose(&inp);
    }

    // We have no longer any use for the command string.
    free(cmd);

    // No buffer == I/O error / or OOM (then we already have a PANIC).
    if(!buf)
    {
        ERR(ERR_READ_FILE, fln);
        R_NUM(LG_FALSE);
    }

    // A file made above, still empty, is written in place: there is no old
    // file to keep safe, and it keeps the protection bits it was made with,
    // as with the CBM installer and 53.2 (a temp file has no 'e' on OS 4).
    // Not "w" or "a", so that it isn't made again (see h_fopen_new).
    if(made)
    {
        FILE *file = DBG_FOPEN(h_fopen(contxt, fln, "r+", false));
        bool done = file && fputs(buf, file) != EOF;
        h_fclose(&file);
        free(buf);

        if(!done)
        {
            ERR(ERR_WRITE_FILE, fln);
            R_NUM(LG_FALSE);
        }

        R_NUM(LG_TRUE);
    }

    // Use a temporary file to make sure that we don't mess up the current file
    // if disk space becomes a problem, the system crashes, the power is lost
    // and so on.
    size_t tln = strlen(fln) + sizeof(".XXXXXX\0");
    char *tmp = DBG_ALLOC(calloc(tln, 1));

    if(tmp)
    {
        // Create temporary file.
        snprintf(tmp, tln, "%s.XXXXXX", fln);
        int hnd = mkstemp(tmp);

        // On some systems 'w' doesn't work, but 'w+' does. Try both.
        FILE *file = DBG_FOPEN(fdopen(hnd, "w"));
        file = file ? file : DBG_FOPEN(fdopen(hnd, "w+"));

        if(file)
        {
            // Write everything to the temporary file at once.
            if(fputs(buf, file) == EOF)
            {
                // Could not write to disk. The old file is still intact.
                h_fclose(&file);
            }
            else
            {
                // Close file and release buffer.
                h_fclose(&file);
                free(buf);
                buf = NULL;

                // The new file takes the old one's protection bits and
                // comment: made anew, it would get the file system's own,
                // which on OS 4.1 has no 'e' (Installer 53.2 keeps them,
                // issue #381). The archive bit goes, the file has changed.
                int32_t prm = 0;
                bool old = h_protect_get(contxt, fln, &prm);
                (void) h_copy_comment(contxt, fln, tmp);

                // Delete target and rename temporary file to target, by the
                // name the old file had, so that it keeps its case.
                char *dst = h_name_kept(fln);

                if(dst && !DBG_ZERO(remove(fln)) && !DBG_ZERO(rename(tmp, dst)))
                {
                    if(old)
                    {
                        (void) h_protect_set(contxt, dst, prm & ~FIBF_ARCHIVE);
                    }

                    // We're done.
                    free(tmp);
                    tmp = NULL;
                    D_NUM = LG_TRUE;
                }

                free(dst);
            }
        }

        // If we haven't released tmp by now, we failed when attempting one of
        // the write operations above.
        if(tmp)
        {
            ERR(ERR_WRITE_FILE, fln);
            free(tmp);
        }
    }
    else
    {
        PANIC(contxt);
    }

    // We no longer need the buffer holding the new file contents.
    free(buf);

    // Success, failure or out of memory.
    R_CUR;
}

//------------------------------------------------------------------------------
// Name:        h_fclose
// Description: Safe file close.
// Input:       FILE **file:     Pointer to file handle.
// Return:      -
//------------------------------------------------------------------------------
void h_fclose(FILE **file)
{
    // Validate input.
    LG_ASSERT(file, LG_VOID);

    // NULL is allowed.
    if(*file)
    {
        (void) fclose(*file);
        *file = NULL;
    }
}

//------------------------------------------------------------------------------
// Name:        h_fopen_type
// Description: h_exists() and h_protect_get() in one look, for h_fopen(): one
//              Lock() and Examine() on the Amiga, one stat() elsewhere. Every
//              copied file is opened twice and the log once a line, so each
//              look saved counts (#274).
// Input:       const char *name:   File name.
//              int32_t *prm:       The protection bits, set if it's a file or a
//                                  drawer.
//              meta_t *met:        Filled in with the bits, comment and date
//                                  if it's a file, or NULL.
// Return:      int32_t:            LG_NONE/LG_FILE/LG_DIR, as h_exists().
//------------------------------------------------------------------------------
static int32_t h_fopen_type(const char *name, int32_t *prm, meta_t *met)
{
    // Empty string = current dir, as h_exists().
    if(!(*name))
    {
        return LG_DIR;
    }

    #if defined(AMIGA)
    struct FileInfoBlock *fib = (struct FileInfoBlock *)
           AllocDosObject(DOS_FIB, NULL);

    // Exit on OOM.
    LG_ASSERT(fib, LG_NONE);

    BPTR lock = (BPTR) Lock(name, ACCESS_READ);
    int32_t type = LG_NONE;

    if(lock && Examine(lock, fib))
    {
        // Files are < 0, directories > 0, see h_exists_amiga_type().
        type = fib->fib_DirEntryType < 0 ? LG_FILE :
               fib->fib_DirEntryType > 0 ? LG_DIR : LG_NONE;

        *prm = fib->fib_Protection;

        // What h_copy_meta() needs, so it needn't look again.
        if(met && type == LG_FILE)
        {
            met->ok = true;
            met->prm = *prm;
            met->date = fib->fib_Date;
            memcpy(met->note, fib->fib_Comment, sizeof(met->note));
            met->note[sizeof(met->note) - 1] = '\0';
        }
    }

    UnLock(lock);
    FreeDosObject(DOS_FIB, fib);

    return type;
    #else
    struct stat fst;

    if(DBG_ZERO(stat(name, &fst)))
    {
        // No such file or directory.
        return LG_NONE;
    }

    // Standard permissions only, as h_protect_get_posix().
    *prm = h_perm_posix_to_amiga(fst.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO));

    // What h_copy_meta() needs, so it needn't look again.
    if(met && S_ISREG(fst.st_mode))
    {
        met->ok = true;
        met->prm = *prm;
    }

    // A file, a directory or something else.
    return S_ISREG(fst.st_mode) ? LG_FILE : S_ISDIR(fst.st_mode) ? LG_DIR :
           LG_NONE;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_fopen_look
// Description: h_fopen(), keeping what it found on the file for
//              h_copy_meta() (#274).
// Input:       entry_p contxt:     Execution context.
//              const char *name:   File name.
//              const char *mode:   Mode (fopen).
//              bool force:         Change file permissions if necessary.
//              meta_t *met:        Filled in if it's a file, or NULL.
// Return:      FILE *:             File handle on success, NULL otherwise.
//------------------------------------------------------------------------------
static FILE *h_fopen_look(entry_p contxt, const char *name, const char *mode,
                          bool force, meta_t *met)
{
    // Validate input.
    LG_ASSERT(contxt && name && mode, NULL);

    // Type and permissions in one look (#274).
    int32_t prm = 0, type = h_fopen_type(name, &prm, met);
    return h_fopen_as(contxt, name, mode, force, type, prm);
}

//------------------------------------------------------------------------------
// Name:        h_fopen_as
// Description: h_fopen() of a file that h_fopen_type() has looked at (#274).
// Input:       entry_p contxt:     Execution context.
//              const char *name:   File name.
//              const char *mode:   Mode (fopen).
//              bool force:         Change file permissions if necessary.
//              int32_t type:       LG_NONE/LG_FILE/LG_DIR, from h_fopen_type().
//              int32_t prm:        Its protection bits, from h_fopen_type().
// Return:      FILE *:             File handle on success, NULL otherwise.
//------------------------------------------------------------------------------
static FILE *h_fopen_as(entry_p contxt, const char *name, const char *mode,
                        bool force, int32_t type, int32_t prm)
{
    // Validate input.
    LG_ASSERT(contxt && name && mode, NULL);

    if(type == LG_DIR)
    {
        // Don't open directories.
        return NULL;
    }

    if(type == LG_NONE)
    {
        // Create file if it doesn't exist.
        return DBG_FOPEN(fopen(name, mode));
    }

    // If mode isn't 'read*', it's 'write*' or 'append*'.
    bool read = (prm & READ_MASK) == 0, write = (prm & WRITE_MASK) == 0,
         perm = *mode == 'r' ? read : write;

    // Flip permissions to enable the outcome of above.
    prm ^= *mode == 'r' ? READ_MASK : WRITE_MASK;

    // In non-strict mode; use force if needed / wanted.
    if(perm || (force && !get_num(contxt, "@strict") &&
       h_protect_set(contxt, name, prm)))
    {
        return DBG_FOPEN(fopen(name, mode));
    }

    // Couldn't set file permissions.
    return NULL;
}

//------------------------------------------------------------------------------
// Name:        h_fopen
// Description: Open file after checking permissions. If necessary, permissions
//              are modified to enable 'mode' if 'force' us used.
// Input:       entry_p contxt:     Execution context.
//              const char *name:   File name.
//              const char *mode:   Mode (fopen).
//              bool force:         Change file permissions if necessary.
// Return:      FILE *:             File handle on success, NULL otherwise.
//------------------------------------------------------------------------------
FILE *h_fopen(entry_p contxt, const char *name, const char *mode, bool force)
{
    return h_fopen_look(contxt, name, mode, force, NULL);
}

//------------------------------------------------------------------------------
// Name:        h_textfile_append
// Description: h_textfile helper. Append strings to file.
// Input:       entry_p contxt:     The execution context.
//              entry_p *all:       Strings to append.
//              FILE *dst:          Destination file.
// Return:      -
//------------------------------------------------------------------------------
static void h_textfile_append(entry_p *all, FILE *dst)
{
    // Validate input.
    LG_ASSERT(all && dst, LG_VOID);

    // Resolve all children and append string value to file. Options, that is
    // (include) in (append), have been handled already.
    for(entry_p *cur = all; NOT_ERR && exists(*cur); cur++)
    {
        if((*cur)->type != OPTION)
        {
            fputs(str(*cur), dst);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        h_textfile_include
// Description: h_textfile helper. Append complete files.
// Input:       entry_p contxt:     The execution context.
//              entry_p *all:       Files to append.
//              FILE *dst:          Destination file.
// Return:      -
//------------------------------------------------------------------------------
static void h_textfile_include(entry_p contxt, entry_p *all, FILE *dst)
{
    // Validate input.
    LG_ASSERT(contxt && all && dst, LG_VOID);

    // Iterate over all children of (include).
    for(entry_p *cur = all; NOT_ERR && exists(*cur); cur++)
    {
        // Get name of input file.
        const char *inc = str(*cur);

        if(DID_ERR)
        {
            // Unresolvable.
            return;
        }

        // Attempt to open input file.
        FILE *src = DBG_FOPEN(h_fopen(contxt, inc, "r", true));

        if(src)
        {
            // Append source file to (temp) destination file.
            for(int chr = fgetc(src); chr != EOF; chr = fgetc(src))
            {
                fputc(chr, dst);
            }

            // Close input and continue.
            h_fclose(&src);
        }
        else
        {
            // Could not open input file.
            if(get_num(contxt, "@strict"))
            {
                // Fail in strict mode only.
                ERR(ERR_READ_FILE, inc);
            }
        }
    }
}

//------------------------------------------------------------------------------
// Name:        h_textfile_put
// Description: h_textfile helper. Write the temp file to the destination in
//              place, as the CBM installer does (Open MODE_NEWFILE).
// Input:       const char *src:    The temp file.
//              const char *dst:    The destination file.
// Return:      bool:               true if all of it was written.
//------------------------------------------------------------------------------
static bool h_textfile_put(const char *src, const char *dst)
{
    FILE *in = DBG_FOPEN(fopen(src, "r"));

    if(!in)
    {
        return false;
    }

    FILE *out = DBG_FOPEN(fopen(dst, "w"));

    if(!out)
    {
        h_fclose(&in);
        return false;
    }

    for(int chr = fgetc(in); chr != EOF; chr = fgetc(in))
    {
        (void) fputc(chr, out);
    }

    bool res = !ferror(in) && !ferror(out);
    h_fclose(&in);
    res = !fclose(out) && res;
    return res;
}

//------------------------------------------------------------------------------
// Name:        h_textfile
// Description: Include / append n_textfile helper.
// Input:       entry_p contxt:     The execution context.
// Return:      int32_t:            LG_TRUE or LG_FALSE.
//------------------------------------------------------------------------------
static int32_t h_textfile(entry_p contxt)
{
    // Get name of output file.
    entry_p dest = opt(contxt, OPT_DEST);
    const char *dst = str(dest);

    if(DID_ERR)
    {
        // Unresolvable.
        return LG_FALSE;
    }

    // A file that isn't there is written in place, as the CBM installer does
    // (Open MODE_NEWFILE, 0x110be): there is no old file to keep safe, and the
    // new file gets the protection bits it is made with, as with 53.2 (see
    // h_fopen_new). Like the CBM installer ("Can't open file"), a
    // file that can't be written, e.g. in a drawer that doesn't exist, is an
    // error.
    bool fresh = h_exists(dst) == LG_NONE;
    char *tnm = NULL;
    FILE *tmp = NULL;

    if(fresh)
    {
        tmp = h_fopen_new(dst);

        if(!tmp)
        {
            ERR(ERR_WRITE_FILE, dst);
            return LG_FALSE;
        }
    }
    else
    {
        // The name of the temp file. Not in the shared buffer: the (append)
        // and (include) options are evaluated while it's in use, and functions
        // such as (expandpath) write their result to that buffer.
        size_t len = strlen(dst) + sizeof(".XXXXXX");
        tnm = DBG_ALLOC(malloc(len));

        if(!tnm && PANIC(contxt))
        {
            return LG_FALSE;
        }

        // Check the descriptor first: not every C library fails fdopen() of
        // -1.
        snprintf(tnm, len, "%s.XXXXXX", dst);
        int fd = mkstemp(tnm);
        tmp = fd < 0 ? NULL : DBG_FOPEN(fdopen(fd, "a"));

        if(!tmp)
        {
            // Could not create temp file.
            if(fd >= 0)
            {
                (void) close(fd);
                (void) remove(tnm);
            }

            free(tnm);
            ERR(ERR_WRITE_FILE, dst);
            return LG_FALSE;
        }
    }

    // Iterate over all (append) / (include) options.
    for(size_t arg = 1; NOT_ERR && exists(C_ARG(arg)); arg++)
    {
        if(C_ARG(arg) == dest)
        {
            // Don't resolve dest twice.
            continue;
        }

        entry_p cur = resolve(C_ARG(arg));

        if(cur->type != OPTION)
        {
            // Skip non-options.
            continue;
        }

        if(cur->id == OPT_APPEND)
        {
            // Files included in (append) come first, as in the CBM Installer,
            // where (include) adds its file while the strings of the (append)
            // are evaluated.
            for(entry_p *inc = cur->children; inc && NOT_ERR && exists(*inc);
                inc++)
            {
                if((*inc)->type == OPTION && (*inc)->id == OPT_INCLUDE)
                {
                    h_textfile_include(contxt, (*inc)->children, tmp);
                }
            }

            // Append strings to temp file.
            h_textfile_append(cur->children, tmp);
        }
        else if(cur->id == OPT_INCLUDE)
        {
            // Append complete files to temp file.
            h_textfile_include(contxt, cur->children, tmp);
        }
    }

    // Temp file should contain everything by now, unless writing failed.
    if(ferror(tmp) && NOT_ERR)
    {
        ERR(ERR_WRITE_FILE, dst);
    }

    h_fclose(&tmp);

    if(DID_ERR)
    {
        // Something went wrong. Delete the temp file, or the new file, which
        // wasn't there before.
        int32_t res = remove(fresh ? dst : tnm) ? LG_FALSE : LG_TRUE;
        free(tnm);
        return res;
    }

    if(fresh)
    {
        // Written in place, done.
        return LG_TRUE;
    }

    // The CBM installer writes the file in place (Open MODE_NEWFILE, 0x110be),
    // so a file that's there keeps its protection bits and comment, e.g. the
    // +s of a script that (protect) set before (APurify). Do the same, minus
    // the archive bit, which the file system clears when the file changes. A
    // file that couldn't be written or deleted is replaced anyway (the CBM
    // installer fails), and stays writable and deletable.
    int32_t prm = 0;
    bool old = h_exists(dst) == LG_FILE && h_protect_get(contxt, dst, &prm);

    // Written in place, it keeps its name too, in the case it was made with.
    char *own = old ? h_name_kept(dst) : NULL;
    const char *nam = own ? own : dst;

    if(old)
    {
        (void) h_copy_comment(contxt, dst, tnm);
    }

    // Force deletion.
    (void) chmod(dst, POSIX_RWX_MASK);
    (void) remove(dst);

    // Rename temp file to its proper (output) name. If that fails, write it in
    // place instead: on AmigaOS 3.2, ENV: brings a file that's in ENVARC: back
    // when it's looked up, so the rename finds it there again (issue #269).
    // If that fails too, nothing is written, so say so (see above).
    if(rename(tnm, nam))
    {
        bool put = h_textfile_put(tnm, nam);

        if(put && old)
        {
            (void) h_copy_comment(contxt, tnm, nam);
        }

        (void) remove(tnm);

        if(!put)
        {
            free(own);
            free(tnm);
            ERR(ERR_WRITE_FILE, dst);
            return LG_FALSE;
        }
    }

    if(old)
    {
        (void) h_protect_set(contxt, nam, prm & ~(FIBF_ARCHIVE | FIBF_WRITE |
                             FIBF_DELETE));
    }

    free(own);
    free(tnm);
    return LG_TRUE;
}

//------------------------------------------------------------------------------
// (textfile (prompt..) (help..) (dest..) (append) (include..) (confirm..)
//           (safe))
//
//      create text file from other text files and strings
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_textfile(entry_p contxt)
{
    // One or more arguments / options.
    C_SANE(1, contxt);

    // We need a file to work with.
    if(!opt(contxt, OPT_DEST))
    {
        ERR(ERR_MISSING_OPTION, "dest");
        R_NUM(LG_FALSE);
    }

    // Return on abort or if not confirmed when (confirm) is set.
    if(opt(contxt, OPT_CONFIRM) && !h_confirm(contxt,
       str(opt(contxt, OPT_HELP)), "%s", str(opt(contxt, OPT_PROMPT))))
    {
        R_NUM(LG_FALSE);
    }

    // Succeed immediately if non-safe in pretend mode.
    if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
    {
        R_NUM(LG_TRUE);
    }

    // The real work is done by the helper.
    R_NUM(h_textfile(contxt));
}

//------------------------------------------------------------------------------
// Name:        h_tooltype_rewrite
// Description: n_tooltype helper. Read the disk object and write it back as it
//              is. The CBM Installer always does this in (tooltype), whatever
//              the options (43.3: 0x10f44 calls 0x4b64; 44.10: 0x11a68 calls
//              0x1e0; GetDiskObject(), then PutDiskObject()). (swapcolors) is
//              passed to it but never read, so it changes nothing. A missing
//              icon or a failed write is not an error there. The icon.library
//              may write the icon differently from the file it read: on
//              AmigaOS 3.9 an empty tool type array is dropped (Infonexus v2.2:
//              2474 -> 2470 bytes), and the file gets new protection bits.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   Disk object file.
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_rewrite(entry_p contxt, const char *file)
{
    LG_ASSERT(contxt && file, LG_VOID);

    #if defined(AMIGA) && !defined(LG_TEST) // +OK
    struct DiskObject *obj = (struct DiskObject *) GetDiskObject((STRPTR) file);

    // Like the CBM Installer, ignore a missing icon and a failed write.
    if(obj)
    {
        PutDiskObject((STRPTR) file, obj);
        FreeDiskObject(obj);
    }
    #else
    OUT("rw:%s\n", file);
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_tooltype_set_stack
// Description: n_tooltype helper. Set disk object stack size.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   Disk object file.
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_set_stack(entry_p contxt, const char *file)
{
    LG_ASSERT(opt(contxt, OPT_SETSTACK) && file, LG_VOID);

    #if defined(AMIGA) && !defined(LG_TEST) // +OK
    struct DiskObject *obj = (struct DiskObject *) GetDiskObject((STRPTR) file);

    // Don't fail in sloppy mode.
    if(!obj && (!get_num(contxt, "@strict") || ERR(ERR_READ_FILE, file)))
    {
        return;
    }

    // Set tool stacksize.
    obj->do_StackSize = num(opt(contxt, OPT_SETSTACK));

    // Don't fail in sloppy mode.
    if(!PutDiskObject((STRPTR) file, obj) && get_num(contxt, "@strict"))
    {
        ERR(ERR_WRITE_FILE, file);
    }

    FreeDiskObject(obj);
    #else
    OUT("ss:%s:%d\n", file, num(opt(contxt, OPT_SETSTACK)));
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_tooltype_coord
// Description: tooltype helper: an icon coordinate from (setposition). -1 is
//              NO_ICON_POSITION, as in the CBM installer 44.10 (the test
//              machine's probe, 2026-12-19: -1 gives 0x80000000, -2 gives -2).
//              AEMail does (setposition -1 -1) to let Workbench place an icon.
// Input:       int32_t coord:  The coordinate given.
// Return:      int32_t:        The coordinate to store.
//------------------------------------------------------------------------------
static int32_t h_tooltype_coord(int32_t coord)
{
    #if defined(AMIGA) && !defined(LG_TEST) // +OK
    return coord == -1 ? (int32_t) NO_ICON_POSITION : coord;
    #else
    return coord == -1 ? INT32_MIN : coord;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_tooltype_set_position
// Description: n_tooltype helper. Set or reset icon position.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   Disk object file.
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_set_position(entry_p contxt, const char *file)
{
    // With both, (noposition) wins, as in the CBM installer 44.10.
    entry_p pos = opt(contxt, OPT_NOPOSITION) ? NULL :
                  opt(contxt, OPT_SETPOSITION);
    LG_ASSERT(((pos && c_sane(pos, 2)) || opt(contxt, OPT_NOPOSITION)) &&
                file, LG_VOID);

    #if defined(AMIGA) && !defined(LG_TEST) // +OK
    struct DiskObject *obj = (struct DiskObject *) GetDiskObject((STRPTR) file);

    // Don't fail in sloppy mode.
    if(!obj && (!get_num(contxt, "@strict") || ERR(ERR_READ_FILE, file)))
    {
        return;
    }

    if(pos)
    {
        // Set icon position, -1 being none, as in the CBM installer.
        obj->do_CurrentX = h_tooltype_coord(num(pos->children[0]));
        obj->do_CurrentY = h_tooltype_coord(num(pos->children[1]));
    }
    else
    {
        // Reset icon position.
        obj->do_CurrentX = obj->do_CurrentY = NO_ICON_POSITION;
    }

    // Don't fail in sloppy mode.
    if(!PutDiskObject((STRPTR) file, obj) && get_num(contxt, "@strict"))
    {
        ERR(ERR_WRITE_FILE, file);
    }

    FreeDiskObject(obj);
    #else
    if(pos)
    {
        int32_t xpos = h_tooltype_coord(num(pos->children[0])),
                ypos = h_tooltype_coord(num(pos->children[1]));
        OUT("sp:%s:%d:%d\n", file, xpos, ypos);
    }
    else
    {
        OUT("sp:%s:no_pos\n", file);
    }
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_tooltype_set_default_tool
// Description: n_tooltype helper. Set project default tool.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   Disk object file.
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_set_default_tool(entry_p contxt, const char *file)
{
    LG_ASSERT(opt(contxt, OPT_SETDEFAULTTOOL) && file, LG_VOID);

    #if defined(AMIGA) && !defined(LG_TEST)
    struct DiskObject *obj = (struct DiskObject *) GetDiskObject((STRPTR) file);

    // Don't fail in sloppy mode.
    if(!obj && (!get_num(contxt, "@strict") || ERR(ERR_READ_FILE, file)))
    {
        return;
    }

    // This must be restored later.
    const char *def = obj->do_DefaultTool;

    // Set default tool.
    obj->do_DefaultTool = (char *) str(opt(contxt, OPT_SETDEFAULTTOOL));

    // Don't fail in sloppy mode.
    if(!PutDiskObject((STRPTR) file, obj) && get_num(contxt, "@strict"))
    {
        ERR(ERR_WRITE_FILE, file);
    }

    // Restore object before free. Refer to the icon.library documentation.
    obj->do_DefaultTool = (char *) def;
    FreeDiskObject(obj);
    #else
    OUT("sd:%s:%s\n", file, str(opt(contxt, OPT_SETDEFAULTTOOL)));
    #endif
}

//------------------------------------------------------------------------------
// A (settooltype) of a (tooltype), see h_tooltype_set_tooltype.
//------------------------------------------------------------------------------
struct tt_set_t
{
    struct tt_set_t *next;
    char *type, *value, *entry;
};

#if defined(AMIGA) && !defined(LG_TEST)
//------------------------------------------------------------------------------
// Name:        h_tooltype_apply
// Description: h_tooltype_write_sets helper. Apply a (settooltype) to the tool
//              types of an icon, as the CBM installer does (44.10: 0x2c2-0x3ea
//              of its second code hunk; 43.3: 0x4b64). A tool type that
//              FindToolType() doesn't find is added after the others, one it
//              finds is replaced where it is, and the last entry takes the
//              place of a deleted one. The entry of the value that
//              FindToolType() returns is looked for by address, and one whose
//              value is at its very end, "TYPE" or "TYPE=", isn't found: the
//              new entry then goes into the first free slot without being
//              counted, so the next new tool type takes that slot, and a
//              delete of such a tool type deletes the last entry instead.
// Input:       char **types:       Tool types, with room for all entries the
//                                  (settooltype)s can add and a NULL.
//              size_t *cnt:        Number of entries counted.
//              const char *type:   Name of tool type.
//              char *entry:        The new entry, or NULL to delete.
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_apply(char **types, size_t *cnt, const char *type,
                             char *entry)
{
    const char *val = (const char *) FindToolType((STRPTR *) types,
                                                  (STRPTR) type);
    size_t ndx = 0;

    if(!val)
    {
        // Nothing to delete.
        if(!entry)
        {
            return;
        }

        // A new one, after the others.
        ndx = (*cnt)++;
    }
    else
    {
        // The entry that holds the value, else the first free slot.
        while(types[ndx] && (val < types[ndx] ||
              val >= types[ndx] + strlen(types[ndx])))
        {
            ndx++;
        }

        if(!entry)
        {
            // The last entry takes its place.
            if(*cnt)
            {
                (*cnt)--;
                types[ndx] = types[*cnt];
                types[*cnt] = NULL;
            }

            return;
        }
    }

    types[ndx] = entry;
}

//------------------------------------------------------------------------------
// Name:        h_tooltype_write_sets
// Description: h_tooltype_set_tooltype helper. Like the CBM installer, read
//              the icon once, apply all (settooltype)s to its tool types, see
//              h_tooltype_apply(), and write it back once. InstallerLG read
//              and wrote the icon for each (settooltype), added a naked tool
//              type that the icon had already once more (PEGGER sets the
//              naked DONOTWAIT of its icon and then three new tool types: the
//              CBM installer leaves one DONOTWAIT, InstallerLG left two), and
//              closed the gap of a deleted one.
// Input:       entry_p contxt:         The execution context.
//              const char *file:       Disk object file.
//              struct tt_set_t *head:  The (settooltype)s, the last one first.
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_write_sets(entry_p contxt, const char *file,
                                  struct tt_set_t *head)
{
    struct DiskObject *obj = (struct DiskObject *) GetDiskObject((STRPTR) file);

    // Don't fail in sloppy mode.
    if(!obj && (!get_num(contxt, "@strict") || ERR(ERR_READ_FILE, file)))
    {
        return;
    }

    char **old = (char **) obj->do_ToolTypes;
    size_t cnt = 0, max = 2;

    while(old && old[cnt])
    {
        cnt++;
    }

    for(const struct tt_set_t *set = head; set; set = set->next)
    {
        max++;
    }

    // Room for an entry more for each (settooltype), and a NULL.
    char **types = DBG_ALLOC(calloc(cnt + max, sizeof(char *)));

    if(!types && PANIC(contxt))
    {
        FreeDiskObject(obj);
        return;
    }

    if(cnt)
    {
        memcpy(types, old, cnt * sizeof(char *));
    }

    for(struct tt_set_t *set = head; set && NOT_ERR; set = set->next)
    {
        if(set->value)
        {
            size_t len = strlen(set->type) + strlen(set->value) + 2;
            set->entry = DBG_ALLOC(malloc(len));

            if(!set->entry && PANIC(contxt))
            {
                break;
            }

            if(*set->value)
            {
                // Tool type with value.
                snprintf(set->entry, len, "%s=%s", set->type, set->value);
            }
            else
            {
                // Naked tool type.
                snprintf(set->entry, len, "%s", set->type);
            }
        }

        h_tooltype_apply(types, &cnt, set->type, set->entry);
    }

    if(NOT_ERR)
    {
        obj->do_ToolTypes = (STRPTR *) types;

        // Don't fail in sloppy mode.
        if(!PutDiskObject((STRPTR) file, obj) && get_num(contxt, "@strict"))
        {
            ERR(ERR_WRITE_FILE, file);
        }

        // Restore object before free. Refer to the icon.library documentation.
        obj->do_ToolTypes = (STRPTR *) old;
    }

    FreeDiskObject(obj);
    free(types);
}
#endif

//------------------------------------------------------------------------------
// Name:        h_tooltype_set_option
// Description: h_tooltype_set_tooltype helper. Put the (settooltype) of an
//              option, or those that a conditional option gives, on the front
//              of a list, as the CBM installer does (0x11e0a).
// Input:       entry_p contxt:         The execution context.
//              struct tt_set_t **head: The list.
//              entry_p option:         An option of (tooltype).
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_set_option(entry_p contxt, struct tt_set_t **head,
                                  entry_p option)
{
    // Like the CBM installer, use the (settooltype) options that an (if) or a
    // (select) among the options gives too, in their order. The conditional
    // option is resolved once per call, as for the option cache.
    if(option->id == OPT_IFOPT || option->id == OPT_SELOPT)
    {
        entry_p res = opt_cond(option);

        // Nothing on this path.
        if(res->type != OPTION || !res->parent)
        {
            return;
        }

        // A (select) gives one of its items. An (if) gives a branch, a block
        // of options, and resolves to the last one. Use all options in it.
        if(option->id == OPT_SELOPT || res->parent->type != CONTXT)
        {
            h_tooltype_set_option(contxt, head, res);
            return;
        }

        for(size_t i = 0; exists(res->parent->children[i]); i++)
        {
            if(res->parent->children[i]->type == OPTION)
            {
                h_tooltype_set_option(contxt, head, res->parent->children[i]);
            }
        }

        return;
    }

    // Skip options != settooltype.
    if(option->id != OPT_SETTOOLTYPE)
    {
        return;
    }

    LG_ASSERT(c_sane(option, 1), LG_VOID);

    // The name and the value are worked out now, in the order of the script.
    struct tt_set_t *set = DBG_ALLOC(calloc(1, sizeof(struct tt_set_t)));

    if(!set)
    {
        PANIC(contxt);
        return;
    }

    set->type = DBG_ALLOC(strdup(str(option->children[0])));
    bool val = exists(option->children[1]);
    set->value = val ? DBG_ALLOC(strdup(str(option->children[1]))) : NULL;

    if(!set->type || (val && !set->value))
    {
        free(set->type);
        free(set->value);
        free(set);
        PANIC(contxt);
        return;
    }

    for(size_t i = 0; set->type[i]; i++)
    {
        // CBM enforces upper case, of a-z only. Other characters, such as
        // a-umlaut or guillemets, are kept as they are.
        if(set->type[i] >= 'a' && set->type[i] <= 'z')
        {
            set->type[i] = (char) (set->type[i] - 'a' + 'A');
        }
    }

    set->next = *head;
    *head = set;
}

//------------------------------------------------------------------------------
// Name:        h_tooltype_set_tooltype
// Description: n_tooltype helper. Set or delete tool types. Like the CBM
//              installer, the (settooltype)s are applied last first: its
//              SETTOOLTYPE puts each one on the front of a list (0x11e0a) and
//              0x4b64 walks that list from its head. So when two of them set
//              the same tool type, the first one in the script wins (the
//              HFMounter configuration script sets four tool types and then
//              removes them, and they stay). InstallerLG applied them in the
//              order of the script.
// Input:       entry_p contxt:     The execution context.
//              const char *file:   Disk object.
// Return:      -
//------------------------------------------------------------------------------
static void h_tooltype_set_tooltype(entry_p contxt, const char *file)
{
    LG_ASSERT(opt(contxt, OPT_SETTOOLTYPE) && file, LG_VOID);

    struct tt_set_t *head = NULL;

    for(size_t arg = 1; exists(C_ARG(arg)); arg++)
    {
        // Skip non-options.
        if(C_ARG(arg)->type == OPTION)
        {
            h_tooltype_set_option(contxt, &head, C_ARG(arg));
        }
    }

    // Nothing to apply, e.g. a (settooltype) in an (if) that isn't taken: the
    // CBM Installer still writes the icon back, see h_tooltype_rewrite().
    if(!head && NOT_ERR)
    {
        h_tooltype_rewrite(contxt, file);
    }

    // Apply them from the head of the list, the last one first.
    #if defined(AMIGA) && !defined(LG_TEST)
    if(head && NOT_ERR)
    {
        h_tooltype_write_sets(contxt, file, head);
    }
    #else
    for(const struct tt_set_t *set = head; set; set = set->next)
    {
        if(set->value)
        {
            // Create or update tool type.
            OUT("ct:%s:%s:%s\n", file, set->type, set->value);
        }
        else
        {
            // No value. Delete tool type.
            OUT("dt:%s:%s\n", file, set->type);
        }
    }
    #endif

    while(head)
    {
        struct tt_set_t *set = head;
        head = set->next;
        free(set->type);
        free(set->value);
        free(set->entry);
        free(set);
    }
}

//------------------------------------------------------------------------------
// (tooltype (prompt..) (help..) (dest..) (settooltype..) (setstack..)
//     (setdefaulttool..) (noposition) (confirm..) (safe))
//
//     modify an icon
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_tooltype(entry_p contxt)
{
    // Zero or more arguments / options.
    C_SANE(0, contxt);

    // We need an icon.
    if(!opt(contxt, OPT_DEST))
    {
        ERR(ERR_MISSING_OPTION, "dest");
        R_NUM(LG_FALSE);
    }

    // The (noposition) and (setposition) options are mutually exclusive. The
    // CBM installer 44.10 takes both without an error: (noposition) wins and
    // the rest is done (h_tooltype_set_position). So do we, unless @strict is
    // set.
    if(opt(contxt, OPT_NOPOSITION) && opt(contxt, OPT_SETPOSITION) &&
       get_num(contxt, "@strict"))
    {
        ERR(ERR_OPTION_MUTEX, "noposition/setposition");
        R_NUM(LG_FALSE);
    }

    // Get confirmation if necessary.
    if(opt(contxt, OPT_CONFIRM) && !h_confirm(contxt,
       str(opt(contxt, OPT_HELP)), "%s", str(opt(contxt, OPT_PROMPT))))
    {
        R_NUM(LG_FALSE);
    }

    // Succeed immediately if non-safe in pretend mode.
    if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
    {
        R_NUM(LG_TRUE);
    }

    // Destination file is 'dest'.info
    const char *file = str(opt(contxt, OPT_DEST));

    // Like the CBM installer, stop if working out an option failed, such as
    // too many values, (dest "a" "b"), or (dest (tackon "a")).
    if(DID_ERR)
    {
        R_NUM(LG_FALSE);
    }

    if(opt(contxt, OPT_SETSTACK))
    {
        h_tooltype_set_stack(contxt, file);
    }

    if(NOT_ERR && (opt(contxt, OPT_NOPOSITION) || opt(contxt, OPT_SETPOSITION)))
    {
        h_tooltype_set_position(contxt, file);
    }

    if(NOT_ERR && opt(contxt, OPT_SETDEFAULTTOOL))
    {
        h_tooltype_set_default_tool(contxt, file);
    }

    if(NOT_ERR && opt(contxt, OPT_SETTOOLTYPE))
    {
        h_tooltype_set_tooltype(contxt, file);
    }

    // No option that changes the icon, e.g. only (swapcolors), which the CBM
    // Installer ignores: it writes the icon back all the same, and so do we.
    if(NOT_ERR && !opt(contxt, OPT_SETSTACK) && !opt(contxt, OPT_NOPOSITION) &&
       !opt(contxt, OPT_SETPOSITION) && !opt(contxt, OPT_SETDEFAULTTOOL) &&
       !opt(contxt, OPT_SETTOOLTYPE))
    {
        h_tooltype_rewrite(contxt, file);
    }

    R_NUM(NOT_ERR ? LG_TRUE : LG_FALSE);
}

//------------------------------------------------------------------------------
// (transcript <string1> <string2>)
//     puts concatenated strings in log file
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_transcript(entry_p contxt)
{
    // One or more arguments.
    C_SANE(1, NULL);

    // Concatenate all children.
    char *msg = get_chlstr(contxt, false);

    // Make sure that we're not out of memory and that all children are valid.
    if((!msg && PANIC(contxt)) || DID_ERR)
    {
        free(msg);
        R_NUM(LG_FALSE);
    }

    // Write result to the log file.
    h_log(contxt, "%s\n", msg);

    // Free the temporary buffer and exit.
    free(msg);

    // h_log might fail silently.
    R_NUM(NOT_ERR ? LG_TRUE : LG_FALSE);
}

//------------------------------------------------------------------------------
// (rename <old> <new> (help..) (prompt..) (confirm..) (safe))
//     rename files
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_rename(entry_p contxt)
{
    // Two or more arguments / options.
    C_SANE(2, contxt);

    // Old and new file name.
    const char *old = str(C_ARG(1)), *new = str(C_ARG(2));

    // Return on abort or if the user doesn't confirm when (confirm) is set.
    if(opt(contxt, OPT_CONFIRM) && !h_confirm(contxt,
       str(opt(contxt, OPT_HELP)), "%s", str(opt(contxt, OPT_PROMPT))))
    {
        R_NUM(LG_FALSE);
    }

    // Is this a safe operation or are we not running in pretend mode?
    if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
    {
        R_NUM(-1);
    }

    // Are we going to rename a file/dir?
    if(!opt(contxt, OPT_DISK))
    {
        // Rename if target doesn't exist.
        if(h_exists(new) == LG_NONE && !DBG_ZERO(rename(old, new)))
        {
            h_log(contxt, tr(S_FRND), old, new);
            R_NUM(-1);
        }

        // Fail if target exists in strict mode.
        if(get_num(contxt, "@strict"))
        {
            ERR(ERR_RENAME_FILE, old);
        }

        R_NUM(LG_FALSE);
    }
    #if defined(AMIGA) && !defined(LG_TEST)
    // Rename volume.
    if(!Relabel(old, new))
    {
        // Failure.
        R_NUM(LG_FALSE);
    }
    #endif
    // Successfully relabeled volume.
    h_log(contxt, tr(S_FRND), old, new);
    R_NUM(-1);
}

//------------------------------------------------------------------------------
// Name:        h_log
// Description: Write formatted message to log file.
// Input:       entry_p contxt:     The execution context.
//              const char *fmt:    Message format string.
//              ...:                Format string varargs.
// Return:      -
//------------------------------------------------------------------------------
void h_log(entry_p contxt, const char *fmt, ...)
{
    // Validate input.
    LG_ASSERT(contxt && fmt, LG_VOID);

    if(!get_num(contxt, "@log"))
    {
        // Logging is disabled.
        return;
    }

    // Use the log file set in init(..) or by the user.
    FILE *file = DBG_FOPEN(h_fopen(contxt, get_str(contxt, "@log-file"), "a",
                           true));
    int cnt = -1;

    if(file)
    {
        // Line number and function name as prefix.
        cnt = fprintf(file, "[%d:%s] ", (int) contxt->id, contxt->name);

        // Append formatted string.
        if(cnt > 0)
        {
            va_list arg;
            va_start(arg, fmt);
            cnt = vfprintf(file, fmt, arg);
            va_end(arg);
        }

        h_fclose(&file);
    }

    // Could we open the file and write all data to it?
    if(cnt < 0)
    {
        ERR(ERR_WRITE_FILE, get_str(contxt, "@log-file"));
    }
}
