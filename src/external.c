//------------------------------------------------------------------------------
// external.c:
//
// Execution of external scripts / binaries
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "debug.h"
#include "error.h"
#include "eval.h"
#include "external.h"
#include "file.h"
#include "resource.h"
#include "ui.h"
#include "util.h"
#include <stdio.h>
#include <unistd.h>

#ifdef AMIGA
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#endif

#if defined(AMIGA) && !defined(LG_TEST)
# include <exec/ports.h>
# include <proto/exec.h>
# include <proto/rexxsyslib.h>
# include <rexx/storage.h>
// The base of rexxsyslib.library, opened by h_sendrexx() when a script sends
// a command. On MorphOS the start-up code opens it.
# if defined(__amigaos3__) || defined(__amigaos4__) || defined(__AROS__)
#  define LG_REXX_OPEN
# endif
# if defined(__amigaos3__) || defined(__AROS__)
   struct RxsLib *RexxSysBase;
# endif
# ifdef __amigaos4__
   struct Library *RexxSysBase;
   struct RexxSysIFace *IRexxSys;
# endif
#endif

#include <string.h>

// The return code of (sendrexx) when there is no such port, or when the
// command can't be sent, as ARexx gives for a failure (RC_FATAL).
#define LG_REXX_FAIL 20

//------------------------------------------------------------------------------
// h_run - n_run / n_execute / n_rexx helper
//------------------------------------------------------------------------------
static entry_p h_run(entry_p contxt, const char *pre, const char *dir)
{
    // One or more arguments.
    C_SANE(1, con(contxt));

    entry_p otx      = con(contxt),
            prompt   = opt(otx, OPT_PROMPT),
            help     = opt(otx, OPT_HELP),
            confirm  = opt(otx, OPT_CONFIRM),
            safe     = opt(otx, OPT_SAFE),
            back     = opt(otx, OPT_BACK);

    // Error status.
    int32_t err = LG_FALSE;

    // Do we need confirmation?
    if(confirm)
    {
        inp_t grc = ui_confirm(str(prompt), str(help), back != false);

        // Is the back option available?
        if(back)
        {
            // On abort execute.
            if(grc == G_ABORT)
            {
                return resolve(back);
            }
        }

        // FIXME
        if(grc == G_ABORT || grc == G_EXIT)
        {
            HALT;
        }

        // Not confirmed: the command is skipped and, like the CBM installer
        // 44.10 (RUN 0x11ec0), the result is 1, as for any command that
        // isn't run.
        if(grc != G_TRUE)
        {
            R_NUM(LG_TRUE);
        }
    }

    // Command / script. Merge all and insert space between arguments. Once,
    // for running and for the log: the arguments may ask the user.
    char *all = get_chlstr(contxt, true);

    // Exit on OOM.
    LG_ASSERT(all, end());

    // Is this call safe to run or are we not in pretend mode?
    if(safe || !get_num(contxt, "@pretend"))
    {
        char *cmd = DBG_ALLOC(strdup(all));

        if(!cmd && PANIC(contxt))
        {
            free(all);
            return end();
        }

        // DOS / Arexx script?
        if(pre)
        {
            size_t len = strlen(cmd) + strlen(pre) + 2;
            char *tmp = DBG_ALLOC(malloc(len));

            if(!tmp && PANIC(contxt))
            {
                free(cmd);
                free(all);
                return end();
            }

            // Prepend prefix to command string.
            snprintf(tmp, len, "%s %s", pre, cmd);
            free(cmd);
            cmd = tmp;
        }

        // Working dir.
        char *cwd = NULL;

        // If we have a valid destination dir, change to that directory. We're
        // not treating errors as such.
        if(dir && *dir && h_exists(dir))
        {
            // Try to get current working dir before changing to the new dir
            // Save the old one so that we can go back afterwards.
            if(getcwd(buf_raw(), buf_len()) == buf_raw() && !chdir(dir))
            {
                cwd = buf_raw();
            }
        }

#ifdef AMIGA
        // No input needed.
        BPTR inp = (BPTR) Open("NIL:", MODE_OLDFILE);

        // Can this fail?
        if(inp)
        {
# ifndef LG_TEST
            // No output needed.
            BPTR out = (BPTR) Open("NIL:", MODE_OLDFILE);
# else
            BPTR out = Output();
# endif
            // Can this fail?
            if(out)
            {
# if (defined(__amigaos4__) || defined(__AROS__)) && !defined(LG_TEST)
                // No error output either. Without SYS_Error, OS 4 and AROS
                // send it to this process's Error(), and DOS opens a console
                // window for it when there's none, as when started from
                // Workbench: Copy's "Cannot open ... for output" or the
                // shell's "failed returncode 20" then covers everything, and
                // stays. Installer 53.2 shows none.
                // SystemTags may be a macro: no directives in its arguments.
                BPTR ero = (BPTR) Open("NIL:", MODE_OLDFILE);
                Tag etg = ero ? SYS_Error : TAG_IGNORE;
# else
                BPTR ero = 0;
                Tag etg = TAG_IGNORE;
# endif
                // Execute whatever we have in cmd. Like the CBM installer
                // (43.3 and 44.10), use the user shell, not the boot shell.
                err = SystemTags
                (
                    cmd,
                    SYS_Input, inp,
                    SYS_Output, out,
                    etg, ero,
                    SYS_UserShell, TRUE,
                    TAG_END
                );

                // On error, get secondary status.
                if(err)
                {
                    LONG ioe = IoErr();

                    // Expose IoErr to script.
                    set_num(contxt, "@ioerr", ioe);
                }

# ifndef LG_TEST
                // We probably don't need to close NIL: but it doesn't hurt.
                Close(out);
# endif
                if(ero)
                {
                    Close(ero);
                }
            }
            else
            {
                // Unknown error.
                err = -1;
            }

            // We probably don't need to close NIL: but it doesn't hurt.
            Close(inp);
        }
        else
        {
            // Unknown error.
            err = -1;
        }
#else /* !AMIGA */
        if(pre)
        {
            // DOS or Arexx script.
            OUT("%s%s\n", cmd, dir ? dir : "");
        }
        else
        {
            system(cmd);
        }
#endif /* AMIGA */
        // Go back to where we started if we've changed directory.
        if(cwd && chdir(cwd))
        {
            // The rug was swept away from us.
            ERR(ERR_NO_SUCH_FILE_OR_DIR, cwd);
        }

        // OK == 0. Only fail in 'strict' mode.
        if(err && get_num(contxt, "@strict"))
        {
            ERR(ERR_EXEC, cmd);
        }

        // Free concatenation.
        free(cmd);
    }
    else
    {
        // Pretend mode and not safe: not run. Like the CBM installer 44.10
        // (RUN 0x11e70 / 0x11ed0, EXECUTE and REXX alike), the result is then
        // 1, not 0: scripts that take a non zero result as a failure stop
        // in a dry run.
        err = LG_TRUE;
    }

    // Write an explanation of what we just did / tried to do to the log file:
    // the whole command, as the CBM installer does, not its first part.
    h_log(contxt, tr(S_XCTD), all);
    free(all);

    // Success or failure.
    R_NUM(err);
}

//------------------------------------------------------------------------------
// (execute <arg> (help..) (prompt..) (confirm) (safe))
//     execute script file
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_execute(entry_p contxt)
{
    return h_run(contxt, "execute", get_str(contxt, "@execute-dir"));
}

//------------------------------------------------------------------------------
// (rexx <arg> (help..) (prompt..) (confirm..) (safe))
//     execute ARexx script
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_rexx(entry_p contxt)
{
    return h_run(contxt, "rx", NULL);
}

//------------------------------------------------------------------------------
// (run <arg> (help..) (prompt..) (confirm..) (safe))
//     execute program
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_run(entry_p contxt)
{
    return h_run(contxt, NULL, get_str(contxt, "@execute-dir"));
}

//------------------------------------------------------------------------------
// Name:        h_sendrexx
// Description: n_sendrexx helper. Send a command to an ARexx port and wait for
//              the reply.
// Input:       const char *port:   The name of the public port.
//              const char *cmd:    The command.
//              bool code:          The command is ARexx code, for the port
//                                  REXX, as RX runs a string in quotes.
//              char **res:         The result, allocated, or NULL if the
//                                  host gave none.
//              bool *snt:          'true' if the command was sent.
//              bool *qit:          'true' if the user ended the installation
//                                  while we waited for the reply.
// Return:      int32_t:            The return code of the host, or 20 if
//                                  there is no such port or the command
//                                  couldn't be sent.
//------------------------------------------------------------------------------
static int32_t h_sendrexx(const char *port, const char *cmd, bool code,
                          char **res, bool *snt, bool *qit)
{
    *res = NULL;
    *snt = false;
    *qit = false;

#if defined(AMIGA) && !defined(LG_TEST)
    int32_t rc = LG_REXX_FAIL;

# ifdef LG_REXX_OPEN
    RexxSysBase = (void *) OpenLibrary((CONST_STRPTR) "rexxsyslib.library", 36);

    if(!RexxSysBase)
    {
        return rc;
    }

#  ifdef __amigaos4__
    IRexxSys = (struct RexxSysIFace *) GetInterface(RexxSysBase, "main", 1,
                                                    NULL);

    if(!IRexxSys)
    {
        CloseLibrary(RexxSysBase);
        return rc;
    }
#  endif /* __amigaos4__ */
# endif /* LG_REXX_OPEN */

    // The reply comes back to a port of our own. A program that the command
    // starts, such as one sent to the port REXX, has InstallerLG's own ARexx
    // port as its host: its commands, such as GET, come to InstallerLG.
    struct MsgPort *rpl = CreateMsgPort();
    // AROS takes the host's name as STRPTR, the others as CONST_STRPTR.
    struct RexxMsg *msg = rpl ? CreateRexxMsg(rpl, NULL,
                                              (STRPTR) ui_rexx_port())
                              : NULL;
    void *arg = msg ? CreateArgstring((CONST_STRPTR) cmd, (ULONG) strlen(cmd))
                    : NULL;

    if(arg)
    {
        // A command, with a result string if the host has one.
# ifdef __AROS__
        msg->rm_Args[0] = (IPTR) arg;
# else
        msg->rm_Args[0] = arg;
# endif
        msg->rm_Action = RXCOMM | RXFF_RESULT | (code ? RXFF_STRING : 0);

        // The port may go away at any time, so find it and send the command
        // while nothing else runs. Not to a port of our own, InstallerLG's
        // ARexx port: with NOGUI no one would answer while we wait for the
        // reply, and a script has its variables at hand anyway.
        Forbid();
        struct MsgPort *dst = FindPort((CONST_STRPTR) port);

        if(dst && dst->mp_SigTask == (void *) FindTask(NULL))
        {
            dst = NULL;
        }

        if(dst)
        {
            PutMsg(dst, (struct Message *) msg);
        }

        Permit();

        if(dst)
        {
            // Wait for the reply, while the GUI goes on answering, its ARexx
            // port too: the host may be a program that asks InstallerLG for
            // the script's variables, or sets them. The result, if any, is
            // ours to free. If the user ends the installation meanwhile, the
            // reply must still come before its port goes.
            *snt = true;
            *qit = ui_rexx_wait((uint32_t) 1 << rpl->mp_SigBit) != G_TRUE;
            WaitPort(rpl);
            (void) GetMsg(rpl);
            rc = (int32_t) msg->rm_Result1;

            if(!rc && msg->rm_Result2)
            {
                void *val = (void *) (IPTR) msg->rm_Result2;
                *res = DBG_ALLOC(strdup((const char *) val));
                DeleteArgstring(val);
            }
        }

        DeleteArgstring(arg);
    }

    if(msg)
    {
        DeleteRexxMsg(msg);
    }

    if(rpl)
    {
        DeleteMsgPort(rpl);
    }

# ifdef LG_REXX_OPEN
#  ifdef __amigaos4__
    DropInterface((struct Interface *) IRexxSys);
#  endif /* __amigaos4__ */
    CloseLibrary((struct Library *) RexxSysBase);
# endif /* LG_REXX_OPEN */

    return rc;
#else
    // Elsewhere, and in the tests, a host named ECHO gives the command back,
    // one named FAIL fails (RC_ERROR) and there are no other ports, REXX for
    // ARexx code included.
    (void) code;

    if(!strcmp(port, "ECHO"))
    {
        *snt = true;
        *res = DBG_ALLOC(strdup(cmd));
        return 0;
    }

    *snt = !strcmp(port, "FAIL");
    return *snt ? 10 : LG_REXX_FAIL;
#endif /* AMIGA && !LG_TEST */
}

//------------------------------------------------------------------------------
// Name:        h_rexxsend
// Description: n_sendrexx / n_rexxeval helper: send a command, or ARexx code,
//              and give back the result. The return code goes in @rexx-rc:
//              the host's, 20 if there is no such port, and 0 if nothing is
//              sent. Only with @strict set is a return code other than 0 an
//              error.
// Input:       entry_p contxt: The execution context.
//              bool code:      ARexx code, the only argument, run by RexxMast
//                              (the port REXX); else a port and a command.
// Return:      entry_p:        The result, "" if there is none.
//------------------------------------------------------------------------------
static entry_p h_rexxsend(entry_p contxt, bool code)
{
    // Nothing sent so far.
    set_num(contxt, "@rexx-rc", 0);

    // Return on abort or if the user doesn't confirm when (confirm) is set.
    // The prompt is text, not a format.
    if(opt(contxt, OPT_CONFIRM) && !h_confirm(contxt,
       str(opt(contxt, OPT_HELP)), "%s", str(opt(contxt, OPT_PROMPT))))
    {
        R_EST;
    }

    // Nothing is sent in pretend mode unless it's safe.
    if(!opt(contxt, OPT_SAFE) && get_num(contxt, "@pretend"))
    {
        R_EST;
    }

    const char *port = code ? "REXX" : str(C_ARG(1)),
               *cmd = str(C_ARG(code ? 1 : 2));
    char *res = NULL;
    bool snt = false, qit = false;
    int32_t rc = h_sendrexx(port, cmd, code, &res, &snt, &qit);

    // Tell the script how it went, and write what was sent to the log file.
    set_num(contxt, "@rexx-rc", rc);

    if(snt)
    {
        h_log(contxt, tr(S_RXSN), cmd, port);
    }

    // The user ended the installation while we waited.
    if(qit)
    {
        free(res);
        HALT;
        R_EST;
    }

    // Only an error when the script wants it to be: the command if the host
    // failed it, else the port it couldn't be sent to.
    if(rc && get_num(contxt, "@strict"))
    {
        free(res);
        ERR(snt ? ERR_EXEC : ERR_REXX_SEND, snt ? cmd : port);
        R_EST;
    }

    // The result, or "" if there is none.
    R_STR(res ? res : DBG_ALLOC(strdup("")));
}

//------------------------------------------------------------------------------
// (sendrexx <port> <command> (help..) (prompt..) (confirm..) (safe))
//     send a command to an ARexx port, return the result
//
// An InstallerLG extension, refer to InstallerLG.guide and h_rexxsend().
//------------------------------------------------------------------------------
entry_p n_sendrexx(entry_p contxt)
{
    // Two arguments and options.
    C_SANE(2, contxt);

    return h_rexxsend(contxt, false);
}

//------------------------------------------------------------------------------
// (rexxeval <code> (help..) (prompt..) (confirm..) (safe))
//     run ARexx code, return its result
//
// An InstallerLG extension, refer to InstallerLG.guide and h_rexxsend(). The
// code goes to RexxMast as a string program, as RX runs one in quotes, with
// InstallerLG as its host: (rexxeval "RETURN UPPER('abc')") is "ABC", and
// (rexxeval "OPTIONS RESULTS; 'GET @default-dest'; RETURN RESULT") asks
// InstallerLG.
//------------------------------------------------------------------------------
entry_p n_rexxeval(entry_p contxt)
{
    // One argument and options.
    C_SANE(1, contxt);

    return h_rexxsend(contxt, true);
}

//------------------------------------------------------------------------------
// Name:        h_rexxport
// Description: n_rexxport helper. Open a public ARexx port, wait for one
//              command, answer it with return code 0 and close the port.
// Input:       const char *name:   The name of the port.
//              char **cmd:         The command, allocated, or NULL.
//              bool *qit:          'true' if the user ended the installation
//                                  while we waited.
// Return:      int32_t:            0 once a command came, 20 if the port
//                                  couldn't be opened, e.g. if the name is
//                                  taken, and 5 if nothing came.
//------------------------------------------------------------------------------
static int32_t h_rexxport(const char *name, char **cmd, bool *qit)
{
    *cmd = NULL;
    *qit = false;

    if(!*name)
    {
        return LG_REXX_FAIL;
    }

#if defined(AMIGA) && !defined(LG_TEST)
    int32_t rc = LG_REXX_FAIL;

# ifdef LG_REXX_OPEN
    RexxSysBase = (void *) OpenLibrary((CONST_STRPTR) "rexxsyslib.library", 36);

    if(!RexxSysBase)
    {
        return rc;
    }

#  ifdef __amigaos4__
    IRexxSys = (struct RexxSysIFace *) GetInterface(RexxSysBase, "main", 1,
                                                    NULL);

    if(!IRexxSys)
    {
        CloseLibrary(RexxSysBase);
        return rc;
    }
#  endif /* __amigaos4__ */
# endif /* LG_REXX_OPEN */

    struct MsgPort *port = CreateMsgPort();
    char *pnm = port ? DBG_ALLOC(strdup(name)) : NULL;

    if(pnm)
    {
        // The name must be free, and stay ours from the look to the add.
        port->mp_Node.ln_Name = pnm;
        port->mp_Node.ln_Pri = 0;
        Forbid();
        bool tkn = FindPort((CONST_STRPTR) pnm) != NULL;

        if(!tkn)
        {
            AddPort(port);
        }

        Permit();

        if(!tkn)
        {
            struct RexxMsg *msg = NULL;
            rc = 5;

            // Wait, the GUI and its own ARexx port answering meanwhile, until
            // an ARexx message comes. Anything else is sent back as it came.
            while(!*cmd && !*qit)
            {
                msg = (struct RexxMsg *) GetMsg(port);

                if(!msg)
                {
                    *qit = ui_rexx_wait((uint32_t) 1 << port->mp_SigBit) !=
                           G_TRUE;
                    continue;
                }

                if(IsRexxMsg(msg))
                {
                    const char *arg = (const char *) msg->rm_Args[0];
                    *cmd = DBG_ALLOC(strdup(arg ? arg : ""));
                    rc = *cmd ? 0 : LG_REXX_FAIL;
                    msg->rm_Result1 = *cmd ? 0 : 10;
                    msg->rm_Result2 = 0;
                }

                ReplyMsg((struct Message *) msg);
            }

            // Close the port. Commands that came meanwhile fail, as they would
            // if it weren't there.
            Forbid();
            RemPort(port);

            while((msg = (struct RexxMsg *) GetMsg(port)) != NULL)
            {
                if(IsRexxMsg(msg))
                {
                    msg->rm_Result1 = LG_REXX_FAIL;
                    msg->rm_Result2 = 0;
                }

                ReplyMsg((struct Message *) msg);
            }

            Permit();
        }

        free(pnm);
    }

    if(port)
    {
        DeleteMsgPort(port);
    }

# ifdef LG_REXX_OPEN
#  ifdef __amigaos4__
    DropInterface((struct Interface *) IRexxSys);
#  endif /* __amigaos4__ */
    CloseLibrary((struct Library *) RexxSysBase);
# endif /* LG_REXX_OPEN */

    return rc;
#else
    // Elsewhere, and in the tests, the name BUSY is taken, and any other port
    // gets its own name as its command.
    if(!strcmp(name, "BUSY"))
    {
        return LG_REXX_FAIL;
    }

    *cmd = DBG_ALLOC(strdup(name));
    return *cmd ? 0 : LG_REXX_FAIL;
#endif /* AMIGA && !LG_TEST */
}

//------------------------------------------------------------------------------
// (rexxport <name>)
//     open an ARexx port, wait for one command and return it
//
// An InstallerLG extension, refer to InstallerLG.guide. The command is
// answered with return code 0 at once; a script that has more to say sends it
// with (sendrexx). The window and InstallerLG's own ARexx port go on answering
// while (rexxport) waits, so the client can GET and SET the script's variables
// first. The return code goes in @rexx-rc: 0 once a command came, 20 if the
// port couldn't be opened (an error with @strict set). Closing the window
// ends the installation, after asking, as on a page.
//------------------------------------------------------------------------------
entry_p n_rexxport(entry_p contxt)
{
    // One argument, no options.
    C_SANE(1, NULL);

    const char *name = str(C_ARG(1));
    char *cmd = NULL;
    bool qit = false;
    int32_t rc = h_rexxport(name, &cmd, &qit);

    set_num(contxt, "@rexx-rc", rc);

    // The user ended the installation while we waited.
    if(qit)
    {
        free(cmd);
        HALT;
        R_EST;
    }

    if(rc && get_num(contxt, "@strict"))
    {
        free(cmd);
        ERR(ERR_REXX_PORT, name);
        R_EST;
    }

    // The command, or "" if none came.
    R_STR(cmd ? cmd : DBG_ALLOC(strdup("")));
}
