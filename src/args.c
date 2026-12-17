//------------------------------------------------------------------------------
// args.c:
//
// Functions for handling command line arguments and workbench tooltypes.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2023, Ola Söder. All rights reserved.
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "args.h"
#include "resource.h"
#include "strop.h"
#include "types.h"
#include "util.h"
#include "version.h"

#ifdef AMIGA
#include <proto/dos.h>
#include <proto/icon.h>
#include <proto/intuition.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#ifdef __amigaos4__
#include <dos/obsolete.h>
#endif
#endif

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *args[ARG_NUMBER_OF];

//------------------------------------------------------------------------------
// Name:        arg_switch
// Description: Tell switches from strings. Switches are booleans, set when
//              non-NULL. Their values are never copied or freed.
// Input:       size_t arg:     Argument index. Refer to ARG_* in args.h.
// Return:      'true' if the argument is a switch, 'false' otherwise.
//------------------------------------------------------------------------------
static bool arg_switch(size_t arg)
{
    return arg == ARG_NOLOG || arg == ARG_NOPRETEND || arg == ARG_SYNTAX;
}

//------------------------------------------------------------------------------
// Name:        arg_path
// Description: Set the script path, absolute if possible, and the home
//              directory, its drawer, unless we already have one.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
static void arg_path(void)
{
    if(args[ARG_SCRIPT])
    {
#if defined(AMIGA)
        BPTR lock = (BPTR) Lock(args[ARG_SCRIPT], ACCESS_READ);

        // Use script name if we fail to get the absolute path.
        if(!lock || !NameFromLock(lock, buf_get(B_KEY), buf_len()))
        {
            strncpy(buf_get(B_KEY), args[ARG_SCRIPT], buf_len());
        }

        // Lock might be invalid. The script might not exist.
        UnLock(lock);
#else
        // Like on Amiga systems, use the absolute path. arg_init() changes the
        // current directory to the home directory, so a relative path would
        // only work if the script was in the current directory to begin with.
#if defined(__MINGW32__)
        char *abs = _fullpath(NULL, args[ARG_SCRIPT], 0);
#else
        char *abs = realpath(args[ARG_SCRIPT], NULL);
#endif

        if(abs)
        {
            (void) snprintf(buf_get(B_KEY), buf_len(), "%s", abs);
            free(abs);
#if defined(__MINGW32__)
            // h_pathonly() only knows about '/' and ':'.
            for(char *chr = buf_get(B_KEY); *chr; chr++)
            {
                *chr = *chr == '\\' ? '/' : *chr;
            }
#endif
        }
        else
        {
            // Use script name if we fail to get the absolute path, the script
            // might not exist. Prepend './' to relative paths so that we have
            // a home directory, refer to h_pathonly().
            (void) snprintf(buf_get(B_KEY), buf_len(), "%s%s",
                            *args[ARG_SCRIPT] == '/' ? "" : "./",
                            args[ARG_SCRIPT]);
        }
#endif

        // Copy of the (hopefully) absolute script path.
        args[ARG_SCRIPT] = DBG_ALLOC(strdup(buf_put(B_KEY)));

        // The home directory already exists if we're invoked as project.
        if(!args[ARG_HOMEDIR])
        {
            args[ARG_HOMEDIR] = DBG_ALLOC(h_pathonly(buf_get(B_KEY)));
            (void) buf_put(B_KEY);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        arg_post
// Description: Postprocess arguments from WB and CLI.
// Input:       -
// Return:      'true' on success, 'false' otherwise.
//------------------------------------------------------------------------------
static bool arg_post(void)
{
    // We might not have a script but we must continue with the rest of the
    // strings in case those are tooltypes. Otherwise we'll free memory in
    // arg_done() that is already freed by FreeDiskObject in arg_wb().
    arg_path();

    // Copy string arguments. Note that we skip switches, these are interpreted
    // as booleans.
    for(size_t arg = ARG_APPNAME; arg < ARG_OLDDIR; arg++)
    {
        if(args[arg] && !arg_switch(arg))
        {
            args[arg] = DBG_ALLOC(strdup(args[arg]));
        }
    }

    // Script and home directory aren't optional.
    return args[ARG_SCRIPT] && args[ARG_HOMEDIR];
}

//------------------------------------------------------------------------------
// Name:        arg_cli
// Description: Get CLI arguments.
// Input:       int argc:       From main(), the number of arguments.
//              char **argv:    From main(), the array of arguments.
// Return:      'true' on success, 'false' otherwise.
//------------------------------------------------------------------------------
static bool arg_cli(int argc, char **argv)
{
    // Temp AxRT workaround until argument handling in AxRT is implemented.
#if defined(AMIGA) && !defined(__AXRT__)
    // Not used on Amiga.
    (void) argc;
    (void) argv;

    const char *tpl = "SCRIPT/A,APPNAME/K,MINUSER/K,DEFUSER/K,LANGUAGE/K,"
        "LOGFILE/K,APPBANNER/K,NOLOG/S,NOPRETEND/S,SYNTAX/S";

    // Use the builtin commandline parser.
    struct RDArgs *rda = (struct RDArgs *) ReadArgs(tpl, (IPTR *) args, NULL);

    // Postprocess parser output, even when ReadArgs fails.
    bool ret = arg_post();

    if(!rda)
    {
        // Invalid or missing arguments.
        fprintf(stderr, "%s\n", tpl);
        return false;
    };

    // ReadArgs struct not needed, a deep copy is done in arg_post().
    FreeArgs(rda);

    // Return the result of arg_post().
    return ret;
#else
    // On non-AMIGA systems, the script name and the SYNTAX switch are the only
    // arguments supported. Like ReadArgs(), accept the switch in any position.
    for(int arg = 1; arg < argc; arg++)
    {
        if(!strcasecmp(argv[arg], "SYNTAX"))
        {
            // Any non-NULL value means set. Refer to arg_switch().
            args[ARG_SYNTAX] = argv[arg];
        }
        else if(!args[ARG_SCRIPT])
        {
            args[ARG_SCRIPT] = argv[arg];
        }
    }

    if(!args[ARG_SCRIPT])
    {
        // Missing argument(s)
        fputs(tr(S_RQMS), stderr);
        return false;
    }

    // Copy and return.
    return arg_post();
#endif
}

#if defined(AMIGA)
//------------------------------------------------------------------------------
// Name:        arg_find_tts
// Description: Find tooltypes in string list.
// Input:       STRPTR *tts:    List of tooltype strings.
// Return:      -
//------------------------------------------------------------------------------
static void arg_find_tts(STRPTR *tts)
{
    // Is there an explicit script path?
    char *script = (char *) FindToolType(tts, "SCRIPT");

    // Override current script path if explicit non empty path exists.
    args[ARG_SCRIPT] = script && *script ? script : args[ARG_SCRIPT];

    // Leave the rest of the tooltypes as they are.
    args[ARG_APPNAME] = (char *) FindToolType((STRPTR *) tts, "APPNAME");
    args[ARG_MINUSER] = (char *) FindToolType((STRPTR *) tts, "MINUSER");
    args[ARG_DEFUSER] = (char *) FindToolType((STRPTR *) tts, "DEFUSER");
    args[ARG_LANGUAGE] = (char *) FindToolType((STRPTR *) tts, "LANGUAGE");
    args[ARG_LOGFILE] = (char *) FindToolType((STRPTR *) tts, "LOGFILE");
    args[ARG_APPBANNER] = (char *) FindToolType((STRPTR *) tts, "APPBANNER");
    args[ARG_NOLOG] = (char *) FindToolType((STRPTR *) tts, "NOLOG");
    args[ARG_NOPRETEND] = (char *) FindToolType((STRPTR *) tts, "NOPRETEND");
}
#endif

//------------------------------------------------------------------------------
// Name:        arg_wb
// Description: Get WB tooltype information.
// Input:       char **argv:    From main(), the array of arguments.
// Return:      'true' on success, 'false' otherwise.
//------------------------------------------------------------------------------
static bool arg_wb(char **argv)
{
#if defined(AMIGA)
    struct WBStartup *wb = (struct WBStartup *) argv;

    // We must be invoked using a tool or a project.
    if(!wb || (wb->sm_NumArgs != 1 && wb->sm_NumArgs != 2))
    {
        return false;
    }

    struct WBArg *arg = wb->sm_ArgList + wb->sm_NumArgs - 1;

    if(!arg)
    {
        return false;
    }

    // We have the script name and home directory if this is a 'project'. Save
    // project as ICON also, in case there's a tooltype that overrides SCRIPT
    // later on. The CBM implementation uses the project name as @icon, not
    // the script name.
    if(wb->sm_NumArgs == 2)
    {
        if(NameFromLock(arg->wa_Lock, buf_get(B_KEY), buf_len()))
        {
            args[ARG_HOMEDIR] = DBG_ALLOC(strdup(buf_get(B_KEY)));
        }

        args[ARG_SCRIPT] = arg->wa_Name;

        if(arg->wa_Name && AddPart(buf_get(B_KEY), arg->wa_Name, buf_len()))
        {
            args[ARG_ICON] = DBG_ALLOC(strdup(buf_get(B_KEY)));
        }

        (void) buf_put(B_KEY);
    }

    // Change to icon directory and get tool types if we can.
    BPTR old = CurrentDir(arg->wa_Lock);
    struct DiskObject *dob = (struct DiskObject *) GetDiskObject(arg->wa_Name);

    if(dob && dob->do_ToolTypes)
    {
        arg_find_tts(dob->do_ToolTypes);
    }

    // Postprocess WB info and go back. We'll crash if we don't.
    bool ret = arg_post();

    // Started from our own icon without a SCRIPT tooltype. The user picks the
    // script from the menu, refer to gui_pick() and arg_script().
    if(!ret && wb->sm_NumArgs == 1 && !args[ARG_SCRIPT])
    {
        ret = true;
    }

#if defined(AMIGA)
    if(!ret)
    {
        struct EasyStruct req =
        {
            .es_StructSize = sizeof(struct EasyStruct),
            .es_Flags = 0,
            .es_Title = "InstallerLG",
            .es_TextFormat = "Version " VER(_VER_),
            .es_GadgetFormat = "OK"
        };

        EasyRequestArgs(NULL, &req, NULL, NULL);
    }
#endif

    (void) CurrentDir(old);

    if(dob)
    {
        FreeDiskObject(dob);
    }

    return ret;
#else
    (void) argv;
    return false;
#endif
}

//------------------------------------------------------------------------------
// Name:        arg_init
// Description: Initialization. Must be invoked before arg_get(). This will
//              allocate resources that must be free:d by calling arg_done().
// Input:       int argc:       From main(), the number of arguments.
//              char **argv:    From main(), the array of arguments.
// Return:      'true' on success, 'false' otherwise.
//------------------------------------------------------------------------------
bool arg_init(int argc, char **argv)
{
    // Save argc, used later to determine whether we are invoked from CLI or WB.
    arg_argc(argc);

    // Save current directory so that we can go back on exit.
    if(DBG_ADDR(getcwd(buf_get(B_KEY), buf_len())) == buf_get(B_KEY))
    {
        args[ARG_OLDDIR] = DBG_ALLOC(strdup(buf_put(B_KEY)));
    }

    // Invoked from CLI or WB.
    bool init = argc ? arg_cli(argc, argv) : arg_wb(argv);

    // Go to script working directory and return. Without a script, refer to
    // arg_wb(), arg_script() does that later. Temp AxRT workaround until
    // argument handling in AxRT is implemented.
    return init && (!args[ARG_SCRIPT] || (args[ARG_HOMEDIR]
#ifndef __AXRT__
        && !chdir(args[ARG_HOMEDIR])
#endif
    ));
}

//------------------------------------------------------------------------------
// Name:        arg_script
// Description: Set the script picked after the start, refer to gui_pick().
//              Like a script given as SCRIPT, its drawer becomes the home
//              directory and the current directory.
// Input:       const char *drawer: The drawer of the script.
//              const char *file:   The name of the script.
// Return:      'true' on success, 'false' otherwise.
//------------------------------------------------------------------------------
bool arg_script(const char *drawer, const char *file)
{
    // Only once, and only if we have none.
    if(args[ARG_SCRIPT] || args[ARG_HOMEDIR] || !drawer || !file || !*file)
    {
        return false;
    }

    size_t len = strlen(drawer) + strlen(file) + 2;
    char *path = DBG_ALLOC(malloc(len));

    if(!path)
    {
        return false;
    }

#if defined(AMIGA)
    strcpy(path, drawer);

    // Join drawer and file the Amiga way, ':' and '/'.
    if(!AddPart(path, file, len))
    {
        free(path);
        return false;
    }
#else
    size_t dln = strlen(drawer);
    (void) snprintf(path, len, "%s%s%s", drawer,
                    dln && drawer[dln - 1] != '/' ? "/" : "", file);
#endif

    // The absolute path and the home directory, as for SCRIPT. arg_path()
    // replaces the path with a copy, NULL if we're out of memory.
    args[ARG_SCRIPT] = path;
    arg_path();
    free(path);

    return args[ARG_SCRIPT] && args[ARG_HOMEDIR]
#ifndef __AXRT__
        && !chdir(args[ARG_HOMEDIR])
#endif
    ;
}

//------------------------------------------------------------------------------
// Name:        arg_get
// Description: Get argument.
// Input:       int ndx:    Argument index. Refer to ARG_* enum in arg.h.
// Return:      char *:     Argument as null terminated string if argument
//                          exists / is set, NULL otherwise.
//------------------------------------------------------------------------------
char *arg_get(int ndx)
{
    // Return what we have within bounds or NULL. The return value can be NULL
    // even though ndx is within bounds if the argument doesn't exist.
    return ndx >= 0 && ndx < ARG_NUMBER_OF ? args[ndx] : NULL;
}

//------------------------------------------------------------------------------
// Name:        arg_argc
// Description: Get / set argument count.
// Input:       int argc:   Positive values to set the number of arguments,
//                          negative values to get the number of arguments.
// Return:      int:        Number of arguments.
//------------------------------------------------------------------------------
int arg_argc(int argc)
{
    // We start of by assuming WB, argc == 0.
    static int narg;

    // Store non-negative values.
    if(argc >= 0)
    {
        narg = argc;
    }

    // Return current value.
    return narg;
}

//------------------------------------------------------------------------------
// Name:        arg_done
// Description: Free resources allocated by arg_init().
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void arg_done(void)
{
    // Go back to the directory where we started. Don't rely on the existence
    // of these strings, we might be out of memory. If we don't have a home dir
    // then we've never changed directory in the first place.
    if(args[ARG_HOMEDIR] && args[ARG_OLDDIR])
    {
        chdir(args[ARG_OLDDIR]);
    }

    // Free what we have allocated. Note that we skip switches, these are
    // non-valid pointers interpreted as booleans.
    for(size_t arg = ARG_SCRIPT; arg < ARG_NUMBER_OF; arg++)
    {
        if(!arg_switch(arg))
        {
            free(args[arg]);
        }
    }
}
