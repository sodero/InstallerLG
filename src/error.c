//------------------------------------------------------------------------------
// error.c:
//
// Functions for setting, getting and communicating errors.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "error.h"
#include "ui.h"
#include "util.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef AMIGA
#include <proto/dos.h>
#endif

//------------------------------------------------------------------------------
// Name:        h_error_str
// Description: Translate error code to a human readable description.
// Input:       err_t type:         Type of error.
// Return:      const char *:       Error description.
//------------------------------------------------------------------------------
static const char *h_error_str(err_t err)
{
    const char *des[] =
    {
        "No error",                              // ERR_NONE
        "Halt",                                  // ERR_HALT
        "Abort",                                 // ERR_ABORT
        "Reset",                                 // ERR_RESET
        "Parse error",                           // ERR_PARSE
        "Internal error",                        // ERR_PANIC
        "Buffer overflow",                       // ERR_OVERFLOW
        "Read error",                            // ERR_READ
        "Could not read from file",              // ERR_READ_FILE
        "Could not read directory",              // ERR_READ_DIR
        "Could not write to file",               // ERR_WRITE_FILE
        "Could not create directory",            // ERR_WRITE_DIR
        "Could not rename file",                 // ERR_RENAME_FILE
        "Could not delete file",                 // ERR_DELETE_FILE
        "Version not found",                     // ERR_NO_VERSION
        "Not a file",                            // ERR_NOT_A_FILE
        "Not a directory",                       // ERR_NOT_A_DIR
        "No such file or directory",             // ERR_NO_SUCH_FILE_OR_DIR
        "Could not get file / dir permissions",  // ERR_GET_PERM
        "Could not set file / dir permissions",  // ERR_SET_PERM
        "Could not execute command",             // ERR_EXEC
        "Could not create / remove assign",      // ERR_ASSIGN
        "Undefined function",                    // ERR_UNDEF_FNC
        "Undefined variable",                    // ERR_UNDEF_VAR
        "Max recursion depth exceeded",          // ERR_MAX_DEPTH
        "Missing option",                        // ERR_MISSING_OPTION
        "Nothing to do",                         // ERR_NOTHING_TO_DO
        "Division by zero",                      // ERR_DIV_BY_ZERO
        "Invalid format string",                 // ERR_FMT_INVALID
        "Format string type mismatch",           // ERR_FMT_MISMATCH
        "Missing format string arguments",       // ERR_FMT_MISSING
        "Unused format string arguments",        // ERR_FMT_UNUSED
        "No such item",                          // ERR_NO_ITEM
        "Invalid application name",              // ERR_INVALID_APP
        "Invalid name of volume",                // ERR_INVALID_VOLUME
        "Invalid assign",                        // ERR_INVALID_ASSIGN
        "Options are mutually exclusive",        // ERR_OPTION_MUTEX
        "Too many arguments",                    // ERR_MAX_ARGS
        "Symbol name expected",                  // ERR_NOT_A_SYMBOL
        "Too few arguments",                     // ERR_MIN_ARGS
        "Empty clause not allowed",              // ERR_EMPTY_CLAUSE
        "Invalid parameter for statement",       // ERR_BAD_OPTION
        "Invalid value",                         // ERR_VAL_INVALID
        "Could not send to ARexx port",          // ERR_REXX_SEND
        "Could not open ARexx port",             // ERR_REXX_PORT
        "Exit"                                   // ERR_EXIT
    };

    return des[err <= ERR_EXIT ? err : ERR_VAL_INVALID];
}

//------------------------------------------------------------------------------
// Name:        error_str
// Description: Translate error code to a human readable description.
// Input:       err_t type:         Type of error.
// Return:      const char *:       Error description.
//------------------------------------------------------------------------------
const char *error_str(err_t err)
{
    return h_error_str(err);
}

//------------------------------------------------------------------------------
// Name:        error_code
// Description: Translate an error to the code (trap) returns, like the CBM
//              Installer: 1 abort, 2 out of memory, 3 error in the script, 4
//              DOS error, 5 bad parameter data, 0 no error.
// Input:       err_t err:          Type of error.
// Return:      int32_t:            Error code.
//------------------------------------------------------------------------------
int32_t error_code(err_t err)
{
    switch(err)
    {
    case ERR_NONE:
    case ERR_HALT:
    case ERR_EXIT:
    case ERR_RESET:
        return 0;

    // (abort).
    case ERR_ABORT:
        return 1;

    // Out of memory.
    case ERR_PANIC:
        return 2;

    // DOS errors.
    case ERR_READ:
    case ERR_READ_FILE:
    case ERR_READ_DIR:
    case ERR_WRITE_FILE:
    case ERR_WRITE_DIR:
    case ERR_RENAME_FILE:
    case ERR_DELETE_FILE:
    case ERR_NOT_A_FILE:
    case ERR_NOT_A_DIR:
    case ERR_NO_SUCH_FILE_OR_DIR:
    case ERR_GET_PERM:
    case ERR_SET_PERM:
    case ERR_EXEC:
    case ERR_REXX_SEND:
    case ERR_REXX_PORT:
    case ERR_ASSIGN:
    case ERR_INVALID_VOLUME:
    case ERR_INVALID_ASSIGN:
        return 4;

    // Bad parameter data.
    case ERR_OVERFLOW:
    case ERR_VAL_INVALID:
        return 5;

    // Errors in the script.
    default:
        return 3;
    }
}

//------------------------------------------------------------------------------
// Name:        h_ioerr
// Description: Get the AmigaDOS error code of a DOS error, for @ioerr. On
//              AmigaOS from IoErr(), elsewhere by translating errno, and from
//              the type of error if neither tells.
// Input:       err_t type:         Type of error.
// Return:      int32_t:            AmigaDOS error code, 0 if unknown.
//------------------------------------------------------------------------------
static int32_t h_ioerr(err_t type)
{
    // Found by InstallerLG, not by a failing call.
    switch(type)
    {
    case ERR_NO_SUCH_FILE_OR_DIR:
        return 205;                     // ERROR_OBJECT_NOT_FOUND

    case ERR_NOT_A_FILE:
    case ERR_NOT_A_DIR:
        return 212;                     // ERROR_OBJECT_WRONG_TYPE

    default:
        break;
    }

    #ifdef AMIGA
    LONG ioe = IoErr();

    if(ioe)
    {
        return (int32_t) ioe;
    }
    #else
    switch(errno)
    {
    case ENOMEM:
        return 103;                     // ERROR_NO_FREE_STORE

    case EBUSY:
    case ETXTBSY:
        return 202;                     // ERROR_OBJECT_IN_USE

    case EEXIST:
        return 203;                     // ERROR_OBJECT_EXISTS

    case ENOENT:
        return 205;                     // ERROR_OBJECT_NOT_FOUND

    case EFBIG:
        return 207;                     // ERROR_OBJECT_TOO_LARGE

    case ENAMETOOLONG:
        return 210;                     // ERROR_INVALID_COMPONENT_NAME

    case ENOTDIR:
    case EISDIR:
        return 212;                     // ERROR_OBJECT_WRONG_TYPE

    case EROFS:
        return 214;                     // ERROR_DISK_WRITE_PROTECTED

    case EXDEV:
        return 215;                     // ERROR_RENAME_ACROSS_DEVICES

    case ENOTEMPTY:
        return 216;                     // ERROR_DIRECTORY_NOT_EMPTY

    case ELOOP:
        return 217;                     // ERROR_TOO_MANY_LEVELS

    case ENODEV:
    case ENXIO:
        return 218;                     // ERROR_DEVICE_NOT_MOUNTED

    case ENOSPC:
        return 221;                     // ERROR_DISK_FULL

    // EACCES, EPERM and the rest, see below.
    default:
        break;
    }
    #endif

    // Protection, judging by what failed.
    switch(type)
    {
    case ERR_DELETE_FILE:
        return 222;                     // ERROR_DELETE_PROTECTED

    case ERR_WRITE_FILE:
    case ERR_WRITE_DIR:
    case ERR_RENAME_FILE:
    case ERR_SET_PERM:
        return 223;                     // ERROR_WRITE_PROTECTED

    case ERR_READ:
    case ERR_READ_FILE:
    case ERR_READ_DIR:
    case ERR_GET_PERM:
        return 224;                     // ERROR_READ_PROTECTED

    default:
        return 0;
    }
}

//------------------------------------------------------------------------------
// Name:        error_get_ioerr
// Description: Get the AmigaDOS error code of the last failing DOS call, from
//              IoErr(). Elsewhere than on the Amiga, 0.
// Input:       -
// Return:      int32_t:            The error code.
//------------------------------------------------------------------------------
int32_t error_get_ioerr(void)
{
    #ifdef AMIGA
    return (int32_t) IoErr();
    #else
    return 0;
    #endif
}

//------------------------------------------------------------------------------
// Name:        error_set_ioerr
// Description: Set the AmigaDOS error code that IoErr() gives and the Shell's
//              Why shows. Elsewhere than on the Amiga, nothing is done.
// Input:       int32_t ioe:        The error code.
// Return:      -
//------------------------------------------------------------------------------
void error_set_ioerr(int32_t ioe)
{
    #ifdef AMIGA
    SetIoErr((LONG) ioe);
    #else
    (void) ioe;
    #endif
}

//------------------------------------------------------------------------------
// Name:        h_error_msg
// Description: Put the message of a trapped error in @error-msg, the way the
//              CBM Installer does: "<description>: <info>".
// Input:       entry_p contxt:     The execution context.
//              err_t type:         Type of error.
//              const char *info:   Error information.
//------------------------------------------------------------------------------
static void h_error_msg(entry_p contxt, err_t type, const char *info)
{
    const char *des = h_error_str(type);
    size_t len = strlen(des) + (info ? strlen(info) : 0) + 3;
    char *msg = DBG_ALLOC(malloc(len));

    if(!msg)
    {
        return;
    }

    if(info && *info)
    {
        snprintf(msg, len, "%s: %s", des, info);
    }
    else
    {
        snprintf(msg, len, "%s", des);
    }

    // Taking ownership of 'msg'.
    set_str(contxt, "@error-msg", msg);
}

//------------------------------------------------------------------------------
// Name:        error
// Description: Function used to set / get / communicate errors.
// Input:       int32_t line:       Line number.
//              err_t type:         Type of error to set, or ERR_NONE to get
//                                  status.
//              const char *info:   A message describing the problem in a way
//                                  that makes sense to the user.
// Return:      err_t:              The current state.
//------------------------------------------------------------------------------
err_t error(entry_p contxt, int32_t line, err_t type, const char *info)
{
    // Last error.
    static err_t last;

    if(type == ERR_NONE)
    {
        // Return current state.
        return last;
    }

    // Clear state or proper error?
    last = (type == ERR_RESET) ? ERR_NONE : type;

    // RESET, ABORT, HALT or EXIT.
    if(type <= ERR_RESET || type == ERR_EXIT)
    {
        return last;
    }

    // Dump context if in PANIC.
    if(type == ERR_PANIC)
    {
        dump(contxt);
        return type;
    }

    // Like the CBM Installer, a DOS error sets @ioerr. (run) and (execute) set
    // it themselves, and (sendrexx) and (rexxport) have @rexx-rc instead.
    if(contxt && error_code(type) == 4 && type != ERR_EXEC &&
       type != ERR_REXX_SEND && type != ERR_REXX_PORT)
    {
        int32_t ioe = h_ioerr(type);

        if(ioe)
        {
            set_num(contxt, "@ioerr", ioe);
        }
    }

    // Show error in window / console unless trap mode is active. A trapped
    // error puts its message in @error-msg instead, like the CBM Installer.
    if(get_num(contxt, "@trap") == LG_FALSE)
    {
        ui_error(line, h_error_str(type), info);
    }
    else if(contxt)
    {
        h_error_msg(contxt, type, info);
    }

    return last;
}
