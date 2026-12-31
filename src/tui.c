//------------------------------------------------------------------------------
// tui.c:
//
// Text based user interface, used instead of MUI with the NOGUI switch, and
// always in the builds without MUI. The ui_* functions (ui.c) hand over to
// the tui_* functions here, written to
// use standard input and standard output. Each page shows its message and
// asks for an answer: a button, by its name or the start of it, Enter for the
// one in brackets, and '?' for help. Anything that has to do with the display
// is left out. Pages that ask for a value take one besides the buttons.
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "tui.h"
#include "file.h"
#include "resource.h"
#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(AMIGA) && !defined(LG_TEST)
# include <dos/dos.h>
# include <proto/dos.h>
# include <proto/exec.h>
#else
# include <unistd.h>
#endif

// The most options (askoptions) can have, one bit each.
#define LG_MAXOPTS 32

// What h_answer() gets besides buttons: a value, or the end of the input.
#define LG_ANS_VALUE -1
#define LG_ANS_END -2

// Pages of h_answer() that take values besides buttons. On LG_ANS_TEXT pages
// any text is a value, buttons are picked by their whole name only and text
// in quotes is the text inside. On LG_ANS_NUM pages, buttons are picked by
// any start of their name that no other button has, the rest is a value.
#define LG_ANS_TEXT 1
#define LG_ANS_NUM 2

// The size of a line read from standard input, and of a default cut down by
// h_dirpart(). Each page reads into a buffer of its own; tui_string(),
// tui_askdir() and tui_askfile() give back a copy that the caller owns.
#define LG_LINE (1 << 10)

//------------------------------------------------------------------------------
// Name:        h_break
// Description: Tell whether Ctrl-C has been pressed, and if so say so, as
//              AmigaDOS commands do ('***Break').
// Input:       -
// Return:      bool:   'true' on Ctrl-C.
//------------------------------------------------------------------------------
static bool h_break(void)
{
#if defined(AMIGA) && !defined(LG_TEST)
    // Get and clear the signal.
    if(SetSignal(0L, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)
    {
        fflush(stdout);
        PrintFault(ERROR_BREAK, NULL);
        return true;
    }
#endif

    return false;
}

//------------------------------------------------------------------------------
// Name:        h_line
// Description: Read a line from standard input. What doesn't fit in the
//              buffer is dropped. Lines that aren't typed, from a file, are
//              shown as if they were.
// Input:       char *inp:      A buffer of LG_LINE bytes, for the line.
// Return:      char *:         The line, without its newline, or NULL at the
//                              end of the input or on Ctrl-C.
//------------------------------------------------------------------------------
static char *h_line(char *inp)
{
    // Ctrl-C ends the input, as closing the window would. In a console,
    // Ctrl-C shows when a line is entered.
    if(h_break())
    {
        return NULL;
    }

    // Prompts end without a newline.
    fflush(stdout);

    // Answers typed in a console are on the screen already, answers from a
    // file are not.
#if defined(AMIGA) && !defined(LG_TEST)
    bool ech = IsInteractive(Input()) == DOSFALSE;
#else
    bool ech = !isatty(fileno(stdin));
#endif

    // End of input or error.
    if(!fgets(inp, LG_LINE, stdin))
    {
        // End the prompt's line, as Enter does in a console.
        if(ech)
        {
            printf("\n");
        }

        return NULL;
    }

    size_t len = strcspn(inp, "\n");

    // Drop the rest of a line too long for the buffer.
    if(!inp[len] && len == LG_LINE - 1)
    {
        int chr = getchar();

        while(chr != EOF && chr != '\n')
        {
            chr = getchar();
        }
    }

    // Remove the newline.
    inp[len] = '\0';

    // Ctrl-C while the line was typed.
    if(h_break())
    {
        return NULL;
    }

    // Show answers from a file as if they were typed, so that what comes next
    // starts on a line of its own.
    if(ech)
    {
        printf("%s\n", inp);
    }

    return inp;
}

//------------------------------------------------------------------------------
// Name:        h_number
// Description: Read a number from a string.
// Input:       const char *str:    The string.
//              int32_t *num:       Out: the number.
// Return:      bool:               'true' if the string is a number within
//                                  the range of int32_t, with nothing but
//                                  white space around it, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_number(const char *str, int32_t *num)
{
    char *end = NULL;

    // strtol() sets errno when out of range, it never clears it.
    errno = 0;
    long val = strtol(str, &end, 10);

    // Nothing that reads as a number.
    if(end == str)
    {
        return false;
    }

    // strtol() skips white space before the number, skip it after as well.
    while(isspace((unsigned char) *end))
    {
        end++;
    }

    // Trailing garbage isn't a number, and neither is a number out of range,
    // of long or, where long is wider, of int32_t.
    if(*end || errno == ERANGE || (long) (int32_t) val != val)
    {
        return false;
    }

    *num = (int32_t) val;
    return true;
}

//------------------------------------------------------------------------------
// Name:        h_count
// Description: Count the strings of a list.
// Input:       const char **nms:   NULL terminated list of strings.
// Return:      int32_t:            The number of strings.
//------------------------------------------------------------------------------
static int32_t h_count(const char **nms)
{
    int32_t cnt = 0;

    while(nms[cnt])
    {
        cnt++;
    }

    return cnt;
}

//------------------------------------------------------------------------------
// Name:        h_trim
// Description: Remove white space from both ends of a string, in place.
// Input:       char *str:  The string.
// Return:      char *:     The string without white space at its ends.
//------------------------------------------------------------------------------
static char *h_trim(char *str)
{
    // Skip leading white space.
    while(isspace((unsigned char) *str))
    {
        str++;
    }

    size_t len = strlen(str);

    // Cut trailing white space.
    while(len && isspace((unsigned char) str[len - 1]))
    {
        str[--len] = '\0';
    }

    return str;
}

//------------------------------------------------------------------------------
// Name:        h_page
// Description: Show the message of a page, after an empty line that keeps
//              the pages apart.
// Input:       const char *msg:    Message shown to the user.
// Return:      -
//------------------------------------------------------------------------------
static void h_page(const char *msg)
{
    printf("\n%s\n", msg ? msg : "");
}

//------------------------------------------------------------------------------
// Name:        h_answer
// Description: Show the buttons of a page and read the answer: a button,
//              picked by its name in any case, or Enter for the default one
//              (shown in brackets), or, on pages that take one, a value. '?'
//              shows the help text, if there is one, and asks again, as does
//              an answer that is neither.
// Input:       const char *hlp:    Help text, or NULL.
//              const char **btn:   NULL terminated list of button names.
//              int32_t def:        The index of the default button.
//              int32_t flg:        0 (buttons only), LG_ANS_TEXT or
//                                  LG_ANS_NUM.
//              const char **val:   Out: the value, in inp, or NULL with 0
//                                  as flg.
//              char *inp:          A buffer of LG_LINE bytes, for the answer.
// Return:      int32_t:            The index of the button, LG_ANS_VALUE for
//                                  a value, or LG_ANS_END at the end of the
//                                  input.
//------------------------------------------------------------------------------
static int32_t h_answer(const char *hlp, const char **btn, int32_t def,
                        int32_t flg, const char **val, char *inp)
{
    bool hlo = hlp && *hlp;

    for(;;)
    {
        // The buttons, and '?' if there's help to show.
        for(int32_t ndx = 0; btn[ndx]; ndx++)
        {
            printf(ndx == def ? (ndx ? " / [%s]" : "[%s]") : (ndx ? " / %s" :
                   "%s"), btn[ndx]);
        }

        printf("%s > ", hlo ? " / ?" : "");

        char *rsp = h_line(inp);

        // End of input.
        if(!rsp)
        {
            return LG_ANS_END;
        }

        rsp = h_trim(rsp);

        // Enter, the default button.
        if(!*rsp)
        {
            return def;
        }

        // Help.
        if(hlo && !strcmp(rsp, "?"))
        {
            printf("%s\n", hlp);
            continue;
        }

        size_t len = strlen(rsp);

        // Text in quotes is the text inside, a button's name or nothing too.
        if((flg & LG_ANS_TEXT) && len > 1 && rsp[0] == '"' &&
           rsp[len - 1] == '"')
        {
            rsp[len - 1] = '\0';
            *val = rsp + 1;
            return LG_ANS_VALUE;
        }

        int32_t hit = -1, cnt = 0;

        // Find the button: by its whole name, else, but not on text pages, by
        // any start of it.
        for(int32_t ndx = 0; btn[ndx]; ndx++)
        {
            // A whole name wins, even if it starts another one.
            if(!strcasecmp(rsp, btn[ndx]))
            {
                return ndx;
            }

            if(!(flg & LG_ANS_TEXT) && !strncasecmp(rsp, btn[ndx], len))
            {
                hit = cnt++ ? hit : ndx;
            }
        }

        // A button, if no other one starts the same way.
        if(cnt == 1)
        {
            return hit;
        }

        // A value, unless it could be more than one button.
        if(flg && !cnt)
        {
            *val = rsp;
            return LG_ANS_VALUE;
        }
    }
}

//------------------------------------------------------------------------------
// Name:        h_buttons
// Description: Show the buttons of a page that takes no values and return
//              what the one picked stands for.
// Input:       const char *hlp:    Help text, or NULL.
//              const char **btn:   NULL terminated list of button names.
//              int32_t def:        The index of the default button.
//              const inp_t *grc:   What each button stands for.
// Return:      inp_t:              One of grc, or G_EXIT at the end of the
//                                  input, as when the window is closed.
//------------------------------------------------------------------------------
static inp_t h_buttons(const char *hlp, const char **btn, int32_t def,
                       const inp_t *grc)
{
    char inp[LG_LINE];
    int32_t ans = h_answer(hlp, btn, def, 0, NULL, inp);

    return ans == LG_ANS_END ? G_EXIT : grc[ans];
}

//------------------------------------------------------------------------------
// Name:        h_list
// Description: Show a list of strings to pick from, numbered from 1. Empty
//              strings are hidden and get no number, like the options MUI
//              hides.
// Input:       const char **nms:   List of strings.
//              int32_t cnt:        The number of strings to show.
//              int32_t sel:        The selection: a bitmap with 'rad' false,
//                                  else the index of the string selected, or
//                                  -1 for none.
//              bool rad:           One string (radio buttons) or any number
//                                  (checkboxes).
// Return:      -
//------------------------------------------------------------------------------
static void h_list(const char **nms, int32_t cnt, int32_t sel, bool rad)
{
    int32_t num = 0;

    for(int32_t ndx = 0; ndx < cnt; ndx++)
    {
        // Hidden.
        if(!*nms[ndx])
        {
            continue;
        }

        // Selected?
        bool sld = rad ? ndx == sel : ((uint32_t) sel & (1u << ndx)) != 0;

        printf("  %d %s %s\n", (int) ++num, rad ? (sld ? "(*)" : "( )") :
               (sld ? "[x]" : "[ ]"), nms[ndx]);
    }
}

//------------------------------------------------------------------------------
// Name:        h_item
// Description: Find a string of a list by the number h_list() shows.
// Input:       const char **nms:   List of strings.
//              int32_t cnt:        The number of strings shown.
//              const char *str:    The number, as typed.
// Return:      int32_t:            The index of the string, or -1 if there's
//                                  no such number.
//------------------------------------------------------------------------------
static int32_t h_item(const char **nms, int32_t cnt, const char *str)
{
    int32_t num = 0;

    if(!h_number(str, &num))
    {
        return -1;
    }

    for(int32_t ndx = 0; ndx < cnt; ndx++)
    {
        // Hidden strings have no number.
        if(*nms[ndx] && --num == 0)
        {
            return ndx;
        }
    }

    return -1;
}

//------------------------------------------------------------------------------
// Name:        h_ask_text
// Description: Ask for a string: the default is shown in quotes, and Enter
//              keeps it. 'Abort' and 'Back' must be typed in full, any other
//              answer is the string, and text in quotes the text inside.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char *def:    Default value.
//              bool bck:           Enable back mode.
//              char **ret:         Out: the string, for the caller to free,
//                                  or NULL if out of memory.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
static inp_t h_ask_text(const char *msg, const char *hlp, const char *def,
                        bool bck, char **ret)
{
    const char *btn[] = { tr(S_PRCD), tr(bck ? S_BACK : S_ABRT), NULL },
               *val = def;
    char inp[LG_LINE];

    h_page(msg);
    printf("  \"%s\"\n", def);

    int32_t ans = h_answer(hlp, btn, 0, LG_ANS_TEXT, &val, inp);

    // The default, or what was typed, which is in inp.
    *ret = DBG_ALLOC(strdup(val));

    return ans == LG_ANS_END ? G_EXIT : ans == 1 ? G_ABORT : G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_init
// Description: Initialize the user interface. There is nothing to open.
// Input:       bool scr:   Use custom screen, not used.
// Return:      inp_t:      G_TRUE.
//------------------------------------------------------------------------------
inp_t tui_init(bool scr)
{
    (void) scr;

    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_exit
// Description: Close the user interface. There is nothing to close.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void tui_exit(void)
{
    // Whatever is left in the buffer.
    fflush(stdout);
}

//------------------------------------------------------------------------------
// Name:        tui_message
// Description: Show message, and wait for 'Proceed' or 'Abort' / 'Back'.
// Input:       const char *msg:    Message shown to the user.
//              bool bck:           Enable back mode.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_message(const char *msg, bool bck)
{
    const char *btn[] = { tr(S_PRCD), tr(bck ? S_BACK : S_ABRT), NULL };
    const inp_t grc[] = { G_TRUE, G_ABORT };

    h_page(msg);
    return h_buttons(NULL, btn, 0, grc);
}

//------------------------------------------------------------------------------
// Name:        tui_finish
// Description: Show final message, and wait for 'Ok'.
// Input:       const char *msg:    Message shown to the user.
// Return:      inp_t:              G_TRUE / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_finish(const char *msg)
{
    const char *btn[] = { tr(S_OKEY), NULL };
    const inp_t grc[] = { G_TRUE };

    h_page(msg);
    return h_buttons(NULL, btn, 0, grc);
}

//------------------------------------------------------------------------------
// Name:        tui_working
// Description: Show busy message.
// Input:       const char *msg:    Message shown to the user.
// Return:      inp_t:              G_TRUE.
//------------------------------------------------------------------------------
inp_t tui_working(const char *msg)
{
    printf("%s\n", msg);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_abort
// Description: Show message and abort, after 'Abort'.
// Input:       const char *msg:    Message shown to the user.
// Return:      -
//------------------------------------------------------------------------------
void tui_abort(const char *msg)
{
    const char *btn[] = { tr(S_ABRT), NULL };
    const inp_t grc[] = { G_ABORT };

    h_page(msg);
    (void) h_buttons(NULL, btn, 0, grc);
}

//------------------------------------------------------------------------------
// Name:        tui_choice
// Description: Get user selection of a single string out of a list of strings.
//              A number picks a string and proceeds, Enter proceeds with the
//              one selected.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char **nms:   List of strings.
//              int32_t all:        The number of choices, hidden ones
//                                  included: not used here.
//              int32_t def:        Default choice (0-index), negative for
//                                  none.
//              bool bck:           Enable back mode.
//              int32_t *ret:       Out: the choice (0-index), -1 for none.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_choice(const char *msg, const char *hlp, const char **nms,
                 int32_t all, int32_t def, bool bck, int32_t *ret)
{
    const char *btn[] = { tr(S_PRCD), tr(bck ? S_BACK : S_ABRT), NULL };
    (void) all;
    int32_t cnt = h_count(nms);

    // As in MUI, a negative default selects none, and the answer is -1 unless
    // one is picked. Any other default out of range selects the first.
    *ret = def < 0 ? -1 : (def < cnt ? def : 0);

    h_page(msg);

    for(;;)
    {
        h_list(nms, cnt, *ret, true);

        const char *val = NULL;
        char inp[LG_LINE];
        int32_t ans = h_answer(hlp, btn, 0, LG_ANS_NUM, &val, inp);

        // A value: the number of a string picks it and proceeds.
        if(ans == LG_ANS_VALUE)
        {
            int32_t ndx = h_item(nms, cnt, val);

            if(ndx < 0)
            {
                // No such number, ask again.
                continue;
            }

            *ret = ndx;
            ans = 0;
        }

        return ans == LG_ANS_END ? G_EXIT : ans == 1 ? G_ABORT : G_TRUE;
    }
}

//------------------------------------------------------------------------------
// Name:        tui_options
// Description: Get user selection of any number / combination of strings
//              from a list. Numbers, one or more, toggle strings, Enter
//              proceeds with those ticked.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char **nms:   List of strings from which to choose.
//                                  Empty strings are hidden.
//              int32_t def:        Default bitmap.
//              bool bck:           Enable back mode.
//              int32_t *ret:       Out: a bitmap representing the selection.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_options(const char *msg, const char *hlp, const char **nms,
                  int32_t def, bool bck, int32_t *ret)
{
    const char *btn[] = { tr(S_PRCD), tr(bck ? S_BACK : S_ABRT), NULL };
    int32_t cnt = h_count(nms);

    // Like MUI, show no more options than there are bits in the bitmap, and
    // give back the bits of the options only.
    cnt = cnt < LG_MAXOPTS ? cnt : LG_MAXOPTS;
    *ret = (int32_t) ((uint32_t) def &
                      (cnt < LG_MAXOPTS ? (1u << cnt) - 1 : ~0u));

    h_page(msg);

    for(;;)
    {
        h_list(nms, cnt, *ret, false);

        const char *val = NULL;
        char inp[LG_LINE];
        int32_t ans = h_answer(hlp, btn, 0, LG_ANS_NUM, &val, inp);

        // Buttons and the end of the input.
        if(ans != LG_ANS_VALUE)
        {
            return ans == LG_ANS_END ? G_EXIT : ans == 1 ? G_ABORT : G_TRUE;
        }

        // Toggle the options of the numbers, apart by spaces or commas.
        // What isn't the number of an option is left out.
        char *cur = (char *) val;

        while(*cur)
        {
            size_t len = strcspn(cur, " ,");
            char end = cur[len];

            cur[len] = '\0';

            int32_t ndx = h_item(nms, cnt, cur);

            if(ndx >= 0)
            {
                *ret = (int32_t) ((uint32_t) *ret ^ (1u << ndx));
            }

            cur += len + (end ? 1 : 0);
        }
    }
}

//------------------------------------------------------------------------------
// Name:        tui_bool
// Description: Get boolean value from user, e.g 'Yes' / 'No'.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char *yes:    True string.
//              const char *nay:    False string.
//              bool def:           The default: true for the true string,
//                                  the one Enter picks.
//              bool bck:           Enable back mode.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_bool(const char *msg, const char *hlp, const char *yes,
               const char *nay, bool def, bool bck)
{
    const char *btn[] = { yes, nay, tr(bck ? S_BACK : S_ABRT), NULL };
    const inp_t grc[] = { G_TRUE, G_FALSE, G_ABORT };

    h_page(msg);
    return h_buttons(hlp, btn, def ? 0 : 1, grc);
}

//------------------------------------------------------------------------------
// Name:        tui_string
// Description: Get string value from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char *def:    Default string value.
//              bool bck:           Enable back mode.
//              char **ret:         Out: string value from user, for the
//                                  caller to free.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_string(const char *msg, const char *hlp, const char *def,
                 bool bck, char **ret)
{
    return h_ask_text(msg, hlp, def, bck, ret);
}

//------------------------------------------------------------------------------
// Name:        tui_number
// Description: Get numerical value from user. A number within the range
//              proceeds with it, Enter with the default.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              int32_t min:        Minimum value.
//              int32_t max:        Maximum value.
//              int32_t def:        Default value.
//              bool bck:           Enable back mode.
//              int32_t *ret:       Out: return value.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_number(const char *msg, const char *hlp, int32_t min, int32_t max,
                 int32_t def, bool bck, int32_t *ret)
{
    const char *btn[] = { tr(S_PRCD), tr(bck ? S_BACK : S_ABRT), NULL };

    // Like MUI's slider, keep the default within the range.
    *ret = def < min ? min : (def > max ? max : def);

    h_page(msg);

    for(;;)
    {
        // The default and the range.
        printf("  %d (%d..%d)\n", (int) *ret, (int) min, (int) max);

        const char *val = NULL;
        char inp[LG_LINE];
        int32_t num = 0, ans = h_answer(hlp, btn, 0, LG_ANS_NUM, &val, inp);

        // A value: a number within the range proceeds with it.
        if(ans == LG_ANS_VALUE)
        {
            if(!h_number(val, &num) || num < min || num > max)
            {
                // Not a number within the range, ask again.
                continue;
            }

            *ret = num;
            ans = 0;
        }

        return ans == LG_ANS_END ? G_EXIT : ans == 1 ? G_ABORT : G_TRUE;
    }
}

//------------------------------------------------------------------------------
// Name:        h_radio
// Description: Show a group of radio buttons, numbered after 'num', or, if it
//              can't be changed, without numbers, as MUI shows it disabled.
// Input:       const char **nms:   The buttons.
//              int32_t cnt:        The number of buttons.
//              int32_t sel:        The index of the one selected.
//              int32_t num:        The number before the first button.
//              bool off:           Disabled.
// Return:      int32_t:            The number of the last button, 'num' if
//                                  disabled.
//------------------------------------------------------------------------------
static int32_t h_radio(const char **nms, int32_t cnt, int32_t sel, int32_t num,
                       bool off)
{
    for(int32_t ndx = 0; ndx < cnt; ndx++)
    {
        const char *mrk = ndx == sel ? "(*)" : "( )";

        if(off)
        {
            printf("    %s %s\n", mrk, nms[ndx]);
        }
        else
        {
            printf("  %d %s %s\n", (int) ++num, mrk, nms[ndx]);
        }
    }

    return num;
}

//------------------------------------------------------------------------------
// Name:        tui_welcome
// Description: Show welcome message and prompt for user level / installer
//              mode, on two pages as in MUI: the user level, from the minimum
//              one, then, above Novice, pretend mode and logging. A number
//              picks a level and proceeds; on the second page it selects and
//              the page is shown again. Enter proceeds. Note that the 'lvl',
//              'lgf', and 'prt' parameters act as both input and output.
// Input:       const char *msg:    Welcome message.
//              int32_t *lvl:       User level return and input value.
//              int32_t *lgf:       Log settings return and input value.
//              int32_t *prt:       Pretend mode return and input value.
//              int32_t min:        Minimum user level.
//              bool npr:           Disable pretend mode.
//              bool nlg:           Disable logging.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_welcome(const char *msg, int32_t *lvl, int32_t *lgf, int32_t *prt,
                  int32_t min, bool npr, bool nlg)
{
    const char *btn[] = { tr(S_PRCD), tr(S_ABRT), NULL },
               *lev[] = { tr(S_ULNV), tr(S_ULIN), tr(S_ULEX) },
               *pre[] = { tr(S_INRL), tr(S_INDR) },
               *log[] = { tr(S_NOLG), tr(S_SILG) };

    // As in MUI: from Average, Average and Expert only. At Expert all three,
    // but with no choice to be made.
    int32_t fst = min == 1 ? 1 : 0, sel = *lvl - fst, ans = 0;

    h_page(msg);

    for(;;)
    {
        (void) h_radio(lev + fst, 3 - fst, sel, 0, min == 2);

        const char *val = NULL;
        char inp[LG_LINE];
        ans = h_answer(NULL, btn, 0, LG_ANS_NUM, &val, inp);

        // A value: the number of a level picks it and proceeds.
        if(ans == LG_ANS_VALUE)
        {
            int32_t num = 0;

            if(min == 2 || !h_number(val, &num) || num < 1 ||
               num > 3 - fst)
            {
                // No such number, ask again.
                continue;
            }

            sel = num - 1;
            ans = 0;
        }

        break;
    }

    if(ans)
    {
        return ans == LG_ANS_END ? G_EXIT : G_ABORT;
    }

    *lvl = sel + fst;

    // Don't show logging and pretend mode settings to 'Novice' users.
    if(!*lvl)
    {
        return G_TRUE;
    }

    // Like MUI, start with the settings given, unless disabled.
    int32_t psl = npr ? 0 : *prt, lsl = nlg ? 0 : *lgf;

    printf("\n");

    for(;;)
    {
        // Numbered on from the end of the first group.
        int32_t mid = h_radio(pre, 2, psl, 0, npr);
        (void) h_radio(log, 2, lsl, mid, nlg);

        const char *val = NULL;
        char inp[LG_LINE];
        ans = h_answer(NULL, btn, 0, LG_ANS_NUM, &val, inp);

        // Buttons and the end of the input.
        if(ans != LG_ANS_VALUE)
        {
            break;
        }

        // A value: the number of a setting selects it.
        int32_t num = 0;

        if(h_number(val, &num) && num > 0)
        {
            if(num <= mid)
            {
                psl = num - 1;
            }
            else if(num <= mid + (nlg ? 0 : 2))
            {
                lsl = num - mid - 1;
            }
        }
    }

    if(ans)
    {
        return ans == LG_ANS_END ? G_EXIT : G_ABORT;
    }

    *prt = psl;
    *lgf = lsl;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_askdir
// Description: Get directory name from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool pth:           Allow non-existing default.
//              bool dsk:           Show drive list first.
//              bool asn:           Assigns can satisfy the request as well,
//                                  not used.
//              const char *def:    Default value.
//              bool bck:           Enable back mode.
//              char **ret:         Out: directory name, for the caller to
//                                  free.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_askdir(const char *msg, const char *hlp, bool pth, bool dsk, bool asn,
                 const char *def, bool bck, char **ret)
{
    bool vol = false;
    char dir[LG_LINE];

    (void) asn;

    // As in MUI, without (disk) and (newpath) the default is the nearest dir
    // that exists, as the CBM installer's requester gives it back.
    return h_ask_text(msg, hlp, dsk || pth ? def :
                      h_dirpart(def, true, &vol, dir, sizeof(dir)), bck, ret);
}

//------------------------------------------------------------------------------
// Name:        tui_askfile
// Description: Get filename from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool pth:           Allow non-existing default.
//              bool dsk:           Show drive list first.
//              const char *def:    Default value.
//              bool bck:           Enable back mode.
//              char **ret:         Out: file name, for the caller to free.
// Return:      inp_t:              G_TRUE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_askfile(const char *msg, const char *hlp, bool pth, bool dsk,
                  const char *def, bool bck, char **ret)
{
    bool vol = false;
    char dir[LG_LINE];

    // As in MUI, without (disk) and (newpath) the default is the nearest dir
    // that exists, with a '/' and the file's name if the file doesn't exist,
    // as the CBM installer's requester gives it back.
    return h_ask_text(msg, hlp, dsk || pth ? def :
                      h_dirpart(def, false, &vol, dir, sizeof(dir)), bck, ret);
}

//------------------------------------------------------------------------------
// Name:        tui_copyfiles_start
// Description: Start a file copy. With confirmation, as in MUI, the files to
//              copy are listed first, all marked [x]: numbers, one or more,
//              toggle them, and the ones left unmarked aren't copied.
// Input:       const char *msg:    Message to be shown.
//              const char *hlp:    Help text.
//              pnode_p lst:        List of files / directories.
//              bool cnf:           Confirmation.
//              bool bck:           Enable back mode.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_copyfiles_start(const char *msg, const char *hlp, pnode_p lst,
                          bool cnf, bool bck)
{
    int32_t cnt = 0;

    // Count the entries. Like the CBM installer (44.10), the list has the
    // source's own entries, or the (choices), not what is in a drawer, which
    // goes with it (h_entry).
    for(pnode_p cur = lst; cur; cur = cur->next)
    {
        cnt += h_entry(cur) ? 1 : 0;
    }

    // Without confirmation, the message of the copy page, if any.
    if(!cnf || !cnt)
    {
        if(msg && *msg)
        {
            printf("%s\n", msg);
        }

        return G_TRUE;
    }

    const char *btn[] = { tr(S_PRCD), tr(S_SKIP), tr(bck ? S_BACK : S_ABRT),
                          NULL };
    int32_t ans = 0;

    h_page(msg);

    // Entries are marked by their type while the page is shown: as it is to
    // copy, negated not to.
    for(;;)
    {
        int32_t num = 0;

        for(pnode_p cur = lst; cur; cur = cur->next)
        {
            if(h_entry(cur))
            {
                printf("  %d %s %s\n", (int) ++num, cur->type > 0 ? "[x]" :
                       "[ ]", h_entry_name(cur));
            }
        }

        const char *val = NULL;
        char inp[LG_LINE];
        ans = h_answer(hlp, btn, 0, LG_ANS_NUM, &val, inp);

        // Buttons and the end of the input.
        if(ans != LG_ANS_VALUE)
        {
            break;
        }

        // Toggle the entries of the numbers, apart by spaces or commas. What
        // isn't the number of an entry is left out.
        char *str = (char *) val;

        while(*str)
        {
            size_t len = strcspn(str, " ,");
            char end = str[len];

            str[len] = '\0';

            if(h_number(str, &num) && num > 0)
            {
                for(pnode_p cur = lst; cur; cur = cur->next)
                {
                    if(h_entry(cur) && --num == 0)
                    {
                        cur->type = -cur->type;
                        break;
                    }
                }
            }

            str += len + (end ? 1 : 0);
        }
    }

    // Like MUI, on 'Proceed' the entries not marked are left out, with all
    // that goes with them, a drawer with what's in it (h_entry_drop).
    // Otherwise they're all left as they were.
    for(pnode_p cur = lst; cur; cur = cur->next)
    {
        if(h_entry(cur) && cur->type < 0)
        {
            cur->type = -cur->type;

            if(!ans)
            {
                (void) h_entry_drop(cur);
            }
        }
    }

    return ans == LG_ANS_END ? G_EXIT : ans == 1 ? G_FALSE :
           ans == 2 ? G_ABORT : G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_copyfiles_setcur
// Description: Show the file being copied, one line each. Called for each
//              file, and while copying, so Ctrl-C stops the copy there, as
//              the 'Abort' button of MUI's copy page does.
// Input:       const char *cur:    Filename, NULL while copying.
//              bool nga:           Hide gauge, not used.
//              bool bck:           Enable back mode, not used.
// Return:      inp_t:              G_TRUE / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_copyfiles_setcur(const char *cur, bool nga, bool bck)
{
    (void) nga;
    (void) bck;

    // A new file. While it's being copied, cur is NULL.
    if(cur)
    {
        printf("  %s\n", cur);
    }

    // Ctrl-C quits, as closing the window would.
    return h_break() ? G_EXIT : G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_copyfiles_end
// Description: End file copy. Must be invoked after tui_copyfiles_start().
//              Nothing to show, the last file was the last line.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void tui_copyfiles_end(void)
{
}

//------------------------------------------------------------------------------
// Name:        tui_complete
// Description: Show progress, when it changes.
// Input:       int32_t com:    Progress in percent.
// Return:      -
//------------------------------------------------------------------------------
void tui_complete(int32_t com)
{
    // Nothing shown yet.
    static int32_t cur = -1;

    // Like MUI, which shows it in the window title, only a change is shown.
    if(com != cur)
    {
        cur = com;
        printf("%s: %d%%\n", tr(S_PGRS), (int) com);
    }
}

//------------------------------------------------------------------------------
// Name:        tui_confirm
// Description: Get user confirmation.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool bck:           Enable back mode.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_EXIT.
//------------------------------------------------------------------------------
inp_t tui_confirm(const char *msg, const char *hlp, bool bck)
{
    const char *btn[] = { tr(S_PRCD), tr(S_SKIP), tr(bck ? S_BACK : S_ABRT),
                          NULL };
    const inp_t grc[] = { G_TRUE, G_FALSE, G_ABORT };

    h_page(msg);
    return h_buttons(hlp, btn, 0, grc);
}

//------------------------------------------------------------------------------
// Name:        tui_error
// Description: Show error message, on standard error.
// Input:       int32_t line:       Line number, 0 when the error is not in
//                                  the script.
//              const char *type:   Error description.
//              const char *info:   Extra info, e.g. filename, or NULL.
// Return:      -
//------------------------------------------------------------------------------
void tui_error(int32_t line, const char *type, const char *info)
{
    // Keep the order of what has been shown.
    fflush(stdout);

    if(line > 0)
    {
        // As in MUI's error requester, "Line 1: Undefined function 'x'".
        fprintf(stderr, tr(S_LERR), (int) line, type, info ? info : "");
    }
    else
    {
        // No script line to name, e.g. a failed start.
        fprintf(stderr, "%s%s%s\n", type, info && *info ? ": " : "",
                info ? info : "");
    }
}

//------------------------------------------------------------------------------
// Name:        tui_effect
// Description: Show custom screen gradient. There is no screen.
// Input:       int32_t eff:    Type and position.
//              int32_t cl1:    Color 1.
//              int32_t cl2:    Color 2.
// Return:      -
//------------------------------------------------------------------------------
void tui_effect(int32_t eff, int32_t cl1, int32_t cl2)
{
    (void) eff;
    (void) cl1;
    (void) cl2;
}

//------------------------------------------------------------------------------
// Name:        tui_backdrop
// Description: Show a picture behind the installer. There is no screen to
//              show it on.
// Input:       const char *pic:    The picture.
//              int32_t mod:        G_BD_* mode.
// Return:      inp_t:              G_TRUE.
//------------------------------------------------------------------------------
inp_t tui_backdrop(const char *pic, int32_t mod)
{
    (void) pic;
    (void) mod;

    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_closemedia
// Description: Close a (showmedia). Nothing was shown.
// Input:       int32_t mid:    Media ID.
// Return:      inp_t:          G_TRUE.
//------------------------------------------------------------------------------
inp_t tui_closemedia(int32_t mid)
{
    (void) mid;

    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_setmedia
// Description: Perform a (setmedia) action. Nothing was shown.
// Input:       int32_t mid:        Media ID.
//              int32_t act:        Action, STM_*.
//              const char *par:    The string parameter (command), or NULL.
//              const int32_t *val: The number parameter (locate), or NULL.
// Return:      inp_t:              G_TRUE.
//------------------------------------------------------------------------------
inp_t tui_setmedia(int32_t mid, int32_t act, const char *par,
                   const int32_t *val)
{
    (void) mid;
    (void) act;
    (void) par;
    (void) val;

    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_showmedia
// Description: Show a media file. Media can't be shown in text: nothing
//              is shown.
// Input:       int32_t *mid:       Out: the media ID.
//              const char *mda:    The file.
//              int32_t act:        G_* flags.
// Return:      inp_t:              G_TRUE.
//------------------------------------------------------------------------------
inp_t tui_showmedia(int32_t *mid, const char *mda, int32_t act)
{
    (void) mda;
    (void) act;

    // Media IDs as MUI hands them out, for (setmedia) and (closemedia).
    static int32_t num;

    *mid = num++;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        tui_query_screen
// Description: Get screen properties. There is no screen: nothing is set.
// Input:       int32_t *width:     Out: width, not set.
//              int32_t *height:    Out: height, not set.
//              int32_t *depth:     Out: depth, not set.
//              int32_t *colors:    Out: number of colors, not set.
// Return:      -
//------------------------------------------------------------------------------
void tui_query_screen(int32_t *width, int32_t *height, int32_t *depth,
                      int32_t *colors)
{
    (void) width;
    (void) height;
    (void) depth;
    (void) colors;
}

//------------------------------------------------------------------------------
// Name:        tui_query_window
// Description: Get window properties. There is no window: nothing is set.
// Input:       int32_t *width:     Out: width, not set.
//              int32_t *height:    Out: height, not set.
//              int32_t *upper:     Out: upper border, not set.
//              int32_t *lower:     Out: lower border, not set.
//              int32_t *left:      Out: left border, not set.
//              int32_t *right:     Out: right border, not set.
// Return:      -
//------------------------------------------------------------------------------
void tui_query_window(int32_t *width, int32_t *height, int32_t *upper,
                      int32_t *lower, int32_t *left, int32_t *right)
{
    (void) width;
    (void) height;
    (void) upper;
    (void) lower;
    (void) left;
    (void) right;
}
