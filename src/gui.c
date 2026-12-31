//------------------------------------------------------------------------------
// gui.c:
//
// MUI based GUI. The ui_* functions (ui.c) call it unless NOGUI is given. The
// host and test builds have only the text based user interface (tui.c).
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "args.h"
#include "debug.h"
#include "gui.h"
#include "resource.h"
#include "types.h"
#include "util.h"
#include "version.h"

#if defined(AMIGA) && !defined(LG_TEST)
# include <graphics/gfxbase.h>
# include <graphics/rpattr.h>
# include <libraries/asl.h>
# include <libraries/gadtools.h>
# include <libraries/mui.h>
# if !defined(__VBCC__) && !defined(__amigaos4__)
#  include <proto/alib.h>
# endif
# ifndef __MORPHOS__
#  if !defined(__VBCC__) && !defined(__amigaos4__) && !defined(__amigaos3__)
#   include <proto/debug.h>
#  else
#   include <datatypes/datatypesclass.h>
#  endif
# else
#  include <clib/debug_protos.h>
# endif
# include <proto/exec.h>
# include <proto/datatypes.h>
# include <datatypes/datatypesclass.h>
# include <datatypes/pictureclass.h>
# include <datatypes/textclass.h>
# include <intuition/gadgetclass.h>
# include <intuition/icclass.h>
# include <intuition/imageclass.h>
# include <proto/dos.h>
# include <proto/graphics.h>
# include <proto/intuition.h>
# include <proto/muimaster.h>
# include <proto/utility.h>
// The base of muimaster.library, opened by gui_init(), not by the start-up
// code, which on AmigaOS 3 would stop with an error if there were no MUI, also
// when it isn't used (NOGUI).
# if defined(__amigaos3__) || defined(__amigaos4__)
   struct Library *MUIMasterBase;
# endif
# ifdef __amigaos4__
#  include <dos/obsolete.h>
   struct MUIMasterIFace *IMUIMaster;
# endif
// (effect) in true color on an RTG screen of more than 256 colors, with
// cybergraphics.library, or on AmigaOS 3 Picasso96API.library. Opened for the
// effect only, here on AmigaOS 3 and 4, and not by the start-up code: without
// them the effect is drawn with pens.
# if (defined(__amigaos3__) || defined(__amigaos4__) || \
      defined(__MORPHOS__) || (defined(__AROS__) && !defined(__AXRT__))) && \
     !defined(__VBCC__)
#  define LG_FX_RGB
#  include <cybergraphx/cybergraphics.h>
#  include <proto/cybergraphics.h>
#  if defined(__amigaos3__) || defined(__amigaos4__)
   struct Library *CyberGfxBase;
#  endif
#  ifdef __amigaos4__
   struct CyberGfxIFace *ICyberGfx;
#  endif
// A (backdrop) picture's alpha channel, mixed with what's under it on a true
// color screen (24 or 32 bits a pixel), on MorphOS, AROS and AmigaOS 4;
// everywhere else nothing is done with it: what the system's datatype draws
// is shown, opaque (the user, 2026-12-29 on IRC, to that proposal: "accepted.
// go for that"). AmigaOS 3.9's picture.datatype keeps no alpha.
#  ifndef __amigaos3__
#   define LG_BD_ALPHA
#  endif
#  ifdef __amigaos3__
#   include <proto/Picasso96.h>
   struct Library *P96Base;
#  endif
# endif
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <sys/time.h>
#ifndef __GNUC__
# define __attribute__(a)
#endif

#if defined(AMIGA) && !defined(LG_TEST)
//------------------------------------------------------------------------------
// MUI
//------------------------------------------------------------------------------
#ifdef __MORPHOS__
# define DISPATCH_GATE(C) &C ## Gate
# define DISPATCH_ARGS void
# define DISPATCH_HEAD \
  Class *cls = (Class *) REG_A0; \
  Object *obj = (Object *) REG_A2; \
  Msg msg = (Msg) REG_A1
# define CLASS_DEF(C) \
  static IPTR C ## Dispatch (void); \
  struct MUI_CustomClass * C ## Class; \
  const struct EmulLibEntry C ## Gate = \
  { TRAP_LIB, 0, (void (*) (void)) C ## Dispatch }; \
  struct C ## Data
# define BOOPSI_DEF(C) \
  static IPTR C ## Dispatch (void); \
  Class * C ## Class; \
  const struct EmulLibEntry C ## Gate = \
  { TRAP_LIB, 0, (void (*) (void)) C ## Dispatch }; \
  struct C ## Data
#else
# if !defined(__VBCC__) && !defined(__amigaos4__) && !defined(__amigaos3__)
#  define DoSuperNew(C,O,...) DoSuperNewTags(C,O,NULL,__VA_ARGS__)
# else
#  if defined(__amigaos4__)
#   include <stdarg.h>
Object *STDARGS VARARGS68K DoSuperNew(struct IClass *cl, Object *obj, ...)
{
    Object *rc;
    va_list args;
    struct opSet msg;

    va_start(args, obj);
    msg.MethodID = OM_NEW;
    msg.ops_AttrList = va_getlinearva(args, struct TagItem *);
    msg.ops_GInfo = NULL;
    rc = (Object *) DoSuperMethodA(cl, obj, (Msg)&msg);
    va_end(args);

    return rc;
}
#  elif defined(__amigaos3__)
#   include <stdarg.h>
Object *DoSuperNew(struct IClass *cl, Object *obj, ...)
{
    Object *rc;
    va_list args;

    va_start(args, obj);
    rc = (Object *) DoSuperMethod(cl, obj, OM_NEW, args, NULL);
    va_end(args);

    return rc;
}
#  endif
# endif
# define DISPATCH_HEAD
# ifdef __amigaos3__
#  define DISPATCH_ARGS Class *cls __asm("a0"), Object *obj __asm("a2"), \
  Msg msg __asm("a1")
# else
#  define DISPATCH_ARGS Class *cls, Object *obj, Msg msg
# endif
# define DISPATCH_GATE(C) C ## Dispatch
# define CLASS_DEF(C) \
  struct MUI_CustomClass * C ## Class; \
  struct C ## Data
# define BOOPSI_DEF(C) \
  Class * C ## Class; \
  struct C ## Data
#endif
#define DISPATCH(C) static IPTR C ## Dispatch (DISPATCH_ARGS)
#define CLASS_DATA(C) C ## Data
#define TAGBASE_LG (TAG_USER | 27<<16)
#define MUIDSP static IPTR

//------------------------------------------------------------------------------
// Debug and logging macros
//------------------------------------------------------------------------------
#ifdef __amigaos4__
# define KPrintF DebugPrintF
#endif
// %ld and long: KPrintF reads %d as 16 bits on m68k, which printed line 0;
// long, not LONG, matches %ld on 64-bit AROS too.
#define GPUT(E,S) KPrintF((CONST_STRPTR)"%s:\t%s\t(%s:%ld)\n",E,S,__func__,\
    (long) __LINE__)
#define GERR(S) GPUT("ERR",S)

//------------------------------------------------------------------------------
// IG - Installer window
//------------------------------------------------------------------------------
static Object *Win;

//------------------------------------------------------------------------------
// IG - An open (showmedia): a picture in an MUI window, or any other datatype
// object, in an Intuition window of its own unless it's a sound or music.
//------------------------------------------------------------------------------
struct IGMedia
{
    struct IGMedia *Next;
    IPTR ID;
    Object *Pic;
    Object *DTO;
    struct Window *Win;
    char Title[80];

    // A window with a border: its scrollers (IGScroll), the four arrows and
    // two props, the window's gadgets, the arrows' images and the screen's
    // DrawInfo that the images draw with.
    Object *Scroll;
    Object *Gad[6];
    Object *Img[4];
    struct DrawInfo *Dri;
};

// (effect): colors in a gradient on an RTG screen, all of them in its last
// pass's blocks of FX_BLOCK pixels, the size of the squares of the grid of the
// pens on the screen too; the last pass's blocks on a native (planar) screen,
// with half the colors for each doubling of the block; the size of the radial
// effect's table; and a square of the grid whose pen isn't known.
#define FX_COLORS 32
#define FX_BLOCK  8
#define FX_NATIVE 16

//------------------------------------------------------------------------------
// IG - Class members
//------------------------------------------------------------------------------
CLASS_DEF(IG)
{
    // Open media, and the message port that their windows share, served by
    // an input handler.
    struct IGMedia *Media;
    struct MsgPort *MediaPort;
    struct MUI_InputHandlerNode MediaInput;

    // Backdrop screen / window, and what (effect) left on the window: a pen
    // for each square of FX_BLOCK pixels, FX_NONE where it isn't known.
    struct Screen *Scr;
    struct Window *Win;
    UWORD *FxOn;

    // The picture that (backdrop) put on the window, kept with its pens until
    // the next one or the end, and whether it's still there; the last (effect)
    // that drew a gradient, if one did, for drawing it again around the next
    // picture, without placing the window again.
    Object *Back;
    bool BackOn, FxSet, FxAgain;
    IPTR FxEff, FxCl1, FxCl2;

    // The last (effect) asked for, of any type, if one was: the same again
    // does nothing (gui_effect).
    bool FxAsked;
    int32_t FxAskEff, FxAskCl1, FxAskCl2;

    // The pens that the last (effect) got on a palette screen, released by
    // the next one (IGEffect), and the color map they belong to.
    struct ColorMap *FxCm;
    LONG FxPen[FX_COLORS];
    int FxPens;

    // Widgets.
    Object *ExpertLevel, *UserLevel, *Levels, *Progress, *Pretend, *Bottom, *String,
        *Number, *Empty, *Text, *List, *Log, *Top, *Ask, *Yes, *No, *AbortYes,
        *Abort, *AbortOnly, *AbortRun, *YesNo;

    // Menu items: Project/About..., About MUI..., Quit, Settings/MUI....
    Object *MenuAbout, *MenuAboutMUI, *MenuQuit, *MenuMUI;

    // The space that keeps the width (IGKeep), and the width 44.10's window
    // has (h_main_geometry), 0 if unknown.
    Object *Keep;
    LONG Want;

    // The box that scrolls a top text too tall for the screen (IGTall), its
    // virtual group and its text, shown in place of Text while it holds one
    // (IGSetText).
    Object *Tall, *TallVirt, *TallText;
    bool TallOn;

    // The pager below the text is hidden, while a tall text on a bare page
    // has its room (IGBare). Kept here, not read back: with get() of
    // MUIA_ShowMe, the box got the pager's room twice on 3.9, and the window
    // was too tall for the screen (the test machine, 551a0b7).
    bool PagerOff;

    // Is the window asleep since the last answer (IGWait)? MUIA_Window_Sleep
    // nests, so it's set and cleared once each.
    bool Asleep;

    // Is (copyfiles) copying (IGCopyFilesStart to IGCopyFilesEnd)? A
    // confirmation it asks for meanwhile, such as whether to overwrite a file,
    // interrupts its progress page, which IGConfirm puts back afterwards.
    bool Copying;

    // Where (effect) put the installer window (G_POSITION), kept there by
    // h_window_keep as pages make it larger, and the size it was placed with.
    IPTR Place;
    LONG PlaceW, PlaceH;

    // The last answer of (askdir) and (askfile) (IGAskFile), as long as the
    // string gadget allows, and the window's title with the progress
    // (IGComplete). Two buffers: MUI keeps the title's pointer and draws it
    // again whenever the title bar is redrawn, so an answer written over it
    // became the title.
    char Buf[PATH_MAX];
    char Title[1 << 8];

    // The file name shown in the gauge. The gauge keeps a pointer to its
    // text, not a copy.
    char Cur[1 << 8];

    // The number of lines the top text was last laid out for (0 before the
    // first time), and the progress shown in the title plus one (0 before
    // the first time).
    size_t Lines;
    IPTR Complete;

    // The vertical weight of the top pager, see IGPagerWeight: kept here
    // rather than read back, which not every MUI may answer.
    IPTR PagerWeight;

    // The page that is up, for the ARexx port (h_rexx): its kind (h_page_none
    // between pages), its text and items, and the number of pages shown so
    // far. Set by the methods that show a page while they run (IGPageBegin)
    // and IGPageSet.
    const char *PageKind, *PageText;
    const char *const *PageItems;
    unsigned long PageNum;

    // The buttons IGWait waits for, while it waits for an answer, for the
    // ARexx port: the return id of the first one and how many (0 the rest of
    // the time); and the one an ARexx command pressed (h_rexx_press), until
    // IGWait has it.
    IPTR WaitFirst, WaitRange, Pressed;

    // The gadget that holds the value of the page that waits, for the ARexx
    // port's ANSWER (h_rexx_answer): the radio buttons of an ASKCHOICE, the
    // slider of an ASKNUMBER, the string of an ASKSTRING, ASKDIR or ASKFILE;
    // or the check boxes of an ASKOPTIONS, one for each of its choices, and
    // how many. Set by the methods of those pages while they wait.
    Object *Answer, **AnswerBox;
    size_t AnswerBoxes;

    // The columns that hold the check boxes of a long ASKOPTIONS (IGColumns),
    // or NULL when they are in one, on the page itself.
    Object *Columns;

    // The spaces left and right of Empty, that centre what's in it; they give
    // the columns all the width (h_spread).
    Object *Around[2];

    // The radio buttons of a long ASKCHOICE, in columns (h_choices), and how
    // many; none when the choices are in one, MUI's radio class.
    Object *Choice[32];
    size_t Choices;

    // The script, whose variables the ARexx port reads (gui_init), and its
    // last answer to ITEMS (h_rexx_items).
    entry_p Script;
    char *ItemsBuf;

    // Have the buttons their notifications (IGInit)? Has a layout once not
    // come in time, so that IGSettle waits no more? When did a copy last
    // look for input (IGPollDue), and has it? Does the copy page show Back
    // in place of Abort (IGCopyFilesSetCur)?
    bool Inited, SettleOff, Polled;
    LONG PollLast;
    IPTR CopyBack;

    // The ID of the next (showmedia) (IGShowMedia), and the check boxes of
    // the last (askoptions), which AnswerBox points to (IGCheckBoxes).
    IPTR MediaID;
    Object *Boxes[33];

    // Text that must outlive the call that writes it: the wrapped text of a
    // page, also its help bubble, which MUI doesn't copy (IGWrapString), the
    // text moved down to the middle (IGSetText), and the answer to an ARexx
    // command, which MUI reads once the hook is done (h_rexx).
    char WrapBuf[1 << 12];
    char TextBuf[(1 << 12) + (1 << 6)];
    char RexxBuf[32];

    // The values that SET replaced (h_rexx_set), and how many. The statement
    // that waits for the user may have resolved the variable before the
    // command came, so they go only with the window (IGDispose).
    entry_p *Old;
    size_t Olds;

    // The name of the ARexx port, e.g. INSTALLERLG.1, once gui_rexx_port() has
    // found it.
    char Port[32];
};

//------------------------------------------------------------------------------
// IGKeep - Class members. The space above the text at the top of the window
//          (a Rectangle as MUIO_VSpace 0 was: it takes a share of the height
//          the window has to spare, which centres the text), as wide as the
//          window's contents have been. A page narrower than the one before
//          is laid out to the width the window has, and the window doesn't
//          shrink. Commodore's Installer keeps one size. On MUI 3.8 the
//          window shrank to the narrower page, and what the old page had
//          drawn stayed on its new right border (the welcome text's rows,
//          the Abort button); with only the root group's minimum raised, the
//          window kept its width but the page was still laid out at its own,
//          with the old page's line ends beside it (the test machine,
//          2026-12-19). The size of a child is what every layout of the
//          group asks for.
//------------------------------------------------------------------------------
CLASS_DEF(IGKeep)
{
    // The width it keeps.
    WORD Width;

    // The least width it takes: what makes the window as wide as 44.10's
    // (h_main_widen), 0 until the window is open.
    WORD Least;

    // Laid out since the last MUIM_Setup: its box has a width to keep.
    BOOL Shown;
};

//------------------------------------------------------------------------------
// IGTall - Class members. The box that scrolls a top text too tall for the
//          screen (#409), a Scrollgroup as tall as the screen allows. MUI made
//          the window as tall as the whole text: on MUI 3.8 one taller than
//          the screen didn't open at all, and the install hung; MorphOS's MUI
//          gave the whole window scroll bars instead, and the buttons
//          scrolled with the text. The CBM installer keeps its window's size
//          and clips the text, its buttons drawn over the lines below them
//          (44.10, the test machine's probe, 2026-12-29).
//------------------------------------------------------------------------------
CLASS_DEF(IGTall)
{
    // The least height it takes, set before a new layout (IGSetText).
    WORD Least;
};

//------------------------------------------------------------------------------
// IGTick - Class members. The file list of (copyfiles ... (confirm)), as in
//          CBM Installer 44.10: each entry a line with a checkbox in front,
//          ticked at first, which a click on the line ticks or unticks. No
//          line is selected or has the cursor: its listview takes no input
//          (MUIA_Listview_Input FALSE), and the clicks are its own
//          (MUIM_HandleEvent). An entry is an IGTickEntry made from the name
//          inserted (MUIA_List_ConstructHook).
//------------------------------------------------------------------------------
CLASS_DEF(IGTick)
{
    // The checkboxes, unticked and ticked, and their handles in the list
    // (MUIM_List_CreateImage) while it is set up.
    Object *Box[2];
    APTR Img[2];

    // The hooks of the entries and of their lines.
    struct Hook Make, Kill, Show;

    // The line drawn last.
    char Line[1 << 9];

    // The handler of the clicks while the list is shown (a page group sets
    // up its hidden pages too), and the time of the click handled last, not
    // to take one click twice.
    struct MUI_EventHandlerNode Click;
    BOOL Added;
    ULONG Sec, Mic;
};

// An entry of IGTick: its size, ticked or not, its name.
struct IGTickEntry
{
    ULONG Size;
    BOOL On;
    char Name[];
};

//------------------------------------------------------------------------------
// IGScroll - Class members. The scrollers of a media window with a border, as
//            in CBM Installer 44.10: a modelclass (BOOPSI, not MUI) that holds
//            what the datatype object shows. The props and the object update
//            it, the arrows step it; its members (icclass) pass what changed
//            on to the props and to the object. All of it runs inside
//            Intuition, so the object scrolls while the install goes on. The
//            object's other notifications go on to the window's port.
//------------------------------------------------------------------------------
BOOPSI_DEF(IGScroll)
{
    // DTA_TopVert, DTA_VisibleVert, DTA_TotalVert, DTA_TopHoriz,
    // DTA_VisibleHoriz, DTA_TotalHoriz, in that order.
    LONG Val[6];

    // An icclass to ICTARGET_IDCMP, not a member: DTA_Busy, DTA_Sync and
    // DTA_Title reach the window's port through it.
    Object *Port;
};

// What the arrows send IGScroll (their ICA_MAP: GA_ID to these).
#define IGA_Scroll_Left             (TAGBASE_LG + 301)
#define IGA_Scroll_Up               (TAGBASE_LG + 302)
#define IGA_Scroll_Right            (TAGBASE_LG + 303)
#define IGA_Scroll_Down             (TAGBASE_LG + 304)

//------------------------------------------------------------------------------
// IG - Public methods
//------------------------------------------------------------------------------
#define MUIM_IG_Init                (TAGBASE_LG + 101)
#define MUIM_IG_Welcome             (TAGBASE_LG + 102)
#define MUIM_IG_CopyFilesStart      (TAGBASE_LG + 104)
#define MUIM_IG_CopyFilesSetCur     (TAGBASE_LG + 105)
#define MUIM_IG_CopyFilesEnd        (TAGBASE_LG + 106)
#define MUIM_IG_Exit                (TAGBASE_LG + 107)
#define MUIM_IG_Complete            (TAGBASE_LG + 108)
#define MUIM_IG_Ticker              (TAGBASE_LG + 109)
#define MUIM_IG_CopyFilesAdd        (TAGBASE_LG + 110)
#define MUIM_IG_Confirm             (TAGBASE_LG + 111)
#define MUIM_IG_Message             (TAGBASE_LG + 112)
#define MUIM_IG_Abort               (TAGBASE_LG + 113)
#define MUIM_IG_Radio               (TAGBASE_LG + 114)
#define MUIM_IG_Bool                (TAGBASE_LG + 115)
#define MUIM_IG_String              (TAGBASE_LG + 116)
#define MUIM_IG_Number              (TAGBASE_LG + 117)
#define MUIM_IG_CheckBoxes          (TAGBASE_LG + 118)
#define MUIM_IG_AskFile             (TAGBASE_LG + 119)
#define MUIM_IG_PageSet             (TAGBASE_LG + 120)
#define MUIM_IG_Finish              (TAGBASE_LG + 121)
#define MUIM_IG_Working             (TAGBASE_LG + 122)
#define MUIM_IG_Effect              (TAGBASE_LG + 123)
#define MUIM_IG_CloseMedia          (TAGBASE_LG + 124)
#define MUIM_IG_SetMedia            (TAGBASE_LG + 125)
#define MUIM_IG_ShowMedia           (TAGBASE_LG + 126)
#define MUIM_IG_ShowPicture         (TAGBASE_LG + 127)
#define MUIM_IG_GetCustomScreen     (TAGBASE_LG + 128)
#define MUIM_IG_GetScreenProp       (TAGBASE_LG + 129)
#define MUIM_IG_GetWindowProp       (TAGBASE_LG + 130)
#define MUIM_IG_About               (TAGBASE_LG + 131)
#define MUIM_IG_MediaInput          (TAGBASE_LG + 132)
#define MUIM_IG_CloseAllMedia       (TAGBASE_LG + 133)
#define MUIM_IG_Backdrop            (TAGBASE_LG + 134)
#define MUIM_IG_ChoicePick          (TAGBASE_LG + 135)

//------------------------------------------------------------------------------
// IG - Attributes
//------------------------------------------------------------------------------
#define MUIA_IG_UseCustomScreen     (TAGBASE_LG + 201)

//------------------------------------------------------------------------------
// IG - Init parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Init
{
    IPTR MethodID;
};

//------------------------------------------------------------------------------
// IG - Welcome parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Welcome
{
    IPTR MethodID;
    IPTR Message;
    IPTR Level;
    IPTR Log;
    IPTR Pretend;
    IPTR MinLevel;
    IPTR NoPretend;
    IPTR NoLog;
};

//------------------------------------------------------------------------------
// IG - CopyFilesStart parameters
//------------------------------------------------------------------------------
struct MUIP_IG_CopyFilesStart
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR List;
    IPTR Confirm;
    IPTR Back;
};

//------------------------------------------------------------------------------
// IG - CopyFilesSetCur parameters
//------------------------------------------------------------------------------
struct MUIP_IG_CopyFilesSetCur
{
    IPTR MethodID;
    IPTR File;
    IPTR NoGauge;
    IPTR Back;
};

//------------------------------------------------------------------------------
// IG - Exit parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Exit
{
    IPTR MethodID;
    IPTR Message;
};

//------------------------------------------------------------------------------
// IG - Complete parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Complete
{
    IPTR MethodID;
    IPTR Progress;
};

//------------------------------------------------------------------------------
// IG - CopyFilesAdd parameters
//------------------------------------------------------------------------------
struct MUIP_IG_CopyFilesAdd
{
    IPTR MethodID;
    IPTR File;
};

//------------------------------------------------------------------------------
// IG - Run parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Confirm
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR Back;
};

//------------------------------------------------------------------------------
// IG - Message parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Message
{
    IPTR MethodID;
    IPTR Message;
    IPTR Back;
};

//------------------------------------------------------------------------------
// IG - Finish parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Finish
{
    IPTR MethodID;
    IPTR Message;
};

//------------------------------------------------------------------------------
// IG - Working parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Working
{
    IPTR MethodID;
    IPTR Message;
};

//------------------------------------------------------------------------------
// IG - Effect parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Effect
{
    IPTR MethodID;
    IPTR Effect;
    IPTR ColorStart;
    IPTR ColorEnd;
};

//------------------------------------------------------------------------------
// IG - CloseMedia parameters
//------------------------------------------------------------------------------
struct MUIP_IG_CloseMedia
{
    IPTR MethodID;
    IPTR MediaID;
};

//------------------------------------------------------------------------------
// IG - SetMedia parameters
//------------------------------------------------------------------------------
struct MUIP_IG_SetMedia
{
    IPTR MethodID;
    IPTR MediaID;
    IPTR Action;
    IPTR Parameter;
};

//------------------------------------------------------------------------------
// IG - ShowMedia parameters
//------------------------------------------------------------------------------
struct MUIP_IG_ShowMedia
{
    IPTR MethodID;
    IPTR MediaID;
    IPTR Media;
    IPTR Action;
};

//------------------------------------------------------------------------------
// IG - Backdrop parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Backdrop
{
    IPTR MethodID;
    IPTR Picture;
    IPTR Mode;
};

#ifdef LG_BD_ALPHA
// A (backdrop) picture with an alpha channel, mixed with what's under it
// (h_bd_alpha): its datatype object; its own size, the size it's shown at
// and the first pixel shown of that; where it goes on the window and how
// much of it; whether it's tiled; a row of it and a row of the window.
struct bd_mix
{
    Object *dto;
    LONG sw, sh, pw, ph, sx, sy, dx, dy, dw, dh;
    bool tile;
    UBYTE *row, *out;
};
#endif /* LG_BD_ALPHA */

//------------------------------------------------------------------------------
// IG - ShowPicture parameters
//------------------------------------------------------------------------------
struct MUIP_IG_ShowPicture
{
    IPTR MethodID;
    IPTR MediaID;
    IPTR Picture;
    IPTR Action;
};

//------------------------------------------------------------------------------
// IG - Abort parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Abort
{
    IPTR MethodID;
    IPTR Message;
};

//------------------------------------------------------------------------------
// IG - Radio parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Radio
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR Names;
    IPTR Count;
    IPTR Default;
    IPTR Back;
    IPTR Select;
};

//------------------------------------------------------------------------------
// IG - ChoicePick parameters
//------------------------------------------------------------------------------
struct MUIP_IG_ChoicePick
{
    IPTR MethodID;
    IPTR Index;
};

//------------------------------------------------------------------------------
// IG - Bool parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Bool
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR Yes;
    IPTR No;
    IPTR Back;
};

//------------------------------------------------------------------------------
// IG - String parameters
//------------------------------------------------------------------------------
struct MUIP_IG_String
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR Default;
    IPTR Back;
    IPTR String;
};

//------------------------------------------------------------------------------
// IG - Number parameters
//------------------------------------------------------------------------------
struct MUIP_IG_Number
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR Min;
    IPTR Max;
    IPTR Default;
    IPTR Back;
    IPTR Number;
};

//------------------------------------------------------------------------------
// IG - CheckBoxes parameters
//------------------------------------------------------------------------------
struct MUIP_IG_CheckBoxes
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR Names;
    IPTR Default;
    IPTR Back;
    IPTR Bitmap;
};

//------------------------------------------------------------------------------
// IG - AskFile parameters
//------------------------------------------------------------------------------
struct MUIP_IG_AskFile
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR NewPath;
    IPTR Disk;
    IPTR Assign;
    IPTR Default;
    IPTR Dir;
    IPTR Back;
    IPTR File;
};

//------------------------------------------------------------------------------
// IG - PageSet parameters
//------------------------------------------------------------------------------
struct MUIP_IG_PageSet
{
    IPTR MethodID;
    IPTR Message;
    IPTR Help;
    IPTR Top;
    IPTR Bottom;
};

//------------------------------------------------------------------------------
// IG - GetCustomScreen parameters
//------------------------------------------------------------------------------
struct MUIP_IG_GetCustomScreen
{
    IPTR MethodID;
};

//------------------------------------------------------------------------------
// IG - GetScreenProp
//------------------------------------------------------------------------------
struct MUIP_IG_GetScreenProp
{
    IPTR MethodID;
    IPTR Width;
    IPTR Height;
    IPTR Depth;
    IPTR Colors;
};

//------------------------------------------------------------------------------
// IG - GetWindowProp
//------------------------------------------------------------------------------
struct MUIP_IG_GetWindowProp
{
    IPTR MethodID;
    IPTR Width;
    IPTR Height;
    IPTR Upper;
    IPTR Lower;
    IPTR Left;
    IPTR Right;
};

//------------------------------------------------------------------------------
// IG - private values
//------------------------------------------------------------------------------
#define MUIV_IG_FirstButton      (TAGBASE_LG + 200)
#define MUIV_IG_Proceed          (TAGBASE_LG + 200)
#define MUIV_IG_Abort            (TAGBASE_LG + 201)
#define MUIV_IG_Yes              (TAGBASE_LG + 202)
#define MUIV_IG_No               (TAGBASE_LG + 203)
#define MUIV_IG_AbortYes         (TAGBASE_LG + 204)
#define MUIV_IG_Tick             (TAGBASE_LG + 205)
#define MUIV_IG_AbortOnly        (TAGBASE_LG + 206)
#define MUIV_IG_ProceedRun       (TAGBASE_LG + 207)
#define MUIV_IG_SkipRun          (TAGBASE_LG + 208)
#define MUIV_IG_AbortRun         (TAGBASE_LG + 209)
#define MUIV_IG_Ok               (TAGBASE_LG + 210)
#define MUIV_IG_CloseYes         (TAGBASE_LG + 211)
#define MUIV_IG_CloseNo          (TAGBASE_LG + 212)
#define MUIV_IG_LastButton       (TAGBASE_LG + 213)
// The close gadget or Project/Quit, asked about first (h_close).
#define MUIV_IG_Close            (TAGBASE_LG + 214)

// Pages
#define P_WELCOME                0
#define P_COPYFILES              1
#define P_FILEDEST               2
#define P_PRETEND_LOG            3
#define P_MESSAGE                4
#define P_STRING                 5
#define P_NUMBER                 6
#define P_ASKFILE                7
#define P_QUESTION               8

// Buttons
#define B_PROCEED_ABORT          0
#define B_YES_NO_ABORT           1
#define B_ABORT                  2
#define B_PROCEED_SKIP_ABORT     3
#define B_OK                     4
#define B_NONE                   5
#define B_YES_NO                 6

// The most choices in a column of an ASKOPTIONS page, as in 44.10, where 13
// choices take 2 columns and 32 take 3, of 11, 11 and 10, hidden choices
// counted (#411).
#define G_ROWS                   12

//------------------------------------------------------------------------------
// The kind of page that is up between pages, for the ARexx port (IGData's
// PageKind).
//------------------------------------------------------------------------------
static const char h_page_none[] = "NONE";

// A page's kind, text and items, the one a page was shown over.
typedef struct { const char *kind, *text; const char *const *items; } h_page_t;

//------------------------------------------------------------------------------
// IGPageBegin - [PRIVATE] A page of this kind is up, the next one.
// Input:        cls, obj - The window.
//               kind - ASKCHOICE, MESSAGE...
//               items - Its items, for ITEMS (h_rexx_items), or NULL.
// Return:       The page it is shown over, for IGPageEnd: NONE, or e.g. the
//               COPYFILES of a copy that asks to overwrite a file.
//------------------------------------------------------------------------------
static h_page_t IGPageBegin(Class *cls, Object *obj, const char *kind,
                            const char *const *items)
{
    struct IGData *my = INST_DATA(cls, obj);
    h_page_t old = { my->PageKind, my->PageText, my->PageItems };
    my->PageKind = kind;
    my->PageText = NULL;
    my->PageItems = items;
    my->PageNum++;
    return old;
}

//------------------------------------------------------------------------------
// IGPageEnd - [PRIVATE] The page is gone. The one it was shown over is up
//             again, as the next page; else NONE, with the last number.
// Input:      cls, obj - The window.
//             old - From IGPageBegin.
//             ret - What the method that showed it returns.
// Return:     ret
//------------------------------------------------------------------------------
static IPTR IGPageEnd(Class *cls, Object *obj, h_page_t old, IPTR ret)
{
    struct IGData *my = INST_DATA(cls, obj);
    my->PageKind = old.kind;
    my->PageText = old.text;
    my->PageItems = old.items;
    my->PageNum += old.kind != h_page_none;
    return ret;
}

//------------------------------------------------------------------------------
// IGTrans - [PRIVATE] Translate button input to GUI response value
// Input:    IPTR signal: -
// Return:   GUI response value
//------------------------------------------------------------------------------
static IPTR IGTrans(IPTR signal)
{
    switch(signal)
    {
        case MUIV_IG_Ok:
        case MUIV_IG_Yes:
        case MUIV_IG_Proceed:
        case MUIV_IG_ProceedRun:
            return G_TRUE;

        case MUIV_IG_No:
        case MUIV_IG_SkipRun:
            return G_FALSE;

        case MUIV_IG_Abort:
        case MUIV_IG_AbortRun:
        case MUIV_IG_AbortYes:
        case MUIV_IG_AbortOnly:
            return G_ABORT;

        case 0:
            return G_EXIT;

        default:
            return G_ERR;
    }
}

static void h_window_keep(struct IGData *my);

static void IGSetText(struct IGData *my, const char *txt, bool fresh);
static bool IGPagerWeight(struct IGData *my, ULONG page);
static void IGSettle(Object *obj);

//------------------------------------------------------------------------------
// h_close - [PRIVATE] Ask whether to abort, on the close gadget or Project/Quit,
//           as the CBM installer does on its close gadget, and on a page's
//           Abort button: "Please confirm...", "Are you sure you want to
//           abort?", Yes or No, in the window over the page, which is put
//           back on No (#26, the test machine's probes of 44.10, the Abort
//           button's in #12). Nothing else is answered meanwhile.
// Input:    obj - The installer's window.
//           sig - As MUIM_Application_NewInput, for the caller's wait.
// Return:   true to abort (Yes, or Ctrl-C meanwhile), false to go on.
//------------------------------------------------------------------------------
static bool h_close(Object *obj, IPTR *sig)
{
    struct IGData *my = INST_DATA(IGClass->mcc_Class, obj);
    IPTR top = 0, btm = 0, dis = 0, act = 0, str = 0;
    char ask[256], *old = NULL;
    bool yes = false;

    // What's shown, to put back. Without it, abort as before: at once.
    if(!get(my->Top, MUIA_Group_ActivePage, &top) ||
       !get(my->Bottom, MUIA_Group_ActivePage, &btm) ||
       !get(my->Bottom, MUIA_Disabled, &dis) ||
       !get(my->Text, MUIA_Text_Contents, &str) || !str ||
       !(old = strdup((char *) str)))
    {
        return true;
    }

    // The question as a page is shown (IGPageSet): the page, then the text,
    // with the room it needs (IGSetText), then the buttons. A text set as it
    // is, taller than the room it has, was drawn past it, over the page
    // below, and left there (the test machine on 3.9, 0afef63).
    get(Win, MUIA_Window_ActiveObject, &act);
    set(Win, MUIA_Window_ActiveObject, MUIV_Window_ActiveObject_None);
    snprintf(ask, sizeof(ask), "%s\n\n%s", tr(S_PCNF), tr(S_QABT));
    bool fresh = IGPagerWeight(my, P_QUESTION);
    set(my->Top, MUIA_Group_ActivePage, P_QUESTION);
    IGSetText(my, ask, fresh);
    IGSettle(obj);
    set(my->Bottom, MUIA_Group_ActivePage, B_YES_NO);
    set(my->Bottom, MUIA_Disabled, FALSE);

    for(;;)
    {
        IPTR ret = DoMethod(_app(obj), MUIM_Application_NewInput, sig);

        if(ret == MUIV_IG_CloseYes || ret == MUIV_IG_CloseNo)
        {
            yes = ret == MUIV_IG_CloseYes;
            break;
        }

        if(*sig)
        {
            *sig = Wait(*sig | SIGBREAKF_CTRL_C);

            // Ctrl-C ends the install, as in IGWait.
            if(*sig & SIGBREAKF_CTRL_C)
            {
                yes = true;
                break;
            }
        }
    }

    // The page back as it was: its text with a layout of its own, which
    // gives back the room the question took.
    if(!yes)
    {
        IGPagerWeight(my, (ULONG) top);
        set(my->Top, MUIA_Group_ActivePage, top);
        IGSetText(my, old, true);
        IGSettle(obj);
        set(my->Bottom, MUIA_Group_ActivePage, btm);
        set(my->Bottom, MUIA_Disabled, dis);
        set(Win, MUIA_Window_ActiveObject, act);
    }

    free(old);
    return yes;
}

//------------------------------------------------------------------------------
// IGInput - [PRIVATE] MUI's input for IGWait, or the button an ARexx command
//           pressed meanwhile: the port answers commands in MUI's input loop.
//           Not as MUIM_Application_ReturnID, which holds one id: a tick of
//           the copying in the same round would take its place. The close
//           gadget, Project/Quit and a page's Abort button are asked about
//           first (h_close).
// Input:    IPTR *sig: As MUIM_Application_NewInput.
// Return:   As MUIM_Application_NewInput: MUIV_Application_ReturnID_Quit
//           when the user would abort, 0 when they wouldn't.
//------------------------------------------------------------------------------
static IPTR IGInput(Object *obj, IPTR *sig)
{
    struct IGData *my = INST_DATA(IGClass->mcc_Class, obj);
    IPTR ret = DoMethod(_app(obj), MUIM_Application_NewInput, sig);
    bool pressed = my->Pressed != 0;

    if(pressed)
    {
        ret = my->Pressed;
        my->Pressed = 0;
    }

    if(ret == MUIV_IG_Close)
    {
        ret = h_close(obj, sig) ? (IPTR) MUIV_Application_ReturnID_Quit : 0;
    }
    // A page's Abort button, clicked: the CBM installer asks first, as on its
    // close gadget (the test machine's probes of 44.10 on #12 and #429; in
    // 44.10 the user's abort goes through the question at the next
    // statement), the copy page's too, where No copies on. Not the Abort of
    // an (abort) page (B_ABORT, as the copy page's, when nothing copies),
    // which only ends what is ending, nor the button where it reads Back. A
    // button that an ARexx command pressed (my->Pressed, above) isn't asked
    // about: the client answers for the user.
    else if((ret == MUIV_IG_Abort || ret == MUIV_IG_AbortYes ||
             ret == MUIV_IG_AbortRun || (ret == MUIV_IG_AbortOnly &&
             my->Copying)) && !pressed)
    {
        Object *but = (Object *) DoMethod(obj, MUIM_FindUData, ret);
        IPTR txt = 0;

        if(!(but && get(but, MUIA_Text_Contents, &txt) && txt &&
             !strcmp((char *) txt, tr(S_BACK))) && !h_close(obj, sig))
        {
            ret = 0;
        }
    }

    return ret;
}

//------------------------------------------------------------------------------
// IGWait - [PRIVATE] Wait for notification(s)
// Input:   IPTR notif:  Start notification value
//          IPTR range:  Number of values to check for
// Return:  Notification val. / zero on return id quit
//------------------------------------------------------------------------------
static IPTR IGWait(Object *obj, IPTR notif, IPTR range)
{
    struct IGData *my = INST_DATA(IGClass->mcc_Class, obj);
    IPTR sig = 0, ret = 0, n;

    if(my->Asleep)
    {
        // The page that was answered stays up until the next one is shown,
        // while the script goes on. Drop the clicks made on it meanwhile.
        // MUI would otherwise hit-test them when the next page is up and give
        // them to its buttons: a second click on 'Proceed' became the next
        // page's first button (Zune68, the test machine's probe of
        // 2026-12-16). The CBM installer shows a page without buttons, its
        // working page, from an answer to the next page.
        //
        // MUI leaves sig at 0 while more input is pending. The 64 is an
        // arbitrary bound, far above what a page change queues, so that a
        // steady stream of input can't keep us in this loop.
        bool shut = false;
        n = 0;

        do
        {
            // Handle pending input while asleep: MUI ignores it.
            ret = DoMethod(_app(obj), MUIM_Application_NewInput, &sig);
            shut = shut || ret == MUIV_IG_Close;
        }
        while(!sig && ret != (IPTR) MUIV_Application_ReturnID_Quit &&
              ++n < 64);

        // Wake up.
        set(Win, MUIA_Window_Sleep, FALSE);
        my->Asleep = false;

        // The close gadget or Project/Quit meanwhile: ask on this page.
        if(shut)
        {
            DoMethod(_app(obj), MUIM_Application_ReturnID, MUIV_IG_Close);
        }

        // Quit application.
        if(ret == (IPTR) MUIV_Application_ReturnID_Quit)
        {
            return 0;
        }

        sig = 0;
    }

    // Set cycle chain for buttons within range.
    if(notif != MUIV_IG_Tick)
    {
        for(n = 0; n < range; n++)
        {
            // Find button.
            Object *but = (Object *) DoMethod
            (
                obj, MUIM_FindUData,
                notif + n
            );

            if(!but)
            {
                continue;
            }

            // Add button to cycle chain.
            set(but, MUIA_CycleChain, TRUE);

            // Activate first button.
            if(n == 0)
            {
                set(Win, MUIA_Window_ActiveObject, but);
            }
        }
    }

    // Waiting for an answer, which the ARexx port may give too.
    my->WaitFirst = notif;
    my->WaitRange = range;
    ret = IGInput(obj, &sig);

    // Enter message loop.
    while(ret != (IPTR) MUIV_Application_ReturnID_Quit)
    {
        // Iterate over signals we're waiting for.
        for(n = 0; n < range; n++)
        {
            // Did we get what we're waiting for?
            if(ret != notif + n)
            {
                continue;
            }

            // No longer waiting.
            my->WaitRange = 0;

            if(ret == MUIV_IG_Tick)
            {
                return ret;
            }

            // Remove range from cycle chain.
            for(n = 0; n < range; n++)
            {
                // Find button.
                Object *but = (Object *) DoMethod
                (
                    obj, MUIM_FindUData,
                    notif + n
                );

                if(!but)
                {
                    continue;
                }

                set(but, MUIA_CycleChain, FALSE);
            }

            set(Win, MUIA_Window_ActiveObject,
                MUIV_Window_ActiveObject_None);

            // Answered: ghost the buttons until the next page is shown, as the
            // CBM installer does (AW2.20-Demo, #226's screens). The page stays
            // up while the script goes on, and a second click on its
            // 'Proceed' (an impatient user, or the test machine's driver on a
            // slow host) could reach the next page and tick what lies under
            // it there: AmigaGPT at expert, its (askchoice) and then 24
            // (askoptions) checkboxes, 2026-12-19. The next page sets its own
            // buttons and wakes them (IGPageSet).
            if(my->Bottom)
            {
                set(my->Bottom, MUIA_Disabled, TRUE);
            }

            // Answered: put the window to sleep until the next page (above).
            set(Win, MUIA_Window_Sleep, TRUE);
            my->Asleep = true;

            return ret;
        }

        // It wasn't for us. Go to sleep again.
        if(sig)
        {
            // A copy only looks for Abort, once the pending input is handled,
            // and goes on if it isn't there (IGCopyFilesSetCur).
            if(notif == MUIV_IG_Tick)
            {
                my->WaitRange = 0;

                // A resize that has come in may need a move (effect), as
                // below.
                h_window_keep(my);

                // Ctrl-C ends the install, as it did when the copy waited
                // for a tick, Ctrl-C included (below).
                return (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) ?
                       0 : MUIV_IG_Tick;
            }

            sig = Wait(sig | SIGBREAKF_CTRL_C);

            // Are we getting killed?
            if(sig & SIGBREAKF_CTRL_C)
            {
                break;
            }
        }

        // Get new input.
        ret = IGInput(obj, &sig);

        // A resize that has come in may need a move (effect).
        h_window_keep(my);
    }

    // Quit application.
    my->WaitRange = 0;
    return 0;
}

//------------------------------------------------------------------------------
// IGInit - Initialize all the things
// Input:   -
// Return:  On success TRUE, FALSE otherwise.
//------------------------------------------------------------------------------
MUIDSP IGInit(Class *cls, Object *obj)
{
    struct IGData *my = INST_DATA(cls, obj);

    // Have we already done this?
    if(my->Inited)
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return FALSE;
    }

    my->Inited = true;

    // Set notifications on all buttons.
    for(IPTR i = MUIV_IG_FirstButton; i <= MUIV_IG_LastButton; i++)
    {
        // Find current button.
        Object *but = (Object *) DoMethod(obj, MUIM_FindUData, i);

        // Set notification if it exists.
        if(but)
        {
            DoMethod
            (
                but, MUIM_Notify,
                MUIA_Pressed, FALSE, _app(obj), 2,
                MUIM_Application_ReturnID, i
            );
        }
    }

    // Enter in string gadget = proceed.
    DoMethod
    (
        my->String, MUIM_Notify,
        MUIA_String_Acknowledge,
        MUIV_EveryTime, _app(obj), 2,
        MUIM_Application_ReturnID,
        MUIV_IG_Proceed
    );

    // The close gadget asks whether to abort (h_close).
    DoMethod
    (
        obj, MUIM_Notify, MUIA_Window_CloseRequest,
        TRUE, _app(obj), 2, MUIM_Application_ReturnID,
        MUIV_IG_Close
    );

    // Project/About... shows our version.
    DoMethod
    (
        my->MenuAbout, MUIM_Notify, MUIA_Menuitem_Trigger,
        MUIV_EveryTime, obj, 1, MUIM_IG_About
    );

    // Project/About MUI... shows MUI's own about window.
    DoMethod
    (
        my->MenuAboutMUI, MUIM_Notify, MUIA_Menuitem_Trigger,
        MUIV_EveryTime, _app(obj), 2, MUIM_Application_AboutMUI, obj
    );

    // Project/Quit is the same as closing the window.
    DoMethod
    (
        my->MenuQuit, MUIM_Notify, MUIA_Menuitem_Trigger,
        MUIV_EveryTime, _app(obj), 2, MUIM_Application_ReturnID,
        MUIV_IG_Close
    );

    // Settings/MUI... opens MUI's settings window for this application: no
    // flags, and no class id (MUI 4/5 read it), so the whole window.
    DoMethod
    (
        my->MenuMUI, MUIM_Notify, MUIA_Menuitem_Trigger,
        MUIV_EveryTime, _app(obj), 3, MUIM_Application_OpenConfigWindow, 0,
        NULL
    );

    // All done.
    return TRUE;
}

//------------------------------------------------------------------------------
// IGAbout - Show the version in a requester (Project/About...)
// Input:    -
// Return:   TRUE
//------------------------------------------------------------------------------
MUIDSP IGAbout(Class *cls, Object *obj)
{
    (void) cls;

    // VERSION_STRING is "\0$VER: InstallerLG 44.10 (date)": skip "\0$VER: ".
    // The release is the version of the InstallerLG distribution, or the
    // commit of a CI build.
    char buf[256];

    // The copyright runs to the year of the build: __AMIGADATE__ is
    // "(dd.mm.yyyy)".
    const char *date = __AMIGADATE__;
    size_t len = strlen(date);

    snprintf(buf, sizeof(buf), "\33c\33b%s\33n\n%s %s\n\n"
             "Copyright \xa9 2018-%.4s The InstallerLG contributors\n"
             "AROS Public License 1.1", VERSION_STRING + 7, tr(S_RELS),
             VER(_VER_), len > 5 ? date + len - 5 : "2026");

    // Pass the text as an argument, not as the format: it may hold a '%'.
    IPTR arg[] = { (IPTR) buf };

    MUI_RequestA(_app(obj), obj, 0, (STRPTR) tr(S_ABOU), (STRPTR) tr(S_OKEY),
                 (STRPTR) "%s", arg);

    return TRUE;
}

//------------------------------------------------------------------------------
// IGWrapString - Wrap and chomp strings. Please note this function writes
//                to the window's WrapBuf. Care (and possibly copies) needs
//                to be taken when used by multiple callers.
// Input:         struct IGData *my:    Class data.
//                const char * src:     String to be wrapped.
//                size_t len:           Line length.
//                bool chomp:           Chomp trailing whitespace when true.
// Return:        A wrapped and chomped copy of src.
//------------------------------------------------------------------------------
MUIDSP IGWrapString(struct IGData *my, const char *src, size_t len,
                    bool chomp)
{
    // Create capped copy.
    char *buf = my->WrapBuf;
    size_t cnt = strlen(src);
    cnt = cnt < (sizeof(my->WrapBuf) - 1) ? cnt : (sizeof(my->WrapBuf) - 1);
    memcpy(buf, src, cnt);
    buf[cnt] = '\0';

    // Characters above 127 (a umlaut, e acute) are letters, not white space:
    // compare as unsigned, or a char that is signed takes them for control
    // codes.
    if(chomp)
    {
        while(cnt && (unsigned char) buf[--cnt] <= ' ')
        {
            buf[cnt] = '\0';
        }
    }

    // Do we need to word wrap?
    if(cnt > len)
    {
        // Start from the first point where we need to wrap.
        size_t cur = len;

        // As long we have characters.
        while(cur < cnt)
        {
            // Last wrapping point.
            size_t ref = cur - len;

            // Go backwards from where we are to a point where we can wrap: a
            // space or a control code. Not a '!', which the newline would
            // take the place of, nor a character above 127: the newline took
            // the place of the a umlaut in "jetzt aendern" (BackupRestore at
            // expert on the test machine, 2026-12-19: "jetzt" / "ndern").
            while(cur > ref && (unsigned char) buf[cur] > ' ')
            {
                cur--;
            }

            // If we ended up where we started we failed. Wrap in the middle of
            // the word in that case. This will only happen with words >= len.
            if(cur == ref)
            {
                // Restore the previous point.
                cur += len;
            }
            else
            {
                // If we found a wrapping point we must make sure that no NL
                // exists before this point but after the previous point.
                while(++ref < cur)
                {
                    if(buf[ref] == '\n')
                    {
                        // Skip wrap.
                        cur = ref;
                        break;
                    }
                }
            }

            // Wrap and continue.
            buf[cur] = '\n';
            cur += len;
        }
    }

    // Always.
    return (IPTR) buf;
}

//------------------------------------------------------------------------------
// IGRows - [PRIVATE] The rows of choices an ASKCHOICE or ASKOPTIONS page has,
//          in columns past G_ROWS as h_columns puts them, hidden ones counted
//          (15 choices take 2 columns of 8 rows). They're added to the page
//          after its text is shown (IGRadio, IGCheckBoxes), so a tall text
//          must leave room for them.
// Input:   struct IGData *my:  Class data.
// Return:  size_t:             The rows, 0 on other pages.
//------------------------------------------------------------------------------
static size_t IGRows(const struct IGData *my)
{
    size_t n = 0;

    if(my->PageItems && my->PageKind && (!strcmp(my->PageKind, "ASKCHOICE") ||
       !strcmp(my->PageKind, "ASKOPTIONS")))
    {
        while(n < 32 && my->PageItems[n])
        {
            n++;
        }
    }

    size_t col = (n + G_ROWS - 1) / G_ROWS;
    return col ? (n + col - 1) / col : 0;
}

//------------------------------------------------------------------------------
// IGBare - [PRIVATE] Does the page show nothing but its text: a message, a
//          confirmation, a question with its answers on the buttons? Then the
//          pager below the text is empty, but still as tall as its tallest
//          page, and a tall text gets that room too: the pager is hidden while
//          the text is in the box (IGSetText). Without that, there was an empty
//          band between the box and the buttons (the test machine, 36cd576).
// Input:   struct IGData *my:  Class data.
// Return:  bool:               'true' if the page is bare.
//------------------------------------------------------------------------------
static bool IGBare(const struct IGData *my)
{
    IPTR page = 0;

    if(!get(my->Top, MUIA_Group_ActivePage, &page))
    {
        return false;
    }

    return page == P_QUESTION || (page == P_MESSAGE && !IGRows(my));
}

//------------------------------------------------------------------------------
// IGTallRoom - [PRIVATE] Would a top text of this many lines make the window
//              taller than its screen? Then it goes in the box that scrolls
//              (IGTall), as tall as the screen has room for. A line is as tall
//              as a line of the text at its last layout, or before the first
//              one as the font and a pixel more: too tall a guess only puts a
//              text that would just have fitted in the box, too short a one
//              could lose the window. The rest of the window is what it needs
//              besides the text, and its borders: what the window has around
//              its root group. That's without the pager on a bare page
//              (IGBare). On an ASKCHOICE or ASKOPTIONS page, the pager will be
//              as tall as its choices, still to come (IGRows), if they're
//              taller than its tallest page. The screen's title bar stays in
//              view.
// Input:       struct IGData *my:  Class data.
//              size_t lines:       The number of lines.
// Return:      LONG:               The height of the box, 0 if the text fits.
//------------------------------------------------------------------------------
static LONG IGTallRoom(struct IGData *my, size_t lines)
{
    struct Window *win = NULL;
    IPTR root = 0;

    // Measured in the open window only.
    if(!get(Win, MUIA_Window_Window, &win) || !win || !win->WScreen ||
       !get(Win, MUIA_Window_RootObject, &root) || !root)
    {
        return 0;
    }

    LONG lh = (_font(my->Text) ? _font(my->Text)->tf_YSize : 8) + 1;

    if(!my->TallOn && my->Lines)
    {
        lh = (_minheight(my->Text) + (LONG) my->Lines - 1) / (LONG) my->Lines;
    }

    // What the text has now: the text, or the box. And the pager, unless a
    // bare page before hid it.
    Object *now = my->TallOn ? my->Tall : my->Text;
    LONG pager = _minheight(my->Top),
         rows = (LONG) IGRows(my) * (lh + 4),
         rest = _minheight((Object *) root) - _minheight(now) -
                (my->PagerOff ? 0 : pager) + (IGBare(my) ? 0 :
                rows > pager ? rows : pager),
         over = win->Height - _height((Object *) root),
         room = win->WScreen->Height - win->WScreen->BarHeight - 1 - over -
                rest;

    if((LONG) lines * lh <= room)
    {
        return 0;
    }

    // Three lines at least, on a screen with no room at all.
    return room < lh * 3 ? lh * 3 : room;
}

//------------------------------------------------------------------------------
// IGTallRescue - [PRIVATE] Open the window again if the box of a tall text
//                cost it: MUI 3.8 closes a window that its contents make
//                taller than the screen, and the install waited for a page
//                that wasn't there. The box gets a quarter less room each
//                time, three times at most (IGTallRoom measures, but the
//                window is the one to tell).
// Input:         struct IGData *my:  Class data.
// Return:        -
//------------------------------------------------------------------------------
static void IGTallRescue(struct IGData *my)
{
    struct IGTallData *td = INST_DATA(IGTallClass->mcc_Class, my->Tall);
    IPTR open = TRUE;

    for(int i = 0; my->TallOn && i < 3 && get(Win, MUIA_Window_Open, &open) &&
        !open; i++)
    {
        td->Least -= td->Least / 4;
        set(Win, MUIA_Window_Open, TRUE);
    }
}

//------------------------------------------------------------------------------
// IGSetText - [PRIVATE] Show the top text. A new layout of the window is slow
//             on a 68k, and a script that shows a message for every file it
//             copies would spend most of its time on it, so the layout is
//             redone only when the text needs more room than it has: more
//             lines, or a line wider than the text. A text with fewer lines
//             gets empty lines above it, to be centred in the room it has as
//             it would be after a new layout, which gives the room it doesn't
//             use to the space above and below it. Unless 'fresh' asks for a
//             new layout in any case: when the pager's weight changed (see
//             IGPagerWeight), the text must give the room it doesn't use
//             back, for the pager to get it.
// Input:         struct IGData *my:    Class data.
//                const char *txt:      Wrapped text.
//                bool fresh:           A new layout in any case.
// Return:        -
//------------------------------------------------------------------------------
static void IGSetText(struct IGData *my, const char *txt, bool fresh)
{
    char *buf = my->TextBuf;
    size_t len = strlen(txt), lines = 1;
    IPTR win = 0;

    // Count the lines; a newline at the end starts none.
    for(size_t i = 0; i + 1 < len; i++)
    {
        lines += txt[i] == '\n' ? 1 : 0;
    }

    // Escape sequences change the size of the text in ways not measured
    // here. The window must be there to measure in: an iconified one is
    // still open (MUIA_Window_Open) but has no Intuition window, and its
    // objects have no render info. And it must be awake. A page that was
    // answered puts it to sleep until the next one is up (IGWait), and a
    // text set without a new layout while it slept left the window, once
    // awake, narrower than what is drawn in it: buttons off-centre and cut
    // off (MUI 3.8 on the test machine, 2026-12-18: GeoWorld-Upd05 with a
    // minimum user level of average). So the text of every page shown after
    // an answer gets a new layout. The texts that a script shows many times
    // in a row, (working) between (copyfiles), come while the window is
    // awake.
    bool fits = !fresh && !my->Asleep && my->Lines && lines <= my->Lines &&
                !strchr(txt, '\033') &&
                len + (my->Lines - lines) / 2 < sizeof(my->TextBuf) &&
                get(Win, MUIA_Window_Window, &win) && win;

    if(fits)
    {
        // Measure every line in the font of the text.
        struct RastPort *rp = _rp(my->Text);
        struct TextFont *old = rp->Font;
        SetFont(rp, _font(my->Text));

        for(const char *cur = txt; fits && *cur;)
        {
            const char *eol = strchr(cur, '\n');
            size_t n = eol ? (size_t) (eol - cur) : strlen(cur);
            fits = TextLength(rp, (STRPTR) cur, n) <= _mwidth(my->Text);
            cur += n + (eol ? 1 : 0);
        }

        SetFont(rp, old);
    }

    if(fits)
    {
        // Leave the layout as it is. The text object keeps the size it has,
        // and MUI draws a shorter text at the top of it (MUI 3.8 on the
        // rig), so move it down by half the lines it doesn't use: centred as
        // after a new layout, half a line higher if their number is odd.
        size_t pad = (my->Lines - lines) / 2;
        memset(buf, '\n', pad);
        memcpy(buf + pad, txt, len + 1);
        set(my->Text, MUIA_Text_Contents, buf);
        return;
    }

    // A text too tall for the screen goes in the box that scrolls, from its
    // top (IGTall). The text object keeps it too: what's shown is read back
    // from it (h_close).
    LONG room = IGTallRoom(my, lines);

    if(room || my->TallOn)
    {
        struct IGTallData *td = INST_DATA(IGTallClass->mcc_Class, my->Tall);
        bool bare = IGBare(my);
        IPTR root = 0;
        td->Least = (WORD) room;

        if(room && my->TallOn && get(Win, MUIA_Window_RootObject, &root) &&
           root && DoMethod((Object *) root, MUIM_Group_InitChange))
        {
            // From the box to the box: it stays up, and the window is laid
            // out once. Hiding it first left nothing but the buttons, and on
            // MUI 3.8 the window was gone when the box came back (a tall page
            // after a tall page, the test machine, 1a48e76).
            set(my->Text, MUIA_Text_Contents, txt);
            set(my->TallText, MUIA_Text_Contents, txt);
            set(my->TallVirt, MUIA_Virtgroup_Top, 0);
            set(my->Top, MUIA_ShowMe, bare ? FALSE : TRUE);
            my->PagerOff = bare;
            DoMethod((Object *) root, MUIM_Group_ExitChange);
        }
        else
        {
            set(my->Text, MUIA_ShowMe, FALSE);
            set(my->Tall, MUIA_ShowMe, FALSE);
            set(my->Text, MUIA_Text_Contents, txt);
            set(my->TallText, MUIA_Text_Contents, room ? txt : "");
            set(my->TallVirt, MUIA_Virtgroup_Top, 0);
            set(my->Top, MUIA_ShowMe, room && bare ? FALSE : TRUE);
            my->PagerOff = room && bare;
            set(room ? my->Tall : my->Text, MUIA_ShowMe, TRUE);
        }

        my->TallOn = room ? true : false;
        IGTallRescue(my);

        // No short cut from the box (see 'fits').
        my->Lines = room ? 0 : lines;
        return;
    }

    // Hide and show the text to make MUI lay out the window again.
    set(my->Text, MUIA_ShowMe, FALSE);
    set(my->Text, MUIA_Text_Contents, txt);
    set(my->Text, MUIA_ShowMe, TRUE);
    my->Lines = lines;
}

//------------------------------------------------------------------------------
// IGLaidOut - [PRIVATE] Is the window as large as its contents need? A layout
//             that needs a larger window is finished by MUI only when Intuition
//             has resized it and says so (NEWSIZE), at a later input; until
//             then the root group keeps its old size, smaller than its new
//             minimum.
// Input:      -
// Return:     true if laid out, or if there is no window to lay out.
//------------------------------------------------------------------------------
static bool IGLaidOut(void)
{
    IPTR win = 0, root = 0;

    if(!get(Win, MUIA_Window_Window, &win) || !win ||
       !get(Win, MUIA_Window_RootObject, &root) || !root)
    {
        return true;
    }

    return _width((Object *) root) >= _minwidth((Object *) root) &&
           _height((Object *) root) >= _minheight((Object *) root);
}

//------------------------------------------------------------------------------
// IGPagerWeight - [PRIVATE] Give the file list of (copyfiles ... (confirm))
//                 the spare height of the window, as the CBM installer's list
//                 fills its window: the pager weighs more than the text and
//                 the spaces around it while that page is up, and as much as
//                 they do on the other pages. Without it the list got about
//                 three lines (MUI-Vim at Expert, 2026-12-27). The new weight
//                 counts from the next layout, which the caller asks for
//                 (IGSetText): the window is laid out at its smallest, so the
//                 room to give is what the text doesn't use.
// Input:          IGData *my:  The instance data.
//                 ULONG page:  The page to be shown.
// Return:         bool:        'true' if the weight changed.
//------------------------------------------------------------------------------
static bool IGPagerWeight(struct IGData *my, ULONG page)
{
    IPTR wgt = page == P_FILEDEST ? 1000 : 100;

    if(my->PagerWeight == wgt)
    {
        return false;
    }

    set(my->Top, MUIA_VertWeight, wgt);
    my->PagerWeight = wgt;
    return true;
}

//------------------------------------------------------------------------------
// IGSettle - [PRIVATE] Let a layout that needs a larger window finish before
//            the next one is asked for. MUI 3.8 lost the second of two such
//            layouts in a row: IGBool's new labels made the window grow, and
//            the text of the page, wider still, asked for more before the
//            first resize had come back. The window got the first size only,
//            the text didn't fit and wasn't drawn, and nothing more happened
//            until the next input: the (askbool) of BenchTrash at expert on
//            the test machine (2026-12-19) stood with its buttons and no
//            question until a click. Handle input until the window has its
//            size, with a timer to bound the wait. If it doesn't come, ask
//            for the layout once more. If even that fails, the screen may be
//            too small for the window: never wait again.
// Input:     Object *obj:  The window.
// Return:    -
//------------------------------------------------------------------------------
static void IGSettle(Object *obj)
{
    struct IGData *my = INST_DATA(IGClass->mcc_Class, obj);
    IPTR sig = 0, root = 0;
    struct MUI_InputHandlerNode tick;
    int n = 0;

    if(my->SettleOff || IGLaidOut())
    {
        return;
    }

    // A tick every 20 ms to count by and to wake up on.
    memset(&tick, 0, sizeof(tick));
    tick.ihn_Object = obj;
    tick.ihn_Flags = MUIIHNF_TIMER;
    tick.ihn_Method = MUIM_IG_Ticker;
    tick.ihn_Millis = 20;
    DoMethod(_app(obj), MUIM_Application_AddInputHandler, &tick);

    // At most 3 s, the layout asked for again after 1 s.
    while(!IGLaidOut() && n < 150)
    {
        IPTR ret = DoMethod(_app(obj), MUIM_Application_NewInput, &sig);

        if(ret == (IPTR) MUIV_IG_Tick && ++n == 50 &&
           get(Win, MUIA_Window_RootObject, &root) && root &&
           DoMethod((Object *) root, MUIM_Group_InitChange))
        {
            DoMethod((Object *) root, MUIM_Group_ExitChange);
        }
        else if(ret && ret != (IPTR) MUIV_IG_Tick)
        {
            // Not ours (a button of the page before, the window closed):
            // leave it for IGWait.
            DoMethod(_app(obj), MUIM_Application_ReturnID, ret);
            break;
        }

        if(sig)
        {
            sig = Wait(sig | SIGBREAKF_CTRL_C);

            if(sig & SIGBREAKF_CTRL_C)
            {
                // Leave the break for IGWait.
                SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
                break;
            }
        }
    }

    DoMethod(_app(obj), MUIM_Application_RemInputHandler, &tick);
    my->SettleOff = n >= 150;
}

static void h_window_place(Object *win, IPTR act);

//------------------------------------------------------------------------------
// IGPageSet - [PRIVATE] Set page / buttons and display text
// Input:                Message - Top message
//                       Help - Help message
//                       Top - Top page
//                       Bottom - Bottom page
// Return:               TRUE on success, FALSE otherwise
//------------------------------------------------------------------------------
MUIDSP IGPageSet(Class *cls, Object *obj, struct MUIP_IG_PageSet *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // The text as the script gave it, for the ARexx port's TEXT. First: the
    // layout below (IGSettle) runs MUI's input loop, which may answer a TEXT.
    my->PageText = (const char *) msg->Message;

    // Select top and buttons, only if they change: a page group may be drawn
    // again when set to the page it shows, and (working) and (copyfiles) ask
    // for the same pages again and again.
    IPTR top = (IPTR) -1, bottom = (IPTR) -1;

    // New buttons are shown only with the text of their page, below: the old
    // ones stay, ghosted, until then, as in the CBM installer.
    IPTR off = FALSE;

    if(!get(my->Bottom, MUIA_Group_ActivePage, &bottom) ||
       !get(my->Bottom, MUIA_Disabled, &off) ||
       (bottom != (IPTR) msg->Bottom && !off))
    {
        set(my->Bottom, MUIA_Disabled, TRUE);
        off = TRUE;
    }

    // Finish a layout asked for before the page: IGBool's labels, the check
    // boxes of (askoptions).
    IGSettle(obj);

    // A new layout with the text if the pager's weight changes.
    bool fresh = false;

    if(!get(my->Top, MUIA_Group_ActivePage, &top) || top != (IPTR) msg->Top)
    {
        fresh = IGPagerWeight(my, (ULONG) msg->Top);
        set(my->Top, MUIA_Group_ActivePage, msg->Top);
    }

    // Show message. Wrap at 53 characters like the CBM installer.
    IGSetText(my, (const char *) IGWrapString(my, msg->Message ?
              (const char *) msg->Message : "", 53, false), fresh);

    // And the one the text asked for. A window that the layout of a tall
    // text closed opens again (IGTallRescue).
    IGSettle(obj);
    IGTallRescue(my);

    // The buttons come last, once the text is in place. The text of a page
    // after an answer gets a new layout of the window (IGSetText), which
    // takes a while on a 68k; with the buttons set before it, the page stood
    // with its buttons and no prompt for that time (BenchTrash at expert on
    // the test machine, 2026-12-19: Yes/No/Abort and an empty prompt for
    // about two seconds, so the rig could not tell which question it was and
    // answered the wrong one). Until then the buttons of the answered page
    // are hidden (IGWait, and above), so nothing can be clicked before the
    // page is up; and the window has its size (IGSettle).
    if(!get(my->Bottom, MUIA_Group_ActivePage, &bottom) ||
       bottom != (IPTR) msg->Bottom)
    {
        set(my->Bottom, MUIA_Group_ActivePage, msg->Bottom);
    }

    // And can be clicked.
    if(off)
    {
        set(my->Bottom, MUIA_Disabled, FALSE);
    }

    // On AROS/Zune no line wrapping is done in help bubbles. We need to take
    // care of that ourselves. Use 53 characters as limit.
#ifdef __AROS__
    IPTR help = msg->Help ? IGWrapString(my, (const char *) msg->Help, 53,
                                         true) : (IPTR) msg->Help;
#else
    // On MorphOS line wrapping is done in help bubbles, but it doesn't work if
    // the string ends with newlines, so chomping is needed.
    IPTR help = msg->Help ? IGWrapString(my, (const char *) msg->Help,
                                         INT_MAX, true) : (IPTR) msg->Help;
#endif /* __AROS__ */

    // The text has it, and so has the box that scrolls a tall one.
    set(my->Text, MUIA_ShortHelp, help);
    set(my->Tall, MUIA_ShortHelp, help);

    // A window that (effect) placed stays there with its margins when a page
    // makes it larger (h_window_keep), here and in IGWait.
    h_window_keep(my);

    // Always.
    return TRUE;
}

//------------------------------------------------------------------------------
// IGWelcome - Show welcome message. The Level, Log, and Pretend parameters are
//             int32_t pointers that act as both input and output.
// Input:      Message - the welcome message text
//             Level - User level
//             Log - Log to file
//             Pretend - Pretend mode
//             MinLevel - Minimum user level
//             NoPretend - Disable pretend mode
//             NoLog - Disable logging
// Return:     G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGWelcome(Class *cls, Object *obj, struct MUIP_IG_Welcome *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // If the minimum user level is set to 'expert', disable radio buttons
    // to indicate that there is no choice to be made.
    if(msg->MinLevel == 2)
    {
        set(my->UserLevel, MUIA_Disabled, TRUE);
    }
    // If the minimum user level is set to 'average', show 'average' and
    // 'expert' only: the other page of the two radios. Not by hiding one and
    // showing the other (MUIA_ShowMe) while the page they're on is hidden:
    // on MUI 3.8 that left a hole of the background in the window's title
    // bar, over the radios' left edge, for the rest of the run (CyberGraphX
    // V4 Update on the test machine, 2026-12-23).
    else if(msg->MinLevel == 1)
    {
        set(my->Levels, MUIA_Group_ActivePage, 1);

        // Take minimum user level into account.
        set(my->ExpertLevel, MUIA_Radio_Active,
           *((int32_t *) msg->Level) - 1);
    }

    // Set the current user level, on the radio that shows.
    if(msg->MinLevel != 1)
    {
        set(my->UserLevel, MUIA_Radio_Active, *((int32_t *) msg->Level));
    }


    // Show welcome page.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, NULL, P_WELCOME,
       B_PROCEED_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    // Wait for proceed or abort.
    inp_t rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));

    if(rc != G_TRUE)
    {
        return rc;
    }

    // Get the selected user level value. If we have a minimum user
    // level of 'average' we're using a different set of radio buttons.
    // Fetch from the right object and adjust the return value.
    if(msg->MinLevel == 1)
    {
        // Minimum user level 'average'.
        get(my->ExpertLevel, MUIA_Radio_Active, (int32_t *) msg->Level);
        (*((int32_t *) msg->Level))++;
    }
    else
    {
        // Minimum user level 'novice' or 'expert'.
        get(my->UserLevel, MUIA_Radio_Active, (int32_t *) msg->Level);
    }

    // Disable the pretend choice if the NOPRETEND tooltype is used. The
    // default behaviour is to install for real, not to pretend.
    SetAttrs
    (
        my->Pretend,
        MUIA_Radio_Active,
        msg->NoPretend ? 0 : *((int32_t *) msg->Pretend),
        MUIA_Disabled, msg->NoPretend ? TRUE : FALSE,
        TAG_END
    );

    // Disable the 'log to file' choice if the NOLOG tooltype is used.
    // The default behaviour is to not write to a log file.
    SetAttrs
    (
        my->Log,
        MUIA_Radio_Active,
        msg->NoLog ? 0 : *((int32_t *) msg->Log),
        MUIA_Disabled, msg->NoLog ? TRUE : FALSE,
        TAG_END
    );

    // Don't show logging and pretend mode settings to 'Novice' users.
    if(*((int32_t *) msg->Level))
    {
        // Show pretend / log page, a page of its own for the ARexx port.
        (void) IGPageBegin(cls, obj, "SETTINGS", NULL);
        if(!DoMethod(obj, MUIM_IG_PageSet, NULL, NULL, P_PRETEND_LOG,
           B_PROCEED_ABORT))
        {
            // Unknown error.
            GERR(tr(S_UNER));
            return G_ERR;
        }

        // Wait for proceed or abort.
        rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));

        if(rc == G_TRUE)
        {
            // Get pretend and log settings.
            get(my->Log, MUIA_Radio_Active, (int32_t *) msg->Log);
            get(my->Pretend, MUIA_Radio_Active, (int32_t *)
                msg->Pretend);
        }
    }

    // 'Proceed', 'Abort' or 'Exit'.
    return rc;
}

//------------------------------------------------------------------------------
// IGAskFile - Show file / directory requester
// Input:      Message - The prompt
//             Help - Help text
//             NewPath - Allow non-existent defaults
//             Disk - Show drive list first
//             Assign - Logical assign OK as dir
//             Default - Default file / directory
//             Dir - Ask for directory
//             Back - Use 'Back' instead of 'Abort'.
//             File - File / dir return value.
// Return:     G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGAskFile(Class *cls, Object *obj, struct MUIP_IG_AskFile *msg)
{
    // Show file requester page.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, msg->Help, P_ASKFILE,
       B_PROCEED_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    // Like the CBM installer, show the volumes if the volume of the default
    // doesn't exist, (newpath) or not.
    BOOL vol = FALSE;

    // With (disk), the CBM installer doesn't look at the default at all: it
    // opens the requester on the volume list and keeps the default as
    // written, (newpath) or not (askdir 44.10 0x1672c, 43.3 0x16d4; askfile
    // 44.10 0x16bc2, 43.3 0x1a72).
    if(!msg->Disk)
    {
        bool gon = false;
        IPTR dir = (IPTR) h_dirpart((const char *) msg->Default,
                                    msg->Dir ? true : false, &gon);

        vol = gon ? TRUE : FALSE;

        if(!msg->NewPath)
        {
            // Without (newpath), give the default as the CBM installer's
            // requester gives it back: its nearest existing dir, for
            // (askfile) with a '/' and the name of a file that doesn't exist.
            msg->Default = dir;
        }
    }

    // Create ASL file requester
    Object *str, *pop = (Object *) MUI_NewObject
    (
        MUIC_Popasl,
        MUIA_Popasl_Type, ASL_FileRequest,
        ASLFR_DrawersOnly, msg->Dir,
        ASLFR_InitialShowVolumes, msg->Disk || vol,
        ASLFR_TitleText, msg->Dir ? tr(S_SDIR) : tr(S_SFLE),
        MUIA_Popstring_String, str = (Object *)
            MUI_MakeObject(MUIO_String, NULL, PATH_MAX),
        MUIA_Popstring_Button, (Object *)
            MUI_MakeObject(MUIO_PopButton, MUII_PopDrawer),
        TAG_END
    );

    // Open the requester after adding it to the current group.
    if(pop)
    {
        struct IGData *my = INST_DATA(cls, obj);

        // Set default file / dir.
        set(str, MUIA_String_Contents, msg->Default);

        // Prepare before adding requester.
        if(DoMethod(my->Ask, MUIM_Group_InitChange))
        {
            // Add pop up requester.
            DoMethod(my->Ask, OM_ADDMEMBER, pop);

            // Use 'Abort' or 'Back'?
            if(msg->Back)
            {
                // Set 'Back' button.
                set(my->Abort, MUIA_Text_Contents, tr(S_BACK));
            }

            // We're done adding things.
            DoMethod(my->Ask, MUIM_Group_ExitChange);

            // Wait for proceed or abort.
            my->Answer = str;
            inp_t rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));
            my->Answer = NULL;

            if(rc == G_TRUE)
            {
                // Get filename from requester.
                get(str, MUIA_String_Contents, (char **) msg->File);

                if(*((char **) msg->File))
                {
                    // Like the CBM installer, a default that the user leaves
                    // as it is comes back as written, a trailing '/' too
                    // (44.10: the askdir requester 0x166f0 returns its string
                    // gadget as it is). Find out before my->Buf, which may
                    // hold the default, is overwritten.
                    BOOL kept = msg->Default &&
                                !strcmp(*((char **) msg->File),
                                        (const char *) msg->Default);

                    // We need to create a copy of the filename string since
                    // we're about to free the pop up requester.
                    int n = snprintf(my->Buf, sizeof(my->Buf), "%s",
                                     *((char **) msg->File));

                    // Make sure that we succeeded in creating a copy of the
                    // filename.
                    if(n >= 0 && ((size_t) n < sizeof(my->Buf)))
                    {
                        size_t len = strlen(my->Buf);

                        // The ASL appends '/' to dirs, the CBM installer's
                        // own requester doesn't: drop it from a dir picked
                        // with the ASL, not from the default.
                        if(msg->Dir && !kept && len > 1 &&
                           my->Buf[len - 1] == '/')
                        {
                            my->Buf[len - 1] = '\0';
                        }

                        *((char **) msg->File) = my->Buf;
                    }
                }

                if(!*((char **) msg->File))
                {
                    // Unknown error.
                    GERR(tr(S_UNER));
                    rc = G_ERR;
                }
            }

            // Prepare before removing requester.
            if(DoMethod(my->Ask, MUIM_Group_InitChange))
            {
                // Remove pop up requester.
                DoMethod(my->Ask, OM_REMMEMBER, pop);

                if(msg->Back)
                {
                    // Restore 'Abort' if needed.
                    set(my->Abort, MUIA_Text_Contents, tr(S_ABRT));
                }

                // We're done removing things.
                DoMethod(my->Ask, MUIM_Group_ExitChange);

                // Free ASL requester.
                MUI_DisposeObject(pop);

                // Return filename.
                return rc;
            }
        }

        // Free ASL requester.
        MUI_DisposeObject(pop);
    }

    // Unknown error.
    GERR(tr(S_UNER));
    return G_ERR;
}

//------------------------------------------------------------------------------
// IGCopyFilesStart - Show file copy requester
// Input:             Message - The prompt
//                    List - File / dir list
//                    Confirm - User confirmation
// Return:            G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGCopyFilesStart(Class *cls, Object *obj,
                        struct MUIP_IG_CopyFilesStart *msg)
{
    struct IGData *my = INST_DATA(cls, obj);
    pnode_p cur = (pnode_p) msg->List, lst = cur;
    int n = 0, e = 0;

    // No redraws while the list fills up.
    if(msg->Confirm)
    {
        set(my->List, MUIA_List_Quiet, TRUE);
    }

    // For all files and directories to be copied; count the files, and if
    // confirmation is needed, put the entries in the selection list: like the
    // CBM installer (44.10), the source's own entries, or the (choices), not
    // what is in a drawer, which goes with it (h_entry).
    while(cur)
    {
        // Increase the total file count.
        n += cur->type == LG_FILE ? 1 : 0;

        // Add an entry to the selection / deselection list.
        if(msg->Confirm && h_entry(cur))
        {
            DoMethod(Win, MUIM_IG_CopyFilesAdd, h_entry_name(cur));
            e++;
        }

        // Next file / directory.
        cur = cur->next;
    }

    if(msg->Confirm)
    {
        // All ticked, as they were made (IGTick).
        set(my->List, MUIA_List_Quiet, FALSE);
    }

    my->Copying = true;

    if(msg->Confirm && e)
    {
        // Show the file selection page.
        if(DoMethod(Win, MUIM_IG_PageSet, msg->Message,
                    msg->Help, P_FILEDEST, B_PROCEED_SKIP_ABORT))
        {
            inp_t rc;

            // Use 'Abort' or 'Back'?
            if(msg->Back)
            {
                // Set 'Back' button.
                set(my->AbortRun, MUIA_Text_Contents, tr(S_BACK));

                // Wait for 'Proceed', 'Skip' or 'Back'.
                rc = IGTrans(IGWait(obj, MUIV_IG_ProceedRun, 3));

                // Restore 'Abort' button.
                set(my->AbortRun, MUIA_Text_Contents, tr(S_ABRT));
            }
            else
            {
                // Wait for 'Proceed', 'Skip' or 'Abort'.
                rc = IGTrans(IGWait(obj, MUIV_IG_ProceedRun, 3));
            }

            // Did the user confirm?
            if(rc == G_TRUE)
            {
                LONG pos = 0;

                // The list has the entries in the order of 'our' list: walk
                // both at once. An entry that isn't ticked is left out with
                // all that goes with it, a drawer with what's in it
                // (h_entry_drop). Looking up each one by name from the start
                // took time in the square of their number (#274).
                for(cur = lst; cur; cur = cur->next)
                {
                    if(!h_entry(cur))
                    {
                        continue;
                    }

                    struct IGTickEntry *ent = NULL;
                    DoMethod(my->List, MUIM_List_GetEntry, pos++, &ent);

                    if(!ent || !ent->On)
                    {
                        // Left out, and the files that go with it.
                        n -= h_entry_drop(cur);
                    }
                }
            }
            else
            {
                // Skip or abort.
                return rc;
            }
        }
    }


    // Show file copy page.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, NULL, P_COPYFILES,
       B_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return (IPTR) G_ERR;
    }

    // Configure gauge so that one tick == one file.
    SetAttrs(my->Progress, MUIA_Gauge_Max, n, MUIA_Gauge_Current, 0, TAG_END);

    // Always true.
    return (IPTR) G_TRUE;
}

//------------------------------------------------------------------------------
// IGPollDue - [PRIVATE] Is it time for a copy to look for a click on Abort and
//             for ARexx commands? About every 60 ms (3 ticks): often enough to
//             answer at once, and seldom enough not to slow the copy. By the
//             clock, not by the number of blocks, so that the size of a block
//             doesn't matter (#274).
// Input:      struct IGData *my:  The window's data.
// Return:     TRUE if so, FALSE otherwise.
//------------------------------------------------------------------------------
static BOOL IGPollDue(struct IGData *my)
{
    struct DateStamp now;

    DateStamp(&now);

    // Ticks since midnight. Going back means a new day.
    LONG tck = now.ds_Minute * 60 * TICKS_PER_SECOND + now.ds_Tick;

    if(my->Polled && tck >= my->PollLast && tck - my->PollLast < 3)
    {
        return FALSE;
    }

    my->Polled = true;
    my->PollLast = tck;
    return TRUE;
}

//------------------------------------------------------------------------------
// IGCopyFilesSetCur - Show current file
// Input:              File - filename
//                     NoGauge - Hide file gauge
//                     Back - Use 'Back' instead of 'Abort'.
// Return:             G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGCopyFilesSetCur(Class *cls, Object *obj,
                         struct MUIP_IG_CopyFilesSetCur *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    if(msg->File)
    {
        char *file = (char *) msg->File;
        size_t len = strlen(file);
        struct TextExtent ext;

        // Toggle 'Abort' and 'Back'? An InstallerLG extension: the progress
        // page of the CBM installer 44.10 reads Abort Install, (back) or not
        // (_lg_test_ on 3.9). Kept by design, as being able to go back from
        // a copy is useful; the close gadget still ends the installation.
        if(msg->Back != my->CopyBack)
        {
            // Save value.
            my->CopyBack = msg->Back;

            // Set new button text.
            set(my->AbortOnly, MUIA_Text_Contents,
                my->CopyBack ? tr(S_BACK) : tr(S_ABRT));
        }

        // Get the number of characters that can be shown given the width of
        // the gauge and the contents of the string.
        IPTR max = TextFit(_rp(my->Progress), file, len, &ext, NULL, 1,
                            _mwidth(my->Progress), _mheight(my->Progress));

        // Copy as much as fits. The gauge redraws from the pointer it's given,
        // and the caller frees the file name when (copyfiles) ends; a redraw
        // after that read freed memory and crashed (Beam68). The gauge reads
        // its text as a format string (%ld is the current value), so every '%'
        // is doubled.
        size_t pos = 0;

        for(size_t i = 0; i < len && i < max && pos + 2 < sizeof(my->Cur); i++)
        {
            if(file[i] == '%')
            {
                my->Cur[pos++] = '%';
            }

            my->Cur[pos++] = file[i];
        }

        my->Cur[pos] = '\0';
        file = my->Cur;

        // Update progress bar. Text and number.
        if(!msg->NoGauge)
        {
            IPTR cur = 0;

            // Get current progress.
            get(my->Progress, MUIA_Gauge_Current, &cur);

            // Add another file on top (one file = one tick).
            SetAttrs(my->Progress, MUIA_Gauge_InfoText, file,
                     MUIA_Gauge_Current, ++cur, TAG_END);
        }
        else
        {
            // Update text only, ignore the gauge.
            set(my->Progress, MUIA_Gauge_InfoText, file);
        }
    }
    else if(IGPollDue(my))
    {
        // Give the user a chance to abort, and the ARexx port its commands:
        // handle the input that is pending, without waiting for more. It was
        // a wait for a 10 ms tick every 64th block (#274).
        IPTR rs = IGWait(obj, MUIV_IG_Tick, 2);

        if(rs != MUIV_IG_Tick)
        {
            // Abort or exit.
            return IGTrans(rs);
        }
    }

    // Next block.
    return (IPTR) G_TRUE;
}

//------------------------------------------------------------------------------
// IGCopyFilesEnd - End of file copy
// Input:           -
// Return:          G_TRUE
//------------------------------------------------------------------------------
MUIDSP IGCopyFilesEnd(Class *cls, Object *obj)
{
    struct IGData *my = INST_DATA(cls, obj);

    my->Copying = false;

    // Leave the file list the way we found it (empty).
    DoMethod(my->List, MUIM_List_Clear);

    // Always true.
    return (IPTR) G_TRUE;
}

//------------------------------------------------------------------------------
// IGCopyFilesAdd - Add files to (expert) file (de)selector
// Input:           File - Name of file (or dir)
// Return:          TRUE
//------------------------------------------------------------------------------
MUIDSP IGCopyFilesAdd(Class *cls, Object *obj,
                      struct MUIP_IG_CopyFilesAdd *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // Insert filename, ticked (IGTick).
    DoMethod(my->List, MUIM_List_Insert, &(msg->File), 1,
        MUIV_List_Insert_Bottom);

    // Always true.
    return (IPTR) TRUE;
}


//------------------------------------------------------------------------------
// IGExit - Say goodbye and close GUI
// Input    Message - The prompt
// Return:  TRUE
//------------------------------------------------------------------------------
MUIDSP IGExit(Class *cls, Object *obj, struct MUIP_IG_Exit *msg)
{
    // Silence.
    (void) cls;
    (void) obj;
    (void) msg;

    // Do nothing.
    return G_TRUE;
}

//------------------------------------------------------------------------------
// IGWorking - Show busy message
// Input:      Message - The message
// Return:     G_TRUE / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGWorking(Class *cls, Object *obj, struct MUIP_IG_Working *msg)
{
    // Silence.
    (void) cls;

    // Set correct page and button combination.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, NULL, P_MESSAGE, B_NONE))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    // The message is already shown.
    return G_TRUE;
}

#define FX_LUT    512
#define FX_NONE   0xffff

// (effect) in true color: rows computed and written at a time, and the size of
// the radial's blocks, a whole number of them in FX_ROWS. A block's pixels are
// whole longwords at any pixel size, FX_PIX of them at the most (h_fx_steps).
#define FX_ROWS   16
#define FX_PIX    4
#if FX_PIX != 4
# error "h_fx_blocks() stores a block as four longwords"
#endif

//------------------------------------------------------------------------------
// Name:        h_fx_fill
// Description: An (effect) fill, and the grid of the pens on the screen set to
//              its pen. On a native (planar) screen it writes only the
//              bitplanes where the pens it covers differ from its own, all of
//              them where that isn't known; on an RTG screen, which has no
//              planes, all of them. The grid's rows are walked with a pointer:
//              on a 68000 a multiplication is a library call.
// Input:       struct RastPort *rp:    The backdrop's RastPort.
//              int rtg:                RTG screen?
//              UWORD *on:              The grid, a pen a square.
//              int gw:                 Squares in a row of the grid.
//              int x0, y0, x1, y1:     The fill.
//              LONG pen:               The pen.
// Return:      -
//------------------------------------------------------------------------------
static void h_fx_fill(struct RastPort *rp, int rtg, UWORD *on, int gw, int x0,
                      int y0, int x1, int y1, LONG pen)
{
    UWORD *r0 = on + y0 / FX_BLOCK * gw;
    const UWORD *r1 = on + y1 / FX_BLOCK * gw;
    int u0 = x0 / FX_BLOCK, u1 = x1 / FX_BLOCK;
    ULONG wm = rtg ? 0xff : 0;

    for(const UWORD *r = r0; wm != 0xff && r <= r1; r += gw)
    {
        for(int u = u0; u <= u1; u++)
        {
            ULONG o = r[u];
            wm |= o == FX_NONE ? 0xff : (o ^ (ULONG) pen) & 0xff;
        }
    }

    SetWriteMask(rp, wm);
    SetAPen(rp, pen);
    RectFill(rp, x0, y0, x1, y1);

    for(UWORD *r = r0; r <= r1; r += gw)
    {
        for(int u = u0; u <= u1; u++)
        {
            r[u] = (UWORD) pen;
        }
    }
}

#ifdef LG_FX_RGB
//------------------------------------------------------------------------------
// Name:        h_fx_mix
// Description: A color between two, for (effect).
// Input:       ULONG a, b:     The colors, 0xRRGGBB.
//              int n, d:       How far from a to b: n / d.
// Return:      ULONG:          The color, 0xRRGGBB.
//------------------------------------------------------------------------------
static ULONG h_fx_mix(ULONG a, ULONG b, int n, int d)
{
    ULONG c = 0;

    for(int sft = 16; sft >= 0; sft -= 8)
    {
        int x = (int) ((a >> sft) & 0xff), y = (int) ((b >> sft) & 0xff);
        c |= (ULONG) (x + (y - x) * n / d) << sft;
    }

    return c;
}

//------------------------------------------------------------------------------
// Name:        h_fx_pix
// Description: A color as a pixel of an array for WritePixelArray, its bytes
//              in memory order whatever the CPU's: A, R, G and B (RECTFMT_ARGB)
//              when fmt is 0, else on AmigaOS 3 those of the Picasso96 format
//              fmt, the bitmap's own, so that writing them needs no converting.
// Input:       ULONG fmt:      0, or a Picasso96 RGBFTYPE.
//              ULONG c:        The color, 0xRRGGBB.
//              ULONG *px:      Out: the pixel, in its first bytes.
// Return:      int:            Bytes in a pixel, 0 for a format it can't do.
//------------------------------------------------------------------------------
static int h_fx_pix(ULONG fmt, ULONG c, ULONG *px)
{
    UBYTE r = (UBYTE) (c >> 16), g = (UBYTE) (c >> 8), b = (UBYTE) c,
          o[4] = { 0, r, g, b };
    int n = 4;

# ifdef __amigaos3__
    // 16 bits: 5 bits red and blue and 6 or 5 green, in the CPU's order or,
    // the PC formats, the other.
    UWORD v = 0;
    bool pc = fmt != RGBFB_R5G6B5 && fmt != RGBFB_R5G5B5;

    switch(fmt)
    {
        case 0:
        case RGBFB_A8R8G8B8:
            break;

        case RGBFB_R8G8B8:
            o[0] = r; o[1] = g; o[2] = b; n = 3;
            break;

        case RGBFB_B8G8R8:
            o[0] = b; o[1] = g; o[2] = r; n = 3;
            break;

        case RGBFB_A8B8G8R8:
            o[1] = b; o[3] = r;
            break;

        case RGBFB_R8G8B8A8:
            o[0] = r; o[1] = g; o[2] = b; o[3] = 0;
            break;

        case RGBFB_B8G8R8A8:
            o[0] = b; o[1] = g; o[2] = r; o[3] = 0;
            break;

        case RGBFB_R5G6B5:
        case RGBFB_R5G6B5PC:
            v = (UWORD) ((r >> 3) << 11 | (g >> 2) << 5 | b >> 3); n = 2;
            break;

        case RGBFB_B5G6R5PC:
            v = (UWORD) ((b >> 3) << 11 | (g >> 2) << 5 | r >> 3); n = 2;
            break;

        case RGBFB_R5G5B5:
        case RGBFB_R5G5B5PC:
            v = (UWORD) ((r >> 3) << 10 | (g >> 3) << 5 | b >> 3); n = 2;
            break;

        case RGBFB_B5G5R5PC:
            v = (UWORD) ((b >> 3) << 10 | (g >> 3) << 5 | r >> 3); n = 2;
            break;

        default:
            return 0;
    }

    if(n == 2)
    {
        o[0] = (UBYTE) (pc ? v : v >> 8);
        o[1] = (UBYTE) (pc ? v >> 8 : v);
    }
# else
    (void) fmt;
# endif

    memcpy(px, o, sizeof(*px));
    return n;
}

//------------------------------------------------------------------------------
// Name:        h_fx_put
// Description: FX_PIX pixels of one color into a row, for (effect).
// Input:       UBYTE *p:       Where in the row.
//              ULONG v:        The pixel, from h_fx_pix().
//              int n:          Bytes in a pixel: 2, 3 or 4.
// Return:      UBYTE *:        Past them.
//------------------------------------------------------------------------------
static UBYTE *h_fx_put(UBYTE *p, ULONG v, int n)
{
    UBYTE o[4];
    memcpy(o, &v, sizeof(o));

    if(n == 4)
    {
        ULONG *q = (ULONG *) p;

        for(int k = 0; k < FX_PIX; k++)
        {
            *q++ = v;
        }
    }
    else if(n == 2)
    {
        UWORD u, *q = (UWORD *) p;
        memcpy(&u, o, sizeof(u));

        for(int k = 0; k < FX_PIX; k++)
        {
            *q++ = u;
        }
    }
    else
    {
        UBYTE *q = p;

        for(int k = 0; k < FX_PIX; k++)
        {
            *q++ = o[0];
            *q++ = o[1];
            *q++ = o[2];
        }
    }

    return p + n * FX_PIX;
}

//------------------------------------------------------------------------------
// Name:        h_fx_steps
// Description: The blocks of (effect)'s true-color radial, ready to store: for
//              each step 0 to n, FX_PIX pixels of its color from a to b, the
//              color h_fx_mix() gives it. FX_PIX longwords a step, of which
//              the first FX_PIX * bpp / 4 are the block. The colors are stepped
//              with a quotient and a remainder for each channel, so there's no
//              division per step (in 68000 code a library call).
// Input:       ULONG a, b:     The first and last color, 0xRRGGBB.
//              int n:          The last step.
//              ULONG fmt:      The pixels' format, see h_fx_pix().
//              int bpp:        Bytes in a pixel, from h_fx_pix().
//              ULONG *tab:     Room for (n + 1) * FX_PIX longwords.
// Return:      -
//------------------------------------------------------------------------------
static void h_fx_steps(ULONG a, ULONG b, int n, ULONG fmt, int bpp, ULONG *tab)
{
    int x[3], m[3], up[3], q[3] = { 0, 0, 0 }, r[3] = { 0, 0, 0 };

    for(int k = 0; k < 3; k++)
    {
        int sft = 16 - 8 * k, y = (int) ((b >> sft) & 0xff);

        x[k] = (int) ((a >> sft) & 0xff);
        up[k] = y >= x[k];
        m[k] = up[k] ? y - x[k] : x[k] - y;
    }

    for(int i = 0; i <= n; i++)
    {
        ULONG c = 0, v;

        for(int k = 0; k < 3; k++)
        {
            c = (c << 8) | (ULONG) (up[k] ? x[k] + q[k] : x[k] - q[k]);

            // The next step's: (y - x) * (i + 1) / n, truncated toward zero
            // as in h_fx_mix().
            for(r[k] += m[k]; n > 0 && r[k] >= n; r[k] -= n)
            {
                q[k]++;
            }
        }

        // The longwords past a block of 2 or 3 bytes a pixel are stored
        // too (h_fx_blocks), so they're set, to 0.
        memset(tab + i * FX_PIX, 0, sizeof(ULONG) * FX_PIX);
        h_fx_pix(fmt, c, &v);
        h_fx_put((UBYTE *) (tab + i * FX_PIX), v, bpp);
    }
}

//------------------------------------------------------------------------------
// Name:        h_fx_blocks
// Description: A row of (effect)'s true-color radial: n blocks, each FX_PIX
//              pixels of its step's color from h_fx_steps(). The squared
//              distance of the next block is this one's plus a step that grows
//              by 2 * FX_PIX * FX_PIX, so no multiplication. Every block stores
//              FX_PIX longwords and the next starts nw longwords on, so there
//              is no branch on the pixel size. A function of its own, as it
//              runs for every block: so that a 68000 compiler keeps it all in
//              registers (inside h_fx_rgb() it read three of them from the
//              stack each block).
// Input:       ULONG *q:           The row, with FX_PIX longwords of room past
//                                  its end.
//              const ULONG *tab:   The steps' blocks.
//              int nw:             Longwords in a block, FX_PIX * bpp / 4.
//              LONG d, st:         The first block's squared distance and the
//                                  step to the next one's.
//              int sh, last:       The shift from a squared distance to a
//                                  step, and the last step.
//              int n:              Blocks in the row.
// Return:      -
//------------------------------------------------------------------------------
static void __attribute__((noinline)) h_fx_blocks(ULONG *q, const ULONG *tab,
                                                  int nw, LONG d, LONG st,
                                                  int sh, LONG last, int n)
{
    while(n-- > 0)
    {
        LONG i = d >> sh;
        const ULONG *s = tab + (i < last ? i : last) * FX_PIX;

        q[0] = s[0];
        q[1] = s[1];
        q[2] = s[2];
        q[3] = s[3];
        q += nw;
        d += st;
        st += 2 * FX_PIX * FX_PIX;
    }
}

//------------------------------------------------------------------------------
// Name:        h_fx_rect
// Description: Fill a rectangle with a color, not a pen, for (effect).
// Input:       struct RastPort *rp:    The backdrop's RastPort.
//              bool cgx:               cybergraphics.library, or Picasso96.
//              int x0, y0, x1, y1:     The rectangle.
//              ULONG c:                The color, 0xRRGGBB.
// Return:      -
//------------------------------------------------------------------------------
static void h_fx_rect(struct RastPort *rp, bool cgx, int x0, int y0, int x1,
                      int y1, ULONG c)
{
    if(cgx)
    {
        FillPixelArray(rp, (UWORD) x0, (UWORD) y0, (UWORD) (x1 - x0 + 1),
                       (UWORD) (y1 - y0 + 1), c);
    }
# ifdef __amigaos3__
    else
    {
        p96RectFill(rp, (UWORD) x0, (UWORD) y0, (UWORD) x1, (UWORD) y1, c);
    }
# endif
}

//------------------------------------------------------------------------------
// Name:        h_fx_rows
// Description: Write rows of pixels, for (effect).
// Input:       struct RastPort *rp:    The backdrop's RastPort.
//              bool cgx:               cybergraphics.library (ARGB), or
//                                      Picasso96 (format fmt).
//              UBYTE *px:              The pixels.
//              int bpr:                Bytes from a row to the next.
//              ULONG fmt:              Their Picasso96 format, see h_fx_pix().
//              int w:                  Pixels in a row.
//              int y, n:               The first row and how many.
// Return:      -
//------------------------------------------------------------------------------
static void h_fx_rows(struct RastPort *rp, bool cgx, UBYTE *px, int bpr,
                      ULONG fmt, int w, int y, int n)
{
    if(cgx)
    {
        WritePixelArray(px, 0, 0, (UWORD) bpr, rp, 0, (UWORD) y, (UWORD) w,
                        (UWORD) n, RECTFMT_ARGB);
    }
# ifdef __amigaos3__
    else
    {
        struct RenderInfo ri = { px, (WORD) bpr, 0,
                                 fmt ? (RGBFTYPE) fmt : RGBFB_A8R8G8B8 };
        p96WritePixelArray(&ri, 0, 0, rp, 0, (UWORD) y, (UWORD) w,
                           (UWORD) n);
    }
# else
    (void) fmt;
# endif
}

//------------------------------------------------------------------------------
// Name:        h_rgb_open
// Description: Open what writes colors, not pens, to an RTG screen of more than
//              256 colors, for (effect) and (backdrop): cybergraphics.library,
//              but on AmigaOS 3 Picasso96API.library first: Picasso96 comes
//              with a cybergraphics.library of its own, and its own calls take
//              the bitmap's format, which needs no converting. Opened here on
//              AmigaOS 3 and 4, elsewhere by the start-up code.
// Input:       -
// Return:      int:    1 cybergraphics.library, 2 Picasso96, 0 neither.
//------------------------------------------------------------------------------
static int h_rgb_open(void)
{
# ifdef __amigaos3__
    P96Base = OpenLibrary("Picasso96API.library", 2);
    CyberGfxBase = P96Base ? NULL : OpenLibrary("cybergraphics.library", 41);
# elif defined(__amigaos4__)
    CyberGfxBase = OpenLibrary("cybergraphics.library", 41);
# endif
# ifdef __amigaos4__
    ICyberGfx = CyberGfxBase ? (struct CyberGfxIFace *)
                GetInterface(CyberGfxBase, "main", 1, NULL) : NULL;
    int lib = ICyberGfx ? 1 : 0;
# else
    int lib = CyberGfxBase ? 1 : 0;
# endif
# ifdef __amigaos3__
    lib = lib ? lib : (P96Base ? 2 : 0);
# endif

    return lib;
}

//------------------------------------------------------------------------------
// Name:        h_rgb_close
// Description: Close what h_rgb_open() opened.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
static void h_rgb_close(void)
{
# ifdef __amigaos4__
    if(ICyberGfx)
    {
        DropInterface((struct Interface *) ICyberGfx);
        ICyberGfx = NULL;
    }
# endif
# if defined(__amigaos3__) || defined(__amigaos4__)
    if(CyberGfxBase)
    {
        CloseLibrary(CyberGfxBase);
        CyberGfxBase = NULL;
    }
# endif
# ifdef __amigaos3__
    if(P96Base)
    {
        CloseLibrary(P96Base);
        P96Base = NULL;
    }
# endif
}

//------------------------------------------------------------------------------
// Name:        h_fx_rgb
// Description: Draw (effect) in true color on an RTG screen of more than 256
//              colors, as 44.10 does on a screen of 24 bits or more: no pens, a
//              color for each of up to FX_LUT steps of the squared distance
//              (radial) or for each row (horizontal). A coarse pass first, four
//              colors in big blocks, to fill the screen at once; then for the
//              radial effect rows of FX_PIX by FX_PIX blocks, FX_ROWS rows at a
//              time, and for the horizontal effect a fill a color. With cybergraphics.library, or on
//              AmigaOS 3 Picasso96API.library, opened for the effect only.
// Input:       struct Window *win:     The backdrop window.
//              const struct MUIP_IG_Effect *msg:   The effect and its colors.
// Return:      bool:   'true' if drawn, 'false' if the screen or the system
//                      isn't for it: then it's drawn with pens.
//------------------------------------------------------------------------------
static bool h_fx_rgb(struct Window *win, const struct MUIP_IG_Effect *msg)
{
    struct RastPort *rp = win->RPort;
    struct BitMap *bm = rp->BitMap;
    int w = win->Width, h = win->Height;

    // A chunky bitmap of more than 256 colors only, and room to draw.
    if(w <= 0 || h <= 0 || GetBitMapAttr(bm, BMA_DEPTH) <= 8 ||
       (GetBitMapAttr(bm, BMA_FLAGS) & BMF_STANDARD))
    {
        return false;
    }

    // cybergraphics.library or Picasso96 (h_rgb_open).
    int lib = h_rgb_open();
    bool cgx = lib == 1, any = lib != 0;

    // The colors of the steps, then rows of pixels.
    // The pixels' format: ARGB, or on Picasso96 the bitmap's own if it's one
    // h_fx_pix() can do. Rows of whole blocks, FX_PIX pixels each.
    ULONG fmt = 0, tmp;
# ifdef __amigaos3__
    fmt = P96Base ? p96GetBitMapAttr(bm, P96BMA_RGBFORMAT) : 0;
# endif
    int bpp = h_fx_pix(fmt, 0, &tmp);

    if(!bpp)
    {
        fmt = 0;
        bpp = h_fx_pix(fmt, 0, &tmp);
    }

    // The steps' blocks (h_fx_steps), then the rows, and a block's room past
    // their end (h_fx_blocks).
    int bpr = (w + FX_PIX - 1) / FX_PIX * FX_PIX * bpp;
    ULONG *tab = any ? malloc(sizeof(ULONG) * (FX_LUT + 1) * FX_PIX +
                              (size_t) bpr * FX_ROWS + sizeof(ULONG) * FX_PIX)
                     : NULL;

    if(tab)
    {
        ULONG c1 = msg->ColorStart & 0xffffff, c2 = msg->ColorEnd & 0xffffff;
        UBYTE *px = (UBYTE *) (tab + (FX_LUT + 1) * FX_PIX);
        int top = FX_BLOCK;

        // Blocks of the coarse pass: the largest power of two up to half the
        // window's longer side, as with pens.
        while(top * 4 <= (w > h ? w : h))
        {
            top <<= 1;
        }

        if(msg->Effect & G_RADIAL)
        {
            // Center, table and scale as in 44.10 (see IGEffect): the first
            // color in the middle, the last at the power of two above the
            // squared distance of the lower left corner. No square roots.
            int cx = w * 3 / 4, cy = h / 5, sh = 0, last, bits = 0;
            LONG rr = (LONG) cx * cx + (LONG) (h - cy) * (h - cy);

            while(rr >> bits)
            {
                bits++;
            }

            sh = bits > 9 ? bits - 9 : 0;
            last = (1 << bits) >> sh;

            h_fx_steps(c1, c2, last, fmt, bpp, tab);

            // Coarse: four colors, each that of its first step. A run of
            // blocks of one color is one fill.
            for(int y = 0; y < h; y += top)
            {
                int y1 = y + top < h ? y + top - 1 : h - 1, x0 = 0, cur = -1;

                for(int x = 0; x < w + top; x += top)
                {
                    LONG dx = x + top / 2 - cx, dy = y + top / 2 - cy,
                         i = (dx * dx + dy * dy) >> sh;
                    int q = x < w ? (int) ((i < last ? i : last) * 4 /
                                           (last + 1)) : -1;

                    if(q != cur)
                    {
                        if(cur >= 0)
                        {
                            h_fx_rect(rp, cgx, x0, y, x - 1 < w - 1 ? x - 1 :
                                      w - 1, y1, h_fx_mix(c1, c2, cur * last /
                                      4, last));
                        }

                        cur = q;
                        x0 = x;
                    }
                }
            }

            // Fine: blocks of FX_PIX by FX_PIX pixels (the user: "no need
            // going lower than 4 pixels"), each the color of its middle's
            // step, written FX_ROWS rows at a time: a block row's first row
            // by h_fx_blocks(), copied to its others. At A1200 speed (a 68030
            // without JIT, uaegfx 960x540x32) computing the blocks took 0.40
            // s an effect of 0.68 with h_fx_mix() for each step and
            // h_fx_put() for each block.
            for(int y0 = 0; y0 < h; y0 += FX_ROWS)
            {
                int n = h - y0 < FX_ROWS ? h - y0 : FX_ROWS;

                for(int r = 0; r < n; r += FX_PIX)
                {
                    UBYTE *row = px + (size_t) r * bpr;
                    LONG dx = FX_PIX / 2 - cx, dy = y0 + r + FX_PIX / 2 - cy;

                    h_fx_blocks((ULONG *) row, tab, FX_PIX * bpp / 4,
                                dx * dx + dy * dy,
                                2 * FX_PIX * dx + FX_PIX * FX_PIX, sh, last,
                                (w + FX_PIX - 1) / FX_PIX);

                    for(int k = 1; k < FX_PIX && r + k < n; k++)
                    {
                        memcpy(row + (size_t) k * bpr, row, (size_t) bpr);
                    }
                }

                h_fx_rows(rp, cgx, px, bpr, fmt, w, y0, n);
            }
        }
        else
        {
            // Rows from the first color to the last, top down. Coarse: four
            // bands, each the color of its first row. Fine: bands of FX_PIX
            // rows, as the radial's blocks, each the color of its middle row;
            // a run of bands of one color is one fill. A fill for every row
            // that changes color took three times master's pens (uaegfx
            // 960x540x24, a 68030 at A1200 speed: 0.15 s an effect, 0.05).
            int dh = h > 1 ? h - 1 : 1;

            for(int j = 0; j < 4; j++)
            {
                int y0 = j * h / 4, y1 = (j + 1) * h / 4 - 1;

                if(y1 >= y0)
                {
                    h_fx_rect(rp, cgx, 0, y0, w - 1, y1,
                              h_fx_mix(c1, c2, y0, dh));
                }
            }

            ULONG cur = h_fx_mix(c1, c2, FX_PIX / 2 < h ? FX_PIX / 2 : h - 1,
                                 dh);

            for(int y0 = 0, y = FX_PIX; y0 < h; y += FX_PIX)
            {
                int m = y + FX_PIX / 2 < h ? y + FX_PIX / 2 : h - 1;
                ULONG c = y < h ? h_fx_mix(c1, c2, m, dh) : ~(ULONG) 0;

                if(c != cur)
                {
                    h_fx_rect(rp, cgx, 0, y0, w - 1, (y < h ? y : h) - 1, cur);
                    cur = c;
                    y0 = y;
                }
            }
        }

        free(tab);
    }

    h_rgb_close();
    return tab != NULL;
}
#ifdef LG_BD_ALPHA
//------------------------------------------------------------------------------
// Name:        h_bd_alpha
// Description: Draw a picture that has an alpha channel over what's on the
//              window, for (backdrop), on a true color screen (24 or 32 bits a
//              pixel): each pixel is mixed with the one under it by its alpha.
//              The picture is read from its datatype at its own size, a row at
//              a time, as ARGB (PDTM_READPIXELARRAY), and shown at another one
//              by taking the nearest pixel; what's under it is read and written
//              a row at a time too, as ARGB, by cybergraphics.library
//              (h_rgb_open()).
// Input:       struct RastPort *rp:        The backdrop's RastPort.
//              const struct bd_mix *mix:   The picture and where it goes.
// Return:      -
//------------------------------------------------------------------------------
static void h_bd_alpha(struct RastPort *rp, const struct bd_mix *mix)
{
    LONG last = -1;

    for(LONG y = 0; y < mix->dh; y++)
    {
        // The picture's row for this one, read once for the rows it makes.
        LONG v = mix->tile ? y % mix->ph : mix->sy + y,
             top = v * mix->sh / mix->ph;

        if(top != last)
        {
            struct pdtBlitPixelArray bpa =
            {
                PDTM_READPIXELARRAY, mix->row, PBPAFMT_ARGB,
                (ULONG) mix->sw * 4, 0, (ULONG) top, (ULONG) mix->sw, 1
            };

            // Nothing drawn of a row that can't be read: no alpha.
            memset(mix->row, 0, (size_t) mix->sw * 4);
            DoMethodA(mix->dto, (Msg) &bpa);
            last = top;
        }

        // What's under it.
        ReadPixelArray(mix->out, 0, 0, (UWORD) (mix->dw * 4), rp,
                       (UWORD) mix->dx, (UWORD) (mix->dy + y),
                       (UWORD) mix->dw, 1, RECTFMT_ARGB);

        // Each pixel by its alpha over the one under it.
        for(LONG x = 0; x < mix->dw; x++)
        {
            LONG u = mix->tile ? x % mix->pw : mix->sx + x;
            const UBYTE *src = mix->row + (size_t) (u * mix->sw / mix->pw) * 4;
            UBYTE *dst = mix->out + (size_t) x * 4;
            unsigned alp = src[0];

            for(int chn = 1; chn < 4; chn++)
            {
                dst[chn] = (UBYTE) ((src[chn] * alp + dst[chn] * (255 - alp) +
                                     127) / 255);
            }
        }

        // Back where it was.
        WritePixelArray(mix->out, 0, 0, (UWORD) (mix->dw * 4), rp,
                        (UWORD) mix->dx, (UWORD) (mix->dy + y),
                        (UWORD) mix->dw, 1, RECTFMT_ARGB);
    }
}

//------------------------------------------------------------------------------
// Name:        h_bd_has_alpha
// Description: Whether a (backdrop) picture's datatype hands its alpha over:
//              one that keeps none reads 0 for every pixel (the 3.9 rig's,
//              _lg_test_ on #414), which would leave nothing of the picture.
//              Read a row at a time as ARGB, up to the first pixel that isn't
//              clear.
// Input:       Object *dto:    The picture, laid out.
//              UBYTE *row:     Room for a row of it, ARGB.
//              LONG sw, sh:    Its size.
// Return:      bool:   'true' if a pixel's alpha isn't 0.
//------------------------------------------------------------------------------
static bool h_bd_has_alpha(Object *dto, UBYTE *row, LONG sw, LONG sh)
{
    for(LONG y = 0; y < sh; y++)
    {
        struct pdtBlitPixelArray bpa =
        {
            PDTM_READPIXELARRAY, row, PBPAFMT_ARGB, (ULONG) sw * 4, 0,
            (ULONG) y, (ULONG) sw, 1
        };

        memset(row, 0, (size_t) sw * 4);
        DoMethodA(dto, (Msg) &bpa);

        for(LONG x = 0; x < sw; x++)
        {
            if(row[x * 4])
            {
                return true;
            }
        }
    }

    return false;
}
#endif /* LG_BD_ALPHA */

#endif /* LG_FX_RGB */

//------------------------------------------------------------------------------
// IGEffect -  Show gradient backdrop.
// Input:      Effect - Type and position
//             ColorStart - First color in gradient.
//             ColorEnd - Last color in gradient.
// Return:     G_TRUE / G_FALSE / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGEffect(Class *cls, Object *obj, const struct MUIP_IG_Effect *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // Do we have anything to do?
    if(!(msg->Effect & G_EFFECT))
    {
        // No gradient (the type none) and no screen of its own (refer to
        // run()): the window goes where the position says, as in 44.10.
        struct Window *iwn = NULL;
        my->Place = msg->Effect & G_POSITION;
        h_window_place(obj, my->Place);

        if(get(obj, MUIA_Window_Window, &iwn) && iwn)
        {
            my->PlaceW = iwn->Width;
            my->PlaceH = iwn->Height;
        }

        return G_FALSE;
    }

    // Release the last effect's pens before getting new ones.
    while(my->FxPens > 0)
    {
        my->FxPens--;

        if(my->Scr && my->FxCm == my->Scr->ViewPort.ColorMap)
        {
            ReleasePen(my->FxCm, my->FxPen[my->FxPens]);
        }
    }

    // Don't trust Init().
    if(my->Scr && my->Win)
    {
        // The gradient goes over any (backdrop) picture, and is kept for the
        // next picture (IGBackdrop).
        my->BackOn = false;
        my->FxSet = true;
        my->FxEff = msg->Effect;
        my->FxCl1 = msg->ColorStart;
        my->FxCl2 = msg->ColorEnd;

        // The installer window where the effect puts it, as in 44.10, unless
        // the gradient is only drawn again, where the user may have moved it.
        if(!my->FxAgain)
        {
            struct Window *iwn = NULL;
            my->Place = msg->Effect & G_POSITION;
            h_window_place(obj, my->Place);

            if(get(obj, MUIA_Window_Window, &iwn) && iwn)
            {
                my->PlaceW = iwn->Width;
                my->PlaceH = iwn->Height;
            }
        }

#ifdef LG_FX_RGB
        // Pixel by pixel where the screen and the system are for it.
        if(h_fx_rgb(my->Win, msg))
        {
            return G_TRUE;
        }
#endif /* LG_FX_RGB */

        // Allocate pen for the gradient.
        LONG pn = ObtainPen(my->Scr->ViewPort.ColorMap, -1, 0, 0, 0,
                            PEN_EXCLUSIVE | PEN_NO_SETCOLOR);

        // Valid pen?
        if(pn != -1)
        {
            // The bands get pens, each set once. On a palette screen (8 bits
            // or less) a pen's color is that of every pixel drawn with it:
            // there they share up to a quarter of the palette, kept until
            // the next effect or the screen closes, leaving pens for
            // pictures. Elsewhere a pen a band, released when drawn.
            struct ColorMap *cm = my->Scr->ViewPort.ColorMap;
            struct BitMap *bm = my->Win->RPort->BitMap;
            LONG dep = GetBitMapAttr(bm, BMA_DEPTH);
            int pal = dep <= 8, cap = pal ? (1 << dep) >> 2 : FX_COLORS,

                // A graphics card's bitmap rather than the chipset's planar
                // one, where filling is slow: on an A1200 one fill of a 256
                // color screen takes more than a second.
                rtg = !(GetBitMapAttr(bm, BMA_FLAGS) & BMF_STANDARD);

            my->FxCm = cm;
            my->FxPen[my->FxPens++] = pn;

            // Get 8-bit RGB start and stop values.
            int r1 = (msg->ColorStart >> 16) & 0xff,
                g1 = (msg->ColorStart >> 8) & 0xff,
                b1 = msg->ColorStart & 0xff, r2 = (msg->ColorEnd >> 16) & 0xff,
                g2 = (msg->ColorEnd >> 8) & 0xff, b2 = msg->ColorEnd & 0xff,

                w = my->Win->Width, h = my->Win->Height,

                // Colors in the gradient, all of them in the last pass.
                s = rtg ? FX_COLORS : FX_COLORS * FX_BLOCK / FX_NATIVE;

            // Backdrop big enough?
            if(w > 0 && h > 0)
            {
                // Center of the radial effect, where CBM Installer 44.10 has
                // it: 3/4 of the width, 1/5 of the height.
                int cx = w * 3 / 4, cy = h / 5;

                // What's on the backdrop: the background pen when it opens,
                // as a new screen is cleared, and then what the last effect
                // left, as a pixel there is its pen whatever color the pen has
                // now. Where a pixel is a color, not a pen, unknown at the
                // start of each effect.
                int gw = w / FX_BLOCK + 1, gh = h / FX_BLOCK + 1,
                    fresh = !my->FxOn;

                if(fresh)
                {
                    my->FxOn = calloc(gw * gh, sizeof(UWORD));
                }

                UWORD *on = my->FxOn;

                for(int i = 0; on && !pal && i < gw * gh; i++)
                {
                    on[i] = FX_NONE;
                }

                // Colors of the bands, the pens' colors for LoadRGB32() (a
                // count and first pen, then RGB, for each; 0 at the end), two
                // rows of runs of the radial effect (each x0, x1, pen index,
                // top: a row has gw at most) and its table from distance to
                // band.
                ULONG *cv = on ? malloc((s * 3 + FX_COLORS * 4 + 1) *
                                        sizeof(ULONG) + 8 * gw *
                                        sizeof(UWORD) + FX_LUT + 4) : NULL;

                // Release pen and bail on OOM.
                if(!cv)
                {
                    my->FxPens = 0;
                    ReleasePen(cm, pn);
                    return G_ERR;
                }

                ULONG *tb = cv + s * 3;
                UWORD *rn = (UWORD *) (tb + FX_COLORS * 4 + 1);
                UBYTE *lut = (UBYTE *) (rn + 8 * gw);

                // Compute gradient, first to last color, in integers: on m68k
                // floats are computed by mathieeesingbas.library, and the
                // effect shouldn't depend on it.
                for(int n = 0; n < s; n++)
                {
                    cv[n * 3] = ((ULONG) (r1 + (r2 - r1) * n / (s - 1))) << 24;
                    cv[n * 3 + 1] = ((ULONG) (g1 + (g2 - g1) * n / (s - 1)))
                                    << 24;
                    cv[n * 3 + 2] = ((ULONG) (b1 + (b2 - b1) * n / (s - 1)))
                                    << 24;
                }

                // On a native screen, the pens as a run at a multiple of its
                // length, the lowest that's free, so that a fill writes only
                // the planes that change (see the write mask below), few from
                // the background pen too. Four pens or fewer in Gray code
                // order, each band one plane from the next; more in order,
                // as the coarse pass's four colors, every fourth pen, then
                // have fewer bits set, which saves more (harness, 640x512 at
                // 256 colors: 0.29 screens of plane writes, 0.33 in Gray code
                // order). The first pen goes back unless it's in the run.
                int r = cap < s ? cap : s;

                for(int b = r; !rtg && r > 1 && my->FxPens == 1 &&
                    b + r <= 1 << dep; b += r)
                {
                    // Not pens 17 to 19, the mouse pointer's colors on a
                    // native screen of 32 colors or more.
                    if(dep >= 5 && b < 20 && b + r > 17)
                    {
                        continue;
                    }

                    int i = 0;

                    while(i < r && (b + i == pn || (LONG) ObtainPen(cm, b + i,
                          0, 0, 0, PEN_EXCLUSIVE | PEN_NO_SETCOLOR) != -1))
                    {
                        i++;
                    }

                    // Not all free: give back what we got, try the next.
                    if(i < r)
                    {
                        while(i-- > 0)
                        {
                            if(b + i != pn)
                            {
                                ReleasePen(cm, b + i);
                            }
                        }

                        continue;
                    }

                    if(pn < b || pn >= b + r)
                    {
                        ReleasePen(cm, pn);
                    }

                    for(int k = 0; k < r; k++)
                    {
                        my->FxPen[k] = b + (r > 4 ? k : k ^ (k >> 1));
                    }

                    my->FxPens = r;
                }

                // Set backdrop pen.
                SetRPAttrs(my->Win->RPort, RPTAG_APen, my->FxPen[0], RPTAG_BPen,
                           my->FxPen[0], TAG_END);

                // Otherwise pens wherever they are free.
                while(my->FxPens < cap && my->FxPens < s &&
                      (my->FxPen[my->FxPens] = ObtainPen(cm, -1, 0, 0, 0,
                      PEN_EXCLUSIVE | PEN_NO_SETCOLOR)) != -1)
                {
                    my->FxPens++;
                }

                // Each pen the color of the middle of its bands, all of them
                // with one call: the display is updated once, not once a pen.
                ULONG *t = tb;

                for(int k = 0; k < my->FxPens; k++)
                {
                    int c = (2 * k + 1) * s / (2 * my->FxPens) * 3;
                    *t++ = 1UL << 16 | (ULONG) my->FxPen[k];
                    *t++ = cv[c];
                    *t++ = cv[c + 1];
                    *t++ = cv[c + 2];
                }

                *t = 0;
                LoadRGB32(&my->Scr->ViewPort, tb);

                // The radial effect's table. The first color (the script's
                // second) in the middle, the last at the power of two above
                // the squared distance of the lower left corner, as in 44.10.
                // The table turns a squared distance, shifted to fit, into a
                // band. No square roots, and no divisions: on a 68000 they're
                // library calls.
                int sh = 0, last = 0;

                if(msg->Effect & G_RADIAL)
                {
                    int rr = cx * cx + (h - cy) * (h - cy), bits = 0;

                    while(rr >> bits)
                    {
                        bits++;
                    }

                    sh = bits > 9 ? bits - 9 : 0;
                    last = (1 << bits) >> sh;

                    // lut[i] = i * s / last, the remainder carried on.
                    for(int i = 0, b = 0, n = 0; i < last; i++)
                    {
                        lut[i] = b;

                        for(n += s; n >= last; n -= last)
                        {
                            b++;
                        }
                    }

                    lut[last] = s - 1;
                }

                // Two passes: a coarse one that fills the screen at once, in
                // blocks of the largest power of two up to half the window's
                // longer side, then the last one, in blocks of FX_BLOCK pixels
                // on an RTG screen and FX_NATIVE on a native one. A pass's band
                // has the color of its first band, so many blocks have their
                // pen on the screen already: the last pass draws only what
                // changes.
                int fin = rtg ? FX_BLOCK : FX_NATIVE, top = fin;

                while(top * 4 <= (w > h ? w : h))
                {
                    top <<= 1;
                }

                // A backdrop that shows an earlier effect is filled already:
                // there, on a palette screen, only the last pass, as the grid
                // knows what's on it. Its blocks are whole, since every
                // pass's edges are on the last pass's blocks. With the same
                // shape and new colors the pens are where they were, and the
                // new colors are on the screen at once.
                for(int bk = pal && !fresh ? fin : top; bk >= fin;
                    bk = bk > fin ? fin : 0)
                {
                    // Colors: halved for each doubling of the block above
                    // the last pass's, at least four.
                    int sb = s;

                    for(int b = bk; b > fin && sb > 4; b >>= 1)
                    {
                        sb >>= 1;
                    }

                    if(msg->Effect & G_RADIAL)
                    {
                        // The pen of each band in this pass: the pass's
                        // band's first, looked up per block, not computed.
                        UBYTE kt[FX_COLORS];
                        int bb = 2 * bk * bk, npr = 0;

                        for(int b = 0; b < s; b++)
                        {
                            kt[b] = b * sb / s * s / sb * my->FxPens / s;
                        }

                        // A row's runs wait for the row below (pr, npr of
                        // them): one that goes on there with the same span
                        // and pen is one fill with it.
                        UWORD *pr = rn, *nr = rn + 4 * gw;

                        // Blocks of bk pixels: the squared distance of a
                        // block's center is the last one's plus a step. A run
                        // of blocks with one pen is one rectangle.
                        for(int y = 0; y < h; y += bk)
                        {
                            int dx = bk / 2 - cx, dy = y + bk / 2 - cy,
                                d = dx * dx + dy * dy,
                                st = 2 * bk * dx + bk * bk,
                                x0 = 0, cur = -1, nnr = 0, q = 0;

                            // The grid's row of the blocks' first squares.
                            const UWORD *row = on + y / FX_BLOCK * gw;

                            // One more step than there are blocks, to draw the
                            // last run.
                            for(int x = 0; x < w + bk; x += bk)
                            {
                                int i = d >> sh, k = -1;

                                d += st;
                                st += bb;

                                // The pen of the block's band, or a gap if
                                // that's on the screen already. Not in the
                                // first pass: an earlier effect may have left
                                // a block's squares in different pens.
                                if(x < w)
                                {
                                    k = kt[lut[i < last ? i : last]];

                                    if(bk < top &&
                                       row[x / FX_BLOCK] == my->FxPen[k])
                                    {
                                        k = -2;
                                    }
                                }

                                // Same pen as the run so far?
                                if(k == cur)
                                {
                                    continue;
                                }

                                // The run ends: the row above's from here
                                // on if it's the same.
                                if(cur >= 0)
                                {
                                    UWORD *n = nr + 4 * nnr++;

                                    n[0] = (UWORD) x0;
                                    n[1] = (UWORD) (x < w ? x - 1 : w - 1);
                                    n[2] = (UWORD) cur;
                                    n[3] = (UWORD) y;

                                    while(q < npr && pr[4 * q] < x0)
                                    {
                                        q++;
                                    }

                                    if(q < npr && pr[4 * q] == n[0] &&
                                       pr[4 * q + 1] == n[1] &&
                                       pr[4 * q + 2] == n[2])
                                    {
                                        n[3] = pr[4 * q + 3];
                                        pr[4 * q + 2] = FX_NONE;
                                    }
                                }

                                cur = k;
                                x0 = x;
                            }

                            // Draw the row above's runs that end there.
                            for(const UWORD *p = pr; p < pr + 4 * npr; p += 4)
                            {
                                if(p[2] != FX_NONE)
                                {
                                    h_fx_fill(my->Win->RPort, rtg, on, gw,
                                              p[0], p[3], p[1], y - 1,
                                              my->FxPen[p[2]]);
                                }
                            }

                            UWORD *sw = pr;
                            pr = nr;
                            nr = sw;
                            npr = nnr;
                        }

                        // And the last row's.
                        for(const UWORD *p = pr; p < pr + 4 * npr; p += 4)
                        {
                            h_fx_fill(my->Win->RPort, rtg, on, gw, p[0], p[3],
                                      p[1], h - 1, my->FxPen[p[2]]);
                        }
                    }
                    else
                    {
                        // Bands from the top down, first color to last, their
                        // edges on whole blocks; the last reaches the bottom.
                        // Rows in the band's pen already are left alone.
                        for(int j = 0, y = 0; j < sb; j++)
                        {
                            int e = j == sb - 1 ? h :
                                    (j + 1) * h / sb / bk * bk,
                                k = j * s / sb * my->FxPens / s, y0 = -1;

                            for(;; y += FX_BLOCK)
                            {
                                // Rows in the pen already, all the way across:
                                // not in the first pass, nor when an earlier
                                // radial effect is on the screen.
                                const UWORD *row = on + y / FX_BLOCK * gw;
                                int u = 0;

                                while(bk < top && y < e && u <= (w - 1) /
                                      FX_BLOCK && row[u] == my->FxPen[k])
                                {
                                    u++;
                                }

                                // Rows to draw: start a run or go on with it.
                                if(y < e && u <= (w - 1) / FX_BLOCK)
                                {
                                    y0 = y0 < 0 ? y : y0;
                                    continue;
                                }

                                // Draw the run so far.
                                if(y0 >= 0)
                                {
                                    h_fx_fill(my->Win->RPort, rtg, on, gw, 0,
                                              y0, w - 1, (y < e ? y : e) - 1,
                                              my->FxPen[k]);

                                    y0 = -1;
                                }

                                // End of the band?
                                if(y >= e)
                                {
                                    break;
                                }
                            }

                            // The next band starts at this one's end.
                            y = e;
                        }
                    }
                }

                // All planes again for whatever draws next.
                SetWriteMask(my->Win->RPort, 0xff);

                // Free color vector.
                free(cv);
            }

            // We're done with the pens, unless the screen has a palette.
            while(!pal && my->FxPens > 0)
            {
                ReleasePen(cm, my->FxPen[--my->FxPens]);
            }

            // True even if Window is too small.
            return G_TRUE;
        }
    }

    // Unknown error.
    GERR(tr(S_UNER));
    return G_ERR;
}

//------------------------------------------------------------------------------
// IGBackdrop - Show a picture on the backdrop window, over what (effect) drew
//              there, remapped to the screen by datatypes: pens on a palette
//              screen, colors on a graphics card's. In the middle at its own
//              size (G_BD_CENTER), repeated from the upper left corner
//              (G_BD_TILE), or scaled by the datatype, keeping its aspect, to
//              fit the window (G_BD_FIT) or to cover it (G_BD_FILL), in the
//              middle. A picture larger than the window shows its middle; one
//              the datatype can't scale (picture.datatype before V45) is
//              shown at its own size. A picture with an alpha channel is
//              mixed with what's under it on a true color screen, on
//              MorphOS, AROS and AmigaOS 4 (h_bd_alpha, LG_BD_ALPHA), scaled
//              here; elsewhere it's as the datatype draws it, as a mask or
//              a transparent color is everywhere. A picture replaces the last
//              one: where it doesn't cover the window, or shows what's under
//              it, the last (effect)'s gradient is drawn again, or without one
//              the window is cleared. The picture's object, and with it its
//              pens, is kept until the next one is shown or the end: a
//              picture that fails leaves the last one as it is.
// Input:       Picture - The file.
//              Mode - G_BD_*.
// Return:      G_TRUE / G_FALSE.
//------------------------------------------------------------------------------
MUIDSP IGBackdrop(Class *cls, Object *obj, const struct MUIP_IG_Backdrop *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // Only on a screen of our own.
    if(!my->Scr || !my->Win || !msg->Picture)
    {
        return G_FALSE;
    }

    struct TagItem dtt[] =
    {
        { DTA_SourceType, DTST_FILE },
        { DTA_GroupID, GID_PICTURE },
        { PDTA_Remap, TRUE },
        { PDTA_Screen, (IPTR) my->Scr },
        { PDTA_DestMode, PMODE_V43 },
        { OBP_Precision, PRECISION_IMAGE },
        { TAG_DONE, 0 }
    };

    Object *dto = NewDTObjectA((APTR) msg->Picture, dtt);

    if(!dto)
    {
        return G_FALSE;
    }

    // The picture's size.
    struct BitMapHeader *bmh = NULL;
    struct TagItem htt[] =
    {
        { PDTA_BitMapHeader, (IPTR) &bmh },
        { TAG_DONE, 0 }
    };

    GetDTAttrsA(dto, htt);

    if(!bmh || !bmh->bmh_Width || !bmh->bmh_Height)
    {
        DisposeDTObject(dto);
        return G_FALSE;
    }

    LONG w = my->Win->Width, h = my->Win->Height, pw = bmh->bmh_Width,
         ph = bmh->bmh_Height;
    struct RastPort *rp = my->Win->RPort;
    bool tile = msg->Mode == G_BD_TILE;
    UBYTE *row = NULL;

#ifdef LG_BD_ALPHA
    // A picture with an alpha channel is mixed with what's under it on a true
    // color screen (h_bd_alpha, LG_BD_ALPHA), with
    // cybergraphics.library, and a row of it and a row of the window for
    // that. Elsewhere it's drawn as the others, opaque.
    ULONG alp = bmh->bmh_Masking == mskHasAlpha ? TRUE : FALSE;
# ifdef PDTA_AlphaChannel
    struct TagItem att[] =
    {
        { PDTA_AlphaChannel, (IPTR) &alp },
        { TAG_DONE, 0 }
    };

    if(!alp)
    {
        GetDTAttrsA(dto, att);
    }
# endif

    // Opened to know it's there, and again when it's drawn: drawing the
    // gradient again below opens and closes it on its own.
    bool rgb = alp && GetBitMapAttr(rp->BitMap, BMA_DEPTH) >= 24 &&
               !(GetBitMapAttr(rp->BitMap, BMA_FLAGS) & BMF_STANDARD) &&
               h_rgb_open() == 1 &&
               GetCyberMapAttr(rp->BitMap, CYBRMATTR_BPPIX) >= 3;

    h_rgb_close();
    row = rgb ? malloc(((size_t) pw + (size_t) w) * 4) : NULL;
#endif /* LG_BD_ALPHA */

    // Remapped to the screen, then the result. To be mixed, it's laid out
    // first too, as the others, before its pixels are read, and mixed only if
    // its datatype hands the alpha over (h_bd_has_alpha): else it's drawn as
    // the others, opaque, laid out again after scaling.
    struct BitMap *bm = NULL;
    struct gpLayout lay = { DTM_PROCLAYOUT, NULL, TRUE };
    struct TagItem gtt[] =
    {
        { PDTA_DestBitMap, (IPTR) &bm },
        { TAG_DONE, 0 }
    };

#ifdef LG_BD_ALPHA
    if(row)
    {
        DoDTMethodA(dto, NULL, NULL, (Msg) &lay);

        if(!h_bd_has_alpha(dto, row, pw, ph))
        {
            free(row);
            row = NULL;
        }
    }
#endif /* LG_BD_ALPHA */

    // Scaled to the window's width or height: the one that keeps the aspect
    // and fits in the window (fit) or covers it (fill). By the datatype, or
    // when mixed by h_bd_alpha.
    if(msg->Mode == G_BD_FIT || msg->Mode == G_BD_FILL)
    {
        ULONG uw = (ULONG) w, uh = (ULONG) h, upw = (ULONG) pw,
              uph = (ULONG) ph;
        bool wide = upw * uh > uph * uw,
             byw = (msg->Mode == G_BD_FIT) == wide;
        struct pdtScale scl =
        {
            PDTM_SCALE, byw ? uw : upw * uh / uph, byw ? uph * uw / upw : uh, 0
        };

        if(scl.ps_NewWidth && scl.ps_NewHeight &&
           (row || DoMethodA(dto, (Msg) &scl)))
        {
            pw = (LONG) scl.ps_NewWidth;
            ph = (LONG) scl.ps_NewHeight;
        }
    }

    if(!row)
    {
        DoDTMethodA(dto, NULL, NULL, (Msg) &lay);
    }

    GetDTAttrsA(dto, gtt);

    if(!bm)
    {
        free(row);
        DisposeDTObject(dto);
        return G_FALSE;
    }

    // Not past the bitmap, unless it's mixed.
    if(!row)
    {
        LONG bw = (LONG) GetBitMapAttr(bm, BMA_WIDTH),
             bh = (LONG) GetBitMapAttr(bm, BMA_HEIGHT);
        pw = pw < bw ? pw : bw;
        ph = ph < bh ? ph : bh;
    }

    // What's drawn of it: all of the window when tiled, else what fits, in
    // the middle of both.
    LONG dw = tile || pw > w ? w : pw, dh = tile || ph > h ? h : ph;

    // The last picture's pens are free for the gradient: this one has its own.
    if(my->Back)
    {
        DisposeDTObject(my->Back);
        my->Back = NULL;
    }

    // What this one doesn't cover of the last one, and what shows through
    // it: the gradient again, all of it, as the pens under the last picture
    // aren't known (see below), or the window's background.
    if(my->BackOn && (dw < w || dh < h || row))
    {
        if(my->FxSet)
        {
            struct MUIP_IG_Effect fx =
            {
                MUIM_IG_Effect, my->FxEff, my->FxCl1, my->FxCl2
            };

            my->FxAgain = true;
            IGEffect(cls, obj, &fx);
            my->FxAgain = false;
        }
        else
        {
            EraseRect(rp, 0, 0, w - 1, h - 1);
        }
    }

#ifdef LG_BD_ALPHA
    if(row)
    {
        // Mixed, from the upper left corner when tiled, else in the middle.
        LONG sw = (LONG) bmh->bmh_Width;
        struct bd_mix mix =
        {
            dto, sw, (LONG) bmh->bmh_Height, pw, ph,
            tile ? 0 : (pw - dw) / 2, tile ? 0 : (ph - dh) / 2,
            tile ? 0 : (w - dw) / 2, tile ? 0 : (h - dh) / 2, dw, dh, tile,
            row, row + (size_t) sw * 4
        };

        if(h_rgb_open() == 1)
        {
            h_bd_alpha(rp, &mix);
        }

        h_rgb_close();
        free(row);
    }
    else
#endif /* LG_BD_ALPHA */
    if(tile)
    {
        // Whole pictures from the upper left corner, cut at the edges.
        for(LONG y = 0; pw > 0 && ph > 0 && y < h; y += ph)
        {
            for(LONG x = 0; x < w; x += pw)
            {
                BltBitMapRastPort(bm, 0, 0, rp, x, y, pw < w - x ? pw : w - x,
                                  ph < h - y ? ph : h - y, 0xc0);
            }
        }
    }
    else
    {
        BltBitMapRastPort(bm, (pw - dw) / 2, (ph - dh) / 2, rp, (w - dw) / 2,
                          (h - dh) / 2, dw, dh, 0xc0);
    }

    // The pens under the picture aren't those (effect) left: the next effect
    // draws all of it, every plane.
    size_t n = (size_t) (w / FX_BLOCK + 1) * (size_t) (h / FX_BLOCK + 1);

    if(!my->FxOn)
    {
        my->FxOn = calloc(n, sizeof(UWORD));
    }

    for(size_t i = 0; my->FxOn && i < n; i++)
    {
        my->FxOn[i] = FX_NONE;
    }

    my->Back = dto;
    my->BackOn = true;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        h_media_find
// Description: Find an open (showmedia) by its ID.
// Input:       struct IGData *my:  Instance data.
//              IPTR mid:           Media ID.
// Return:      struct IGMedia *:   The media, NULL if there's none.
//------------------------------------------------------------------------------
static struct IGMedia *h_media_find(struct IGData *my, IPTR mid)
{
    struct IGMedia *med = my->Media;

    while(med && med->ID != mid)
    {
        med = med->Next;
    }

    return med;
}

//------------------------------------------------------------------------------
// Name:        h_media_geometry
// Description: Window size and position of a (showmedia), as CBM Installer
//              44.10 computes them. small, medium and large are a third, a
//              half and all of the screen, less small margins; the first word
//              of a size gives the width and the second the height. Without a
//              size, the media's own size and the window border, or 320 x 256.
//              The position words place the window at an edge, with a margin
//              of 1/160 of the screen width or 1/128 of its height (below the
//              title bar), or in the middle.
// Input:       struct Screen *scr: The screen.
//              IPTR act:           G_* flags of the (showmedia).
//              LONG *xp, *yp:      Out: the left and top edge.
//              LONG *xs, *ys:      In: the media's own size, 0 if unknown.
//                                  Out: the window size.
// Return:      -
//------------------------------------------------------------------------------
static void h_media_geometry(struct Screen *scr, IPTR act, LONG *xp, LONG *yp,
                             LONG *xs, LONG *ys)
{
    // Below the screen's title bar, if it shows one. 44.10's screen shows
    // it, InstallerLG's (effect) screen doesn't (the user, 2026-12-22: "i
    // dont want a titlebar"): there the windows go to the top.
    LONG sw = scr->Width, sh = scr->Height,
         bar = (scr->Flags & SHOWTITLE) ? scr->BarHeight : 0;

    // Width: 0 none, 1 small, 2 medium, 3 large. The height is the same
    // unless the size has a second word, G_LESS or G_MORE (h_size() in
    // media.c): small_medium, medium_small, large_small and small_large,
    // medium_large, large_medium.
    int wcl = (act & G_SMALL) ? 1 : (act & G_MEDIUM) ? 2 :
              (act & G_LARGE) ? 3 : 0, hcl = wcl;

    if(act & G_LESS)
    {
        hcl = wcl == 1 ? 2 : 1;
    }
    else if(act & G_MORE)
    {
        hcl = wcl == 3 ? 2 : 3;
    }

    // The border, title bar and size gadget of a window with a border.
    LONG bdw = 0, bdh = 0;

    if(act & G_BORDER)
    {
        bdw = scr->WBorLeft + scr->WBorRight + 4;
        bdh = scr->WBorTop + (scr->Font ? scr->Font->ta_YSize : 8) + 1 +
              scr->WBorBottom + 2;
    }

    LONG wid = wcl == 1 ? (sw - sw * 3 / 80) / 3 :
               wcl == 2 ? (sw - sw * 2 / 80) / 2 :
               wcl == 3 ? sw - sw / 80 : *xs ? *xs + bdw : 320,
         hgt = hcl == 1 ? ((sh - bar) - sh * 3 / 64) / 3 :
               hcl == 2 ? ((sh - bar) - sh * 2 / 64) / 2 :
               hcl == 3 ? (sh - bar) - sh / 64 : *ys ? *ys + bdh : 256;

    // Never larger than the screen.
    *xs = wid > sw ? sw : wid;
    *ys = hgt > sh ? sh : hgt;

    *xp = (act & G_LEFT) ? sw / 160 :
          (act & G_RIGHT) ? sw - sw / 160 - *xs : (sw - *xs) / 2;

    *yp = (act & G_UPPER) ? bar + sh / 128 :
          (act & G_LOWER) ? sh - sh / 128 - *ys : (sh - *ys) / 2;
}

//------------------------------------------------------------------------------
// Name:        h_window_place
// Description: Move an open window to a (showmedia) or (effect) position as
//              44.10 places it, keeping its size (h_media_geometry): at an
//              edge with 44.10's margins, or in the middle. 44.10 places the
//              installer window of an (effect) the same way (0x198c2). MUI's
//              own values for the right and bottom edges don't work on MUI
//              3.8 nor on AROS, and the size of a picture's window is known
//              only once it is open.
// Input:       Object *win:    The MUI window.
//              IPTR act:       G_* flags; only the position counts.
// Return:      -
//------------------------------------------------------------------------------
static void h_window_place(Object *win, IPTR act)
{
    struct Window *iwn = NULL;
    get(win, MUIA_Window_Window, &iwn);

    if(!iwn || !iwn->WScreen || !(act & G_POSITION))
    {
        // Not open, or nothing to move.
        return;
    }

    LONG lft, top, wid = iwn->Width, hgt = iwn->Height;
    h_media_geometry(iwn->WScreen, act & G_POSITION, &lft, &top, &wid, &hgt);

    // A window as wide or high as the screen at the right or bottom edge gets
    // a negative margin there: keep it on the screen.
    lft = lft < 0 ? 0 : lft;
    top = top < 0 ? 0 : top;

    // Only if it moves: pages ask for this again and again.
    if(lft != iwn->LeftEdge || top != iwn->TopEdge)
    {
        ChangeWindowBox(iwn, lft, top, iwn->Width, iwn->Height);
    }
}

//------------------------------------------------------------------------------
// Name:        h_window_onscreen
// Description: Move a window that has grown past the right or bottom edge of
//              its screen back onto it, as little as it takes: MUI grows a
//              window from its top left edge, and on MorphOS it lets it go past
//              the edge, the buttons below it out of reach (#409: AmigaGPT's
//              (askdir) on a 1280 x 800 screen). A window larger than the
//              screen goes to its top or left edge.
// Input:       struct Window *iwn: The window.
// Return:      -
//------------------------------------------------------------------------------
static void h_window_onscreen(struct Window *iwn)
{
    const struct Screen *scr = iwn->WScreen;

    if(!scr)
    {
        return;
    }

    LONG lft = iwn->LeftEdge, top = iwn->TopEdge;

    if(lft + iwn->Width > scr->Width)
    {
        lft = scr->Width - iwn->Width;
        lft = lft < 0 ? 0 : lft;
    }

    if(top + iwn->Height > scr->Height)
    {
        top = scr->Height - iwn->Height;
        top = top < 0 ? 0 : top;
    }

    // Only if it moves.
    if(lft != iwn->LeftEdge || top != iwn->TopEdge)
    {
        ChangeWindowBox(iwn, lft, top, iwn->Width, iwn->Height);
    }
}

//------------------------------------------------------------------------------
// Name:        h_window_keep
// Description: Keep the installer window where (effect) put it, with its
//              margins, when a page makes it larger: MUI grows it from its top
//              left edge, which took the lower edge to the bottom of the
//              screen (#227's screens). Without an (effect) that placed it,
//              keep it on the screen (h_window_onscreen). Only once the window
//              has its new size (IGLaidOut): Intuition resizes it later, and
//              placing it before then would use the old size and, as
//              ChangeWindowBox() sets the size too, could undo the resize. Only
//              when the size has changed: a window the user has moved stays
//              there.
// Input:       struct IGData *my:  The installer's instance data.
// Return:      -
//------------------------------------------------------------------------------
static void h_window_keep(struct IGData *my)
{
    struct Window *iwn = NULL;

    if(!Win || !get(Win, MUIA_Window_Window, &iwn) || !iwn)
    {
        return;
    }

    // Only when the size has changed since the last placing, so that a
    // window the user has moved stays where it was put.
    if((iwn->Width != my->PlaceW || iwn->Height != my->PlaceH) && IGLaidOut())
    {
        my->PlaceW = iwn->Width;
        my->PlaceH = iwn->Height;

        if(!my->Place)
        {
            // Not placed by (effect): on the screen, wherever it is.
            h_window_onscreen(iwn);
            return;
        }

        h_window_place(Win, my->Place);
    }
}

//------------------------------------------------------------------------------
// Name:        h_main_geometry
// Description: The size and place of the installer window, as the CBM
//              installer 44.10 makes them (0x19700, 0x14f16, 0xb2a0). The
//              width is the average width of the font (of "MEi", 8 to 100)
//              times 56, or 62 for a proportional font; the height is 16
//              times the height of the font plus one (8 to 100), plus the
//              height of the screen's font and 7 for the title bar. The font
//              is the screen's if the window fits on the screen, else the
//              system's default font, else topaz 8 (8 x 8). The window is
//              centered. 44.10 centers it in the visible part of the screen,
//              which is all of it unless the screen is larger than the
//              display. MUI makes the window larger if its contents need it.
// Input:       struct Screen *scr: The screen.
//              LONG *xp, *yp:      Left and top edge.
//              LONG *xs, *ys:      Width and height.
// Return:      -
//------------------------------------------------------------------------------
static void h_main_geometry(struct Screen *scr, LONG *xp, LONG *yp, LONG *xs,
                            LONG *ys)
{
    LONG sw = scr->Width, sh = scr->Height,
         bar = scr->RastPort.Font ? scr->RastPort.Font->tf_YSize : 8;
    struct TextFont *fnt[] = { scr->RastPort.Font,
        ((struct GfxBase *) GfxBase)->DefaultFont, NULL };

    for(int i = 0; i < 3; i++)
    {
        // topaz 8 if there's nothing else.
        LONG cw = 8, ch = 8;
        bool prp = false;

        if(fnt[i])
        {
            struct RastPort rp;
            InitRastPort(&rp);
            SetFont(&rp, fnt[i]);
            cw = TextLength(&rp, (STRPTR) "MEi", 3) / 3;
            ch = fnt[i]->tf_YSize;
            prp = (fnt[i]->tf_Flags & FPF_PROPORTIONAL) ? true : false;
        }
        else if(i < 2)
        {
            // No such font, try the next one.
            continue;
        }

        cw = cw < 8 ? 8 : cw > 100 ? 100 : cw;
        ch = ch < 8 ? 8 : ch > 100 ? 100 : ch;
        *xs = cw * (prp ? 62 : 56);
        *ys = (ch + 1) * 16 + bar + 7;

        // Done if it fits.
        if(*xs <= sw && *ys <= sh)
        {
            break;
        }
    }

    *xp = *xs < sw ? (sw - *xs) / 2 : 0;
    *yp = *ys < sh ? (sh - *ys) / 2 : 0;
}

//------------------------------------------------------------------------------
// Name:        h_media_unscroll
// Description: Free the scrollers of a media window (h_media_scrollers),
//              after the window has closed, or when it didn't open.
// Input:       struct IGMedia *med:  The media.
//              struct Screen *scr:   The installer's screen.
// Return:      -
//------------------------------------------------------------------------------
static void h_media_unscroll(struct IGMedia *med, struct Screen *scr)
{
    // The gadgets first: they point at the model and the images.
    for(size_t i = 0; i < sizeof(med->Gad) / sizeof(med->Gad[0]); i++)
    {
        if(med->Gad[i])
        {
            DisposeObject(med->Gad[i]);
            med->Gad[i] = NULL;
        }
    }

    // The model takes its members (icclass) with it.
    if(med->Scroll)
    {
        DisposeObject(med->Scroll);
        med->Scroll = NULL;
    }

    for(size_t i = 0; i < sizeof(med->Img) / sizeof(med->Img[0]); i++)
    {
        if(med->Img[i])
        {
            DisposeObject(med->Img[i]);
            med->Img[i] = NULL;
        }
    }

    if(med->Dri)
    {
        FreeScreenDrawInfo(scr, med->Dri);
        med->Dri = NULL;
    }
}

//------------------------------------------------------------------------------
// Name:        h_media_scrollers
// Description: Make the scrollers of a media window with a border, as CBM
//              Installer 44.10 does: in the right border an up and a down
//              arrow above the size gadget, in the bottom border a left and a
//              right arrow beside it, and a prop between the arrows of each,
//              all placed relative to the window's size. IGScroll, their
//              model, passes what they do on to the datatype object and what
//              the object shows on to the props. Kept in the media; freed by
//              h_media_unscroll, also when this fails.
// Input:       struct IGMedia *med:  The media, with its object.
//              struct Screen *scr:   The installer's screen.
// Return:      struct Gadget *:      The first of the window's gadgets, NULL
//                                    on failure.
//------------------------------------------------------------------------------
static struct Gadget *h_media_scrollers(struct IGMedia *med,
                                        struct Screen *scr)
{
    // What the arrows send the model, and how the props' and the model's
    // attributes map onto each other (44.10's tables).
    static struct TagItem arm[4][2] =
    {
        { { GA_ID, IGA_Scroll_Left }, { TAG_DONE, 0 } },
        { { GA_ID, IGA_Scroll_Up }, { TAG_DONE, 0 } },
        { { GA_ID, IGA_Scroll_Right }, { TAG_DONE, 0 } },
        { { GA_ID, IGA_Scroll_Down }, { TAG_DONE, 0 } }
    };
    static struct TagItem prm[2][4] =
    {
        {
            { PGA_Top, DTA_TopHoriz }, { PGA_Visible, DTA_VisibleHoriz },
            { PGA_Total, DTA_TotalHoriz }, { TAG_DONE, 0 }
        },
        {
            { PGA_Top, DTA_TopVert }, { PGA_Visible, DTA_VisibleVert },
            { PGA_Total, DTA_TotalVert }, { TAG_DONE, 0 }
        }
    };
    static struct TagItem icm[2][4] =
    {
        {
            { DTA_TopHoriz, PGA_Top }, { DTA_VisibleHoriz, PGA_Visible },
            { DTA_TotalHoriz, PGA_Total }, { TAG_DONE, 0 }
        },
        {
            { DTA_TopVert, PGA_Top }, { DTA_VisibleVert, PGA_Visible },
            { DTA_TotalVert, PGA_Total }, { TAG_DONE, 0 }
        }
    };

    // What both props have, as in 44.10.
    static struct TagItem pcm[] =
    {
        { GA_RelVerify, TRUE },
        { GA_Immediate, TRUE },
        { GA_FollowMouse, TRUE },
        { PGA_Total, 1 },
        { PGA_Visible, 1 },
        { PGA_Top, 0 },
        { PGA_NewLook, TRUE },
        { TAG_DONE, 0 }
    };

    med->Dri = GetScreenDrawInfo(scr);
    med->Scroll = NewObjectA(IGScrollClass, NULL, NULL);

    if(!med->Dri || !med->Scroll)
    {
        return NULL;
    }

    // The images are those of the window's own gadgets: hires or not.
    IPTR siz = (scr->Flags & SCREENHIRES) ? SYSISIZE_MEDRES : SYSISIZE_LOWRES;
    struct TagItem sit[] =
    {
        { SYSIA_DrawInfo, (IPTR) med->Dri },
        { SYSIA_Size, siz },
        { SYSIA_Which, SIZEIMAGE },
        { TAG_DONE, 0 }
    };

    // The size gadget's size, 16 x 10 if there's no image.
    LONG sw = 16, sh = 10;
    struct Image *szi = (struct Image *) NewObjectA(NULL, (STRPTR) SYSICLASS,
                                                    sit);

    if(szi)
    {
        sw = szi->Width;
        sh = szi->Height;
        DisposeObject((Object *) szi);
    }

    // The arrows: left, up, right, down.
    static const IPTR arw[] = { LEFTIMAGE, UPIMAGE, RIGHTIMAGE, DOWNIMAGE };
    LONG iw[4], ih[4];

    for(size_t i = 0; i < 4; i++)
    {
        sit[2].ti_Data = arw[i];
        med->Img[i] = NewObjectA(NULL, (STRPTR) SYSICLASS, sit);

        if(!med->Img[i])
        {
            return NULL;
        }

        iw[i] = ((struct Image *) med->Img[i])->Width;
        ih[i] = ((struct Image *) med->Img[i])->Height;
    }

    // From the right and the bottom: left and right next to the size gadget
    // at the bottom, up and down above it at the right.
    LONG rgt[4], btm[4];
    rgt[2] = 1 - iw[2] - sw;
    rgt[0] = rgt[2] - iw[0];
    rgt[1] = rgt[3] = 1 - sw;
    btm[0] = btm[2] = 1 - sh;
    btm[3] = 1 - ih[3] - sh;
    btm[1] = btm[3] - ih[1];

    Object *prv = NULL;

    for(size_t i = 0; i < 4; i++)
    {
        struct TagItem bgt[] =
        {
            { GA_RelRight, (IPTR) rgt[i] },
            { GA_RelBottom, (IPTR) btm[i] },
            { GA_Image, (IPTR) med->Img[i] },
            { GA_ID, (IPTR) (100 + i) },
            { GA_Immediate, TRUE },
            { GA_RelVerify, TRUE },
            { prv ? GA_Previous : TAG_IGNORE, (IPTR) prv },
            { ICA_TARGET, (IPTR) med->Scroll },
            { ICA_MAP, (IPTR) arm[i] },
            { TAG_DONE, 0 }
        };

        prv = med->Gad[i] = NewObjectA(NULL, (STRPTR) BUTTONGCLASS, bgt);

        if(!prv)
        {
            return NULL;
        }
    }

    // The props, between the arrows: one in the bottom border, one in the
    // right, below the title bar. A frame of their own on a screen with one
    // bitplane only.
    LONG tbr = scr->WBorTop + scr->Font->ta_YSize + 1,
         gap = (siz == SYSISIZE_LOWRES) ? 1 : 2;
    IPTR brl = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH) != 1;

    struct TagItem hpt[] =
    {
        { GA_Left, 3 },
        { GA_RelBottom, (IPTR) (3 - sh) },
        { GA_RelWidth, (IPTR) (rgt[0] - 6) },
        { GA_Height, (IPTR) (sh - 4) },
        { GA_Previous, (IPTR) prv },
        { GA_BottomBorder, TRUE },
        { GA_ID, 110 },
        { PGA_Freedom, FREEHORIZ },
        { ICA_TARGET, (IPTR) med->Scroll },
        { ICA_MAP, (IPTR) prm[0] },
        { PGA_Borderless, brl },
        { TAG_MORE, (IPTR) pcm }
    };

    prv = med->Gad[4] = NewObjectA(NULL, (STRPTR) PROPGCLASS, hpt);

    if(!prv)
    {
        return NULL;
    }

    struct TagItem vpt[] =
    {
        { GA_RelRight, (IPTR) (gap - sw + 3) },
        { GA_Top, (IPTR) (tbr + 1) },
        { GA_Width, (IPTR) (sw - 2 * gap - 4) },
        { GA_RelHeight, (IPTR) (btm[1] - tbr - 3) },
        { GA_Previous, (IPTR) prv },
        { GA_RightBorder, TRUE },
        { GA_ID, 111 },
        { PGA_Freedom, FREEVERT },
        { ICA_TARGET, (IPTR) med->Scroll },
        { ICA_MAP, (IPTR) prm[1] },
        { PGA_Borderless, brl },
        { TAG_MORE, (IPTR) pcm }
    };

    med->Gad[5] = NewObjectA(NULL, (STRPTR) PROPGCLASS, vpt);

    if(!med->Gad[5])
    {
        return NULL;
    }

    // The model's members: to each prop, then to the object, which takes
    // the attributes as they are.
    for(size_t i = 0; i < 3; i++)
    {
        struct TagItem ict[] =
        {
            { ICA_TARGET, (IPTR) (i < 2 ? med->Gad[4 + i] : med->DTO) },
            { i < 2 ? ICA_MAP : TAG_IGNORE, (IPTR) (i < 2 ? icm[i] : NULL) },
            { TAG_DONE, 0 }
        };

        Object *ico = NewObjectA(NULL, (STRPTR) ICCLASS, ict);

        if(!ico)
        {
            return NULL;
        }

        DoMethod(med->Scroll, OM_ADDMEMBER, ico);
    }

    return (struct Gadget *) med->Gad[0];
}

//------------------------------------------------------------------------------
// Name:        h_media_open
// Description: Create the datatype object of a (showmedia) that isn't a
//              picture and, unless it's a sound or music, put it in a window
//              of its own on the installer's screen, as CBM Installer 44.10
//              does: not activated, no close gadget; with a border it can be
//              moved, sized and put behind, without one it's a backdrop. The
//              media windows share a message port, served by an input handler
//              (MUIM_IG_MediaInput).
// Input:       Object *obj:        The installer window.
//              struct IGData *my:  Its instance data.
//              struct IGMedia *med:The new media.
//              STRPTR nam:         File name.
//              ULONG gid:          Datatype group ID.
//              IPTR act:           G_* flags of the (showmedia).
// Return:      BOOL:               TRUE on success, FALSE otherwise.
//------------------------------------------------------------------------------
static BOOL h_media_open(Object *obj, struct IGData *my, struct IGMedia *med,
                         STRPTR nam, ULONG gid, IPTR act)
{
    struct Screen *scr = NULL;
    get(obj, MUIA_Window_Screen, &scr);

    if(!scr)
    {
        return FALSE;
    }

    // The four flags are always given, as 44.10 does. ICTARGET_IDCMP: the
    // object's notifications (DTA_Sync, DTA_Busy) come as IDCMPUPDATE.
    struct TagItem dtt[] =
    {
        { DTA_SourceType, DTST_FILE },
        { DTA_TextAttr, (IPTR) scr->Font },
        { GA_Immediate, TRUE },
        { GA_RelVerify, TRUE },
        { ICA_TARGET, (IPTR) ICTARGET_IDCMP },
        { TDTA_WordWrap, (act & G_WORDWRAP) ? TRUE : FALSE },
        { DTA_ControlPanel, (act & G_PANEL) ? TRUE : FALSE },
        { DTA_Repeat, (act & G_REPEAT) ? TRUE : FALSE },
        { DTA_Immediate, (act & G_PLAY) ? TRUE : FALSE },
        { TAG_DONE, 0 }
    };

    med->DTO = NewDTObjectA((APTR) nam, dtt);

    if(!med->DTO)
    {
        return FALSE;
    }

    // Sound and music need no window.
    if(gid == GID_SOUND || gid == GID_MUSIC)
    {
        return TRUE;
    }

    // The port shared by the media windows, and its input handler.
    if(!my->MediaPort)
    {
        my->MediaPort = CreateMsgPort();

        if(!my->MediaPort)
        {
            DisposeDTObject(med->DTO);
            med->DTO = NULL;
            return FALSE;
        }

        my->MediaInput.ihn_Object = obj;
        my->MediaInput.ihn_Signals = 1UL << my->MediaPort->mp_SigBit;
        my->MediaInput.ihn_Flags = 0;
        my->MediaInput.ihn_Method = MUIM_IG_MediaInput;
        DoMethod(_app(obj), MUIM_Application_AddInputHandler, &my->MediaInput);
    }

    // The media's own size, used when the script gives none. As IPTR: a
    // datatype stores an attribute as one, 8 bytes on AROS x86_64, where
    // two ULONGs got 12 bytes written over 8.
    IPTR nmw = 0, nmh = 0;
    struct TagItem nmt[] =
    {
        { DTA_NominalHoriz, (IPTR) &nmw },
        { DTA_NominalVert, (IPTR) &nmh },
        { TAG_DONE, 0 }
    };

    GetDTAttrsA(med->DTO, nmt);

    LONG xps, yps, xsz = (LONG) nmw, ysz = (LONG) nmh;
    h_media_geometry(scr, act, &xps, &yps, &xsz, &ysz);

    // With a border, the window's title is the file's name, as in 44.10,
    // until the object names what it shows (DTA_Title, e.g. a guide's node).
    // Without one it has no title, so no title bar, as there (#159).
    strncpy(med->Title, (char *) FilePart(nam), sizeof(med->Title) - 1);

    // With a border, scrollers in it.
    IPTR brd = (act & G_BORDER) ? TRUE : FALSE;
    struct Gadget *gad = brd ? h_media_scrollers(med, scr) : NULL;

    if(brd && !gad)
    {
        h_media_unscroll(med, scr);
        DisposeDTObject(med->DTO);
        med->DTO = NULL;
        return FALSE;
    }

    // The least size is 44.10's.
    struct TagItem wnt[] =
    {
        { WA_Left, (IPTR) xps },
        { WA_Top, (IPTR) yps },
        { WA_Width, (IPTR) xsz },
        { WA_Height, (IPTR) ysz },
        { WA_CustomScreen, (IPTR) scr },
        { WA_AutoAdjust, TRUE },
        { WA_DepthGadget, brd },
        { WA_DragBar, brd },
        { WA_SizeGadget, brd },
        { WA_SizeBRight, brd },
        { WA_SizeBBottom, brd },
        { WA_Gadgets, (IPTR) gad },
        { WA_MinWidth, 80 },
        { WA_MinHeight, (IPTR) (scr->BarHeight + 38) },
        { WA_MaxWidth, (IPTR) ~0 },
        { WA_MaxHeight, (IPTR) ~0 },
        { WA_Activate, FALSE },
        { WA_NoCareRefresh, TRUE },
        { WA_SmartRefresh, TRUE },
        { WA_Borderless, !brd },
        { WA_Backdrop, !brd },
        { WA_RMBTrap, TRUE },
        { WA_Title, brd ? (IPTR) med->Title : (IPTR) NULL },
        { WA_IDCMP, 0 },
        { TAG_DONE, 0 }
    };

    med->Win = OpenWindowTagList(NULL, wnt);

    if(!med->Win)
    {
        h_media_unscroll(med, scr);
        DisposeDTObject(med->DTO);
        med->DTO = NULL;
        return FALSE;
    }

    // Share the port, then ask for the object's notifications (DTA_Sync,
    // DTA_Busy) and for keys, as 44.10 does.
    struct Window *win = med->Win;
    win->UserPort = my->MediaPort;
    ModifyIDCMP(win, IDCMP_IDCMPUPDATE | IDCMP_VANILLAKEY);

    // Fill the inside of the window as 44.10 does: relative to the window's
    // size, one pixel short, where it has a border on the right or at the
    // bottom; the window's own width or height where it has none (#159). The
    // object then tells the scrollers' model what it shows, and the model
    // passes its other notifications on to the port.
    LONG wid = win->BorderRight ?
               -(win->BorderLeft + win->BorderRight + 1) : win->Width,
         hgt = win->BorderBottom ?
               -(win->BorderTop + win->BorderBottom + 1) : win->Height;
    struct TagItem gat[] =
    {
        { GA_Left, (IPTR) win->BorderLeft },
        { GA_Top, (IPTR) win->BorderTop },
        { win->BorderRight ? GA_RelWidth : GA_Width, (IPTR) wid },
        { win->BorderBottom ? GA_RelHeight : GA_Height, (IPTR) hgt },
        { med->Scroll ? ICA_TARGET : TAG_IGNORE, (IPTR) med->Scroll },
        { TAG_DONE, 0 }
    };

    SetDTAttrsA(med->DTO, NULL, NULL, gat);
    AddDTObject(win, NULL, med->DTO, -1);
    RefreshDTObjectA(med->DTO, win, NULL, NULL);

    // The new window stays in front of the installer window, as in 44.10
    // (the user, 2026-12-19: "do like 44.10"); its depth gadget puts it
    // behind.
    return TRUE;
}

//------------------------------------------------------------------------------
// Name:        h_media_close
// Description: Close a (showmedia): its window, if any, and its object.
// Input:       Object *obj:        The installer window.
//              struct IGData *my:  Its instance data.
//              struct IGMedia *med:The media, no longer in the list.
// Return:      -
//------------------------------------------------------------------------------
static void h_media_close(Object *obj, struct IGData *my, struct IGMedia *med)
{
    // A picture, in an MUI window.
    if(med->Pic)
    {
        set(med->Pic, MUIA_Window_Open, FALSE);
        DoMethod(_app(obj), OM_REMMEMBER, med->Pic);
        MUI_DisposeObject(med->Pic);
    }

    // Anything else, maybe in a window that shares the media port.
    if(med->Win)
    {
        RemoveDTObject(med->Win, med->DTO);

        // Reply what is left for this window in the port, then close it.
        Forbid();

        struct Node *nod = my->MediaPort->mp_MsgList.lh_Head;

        while(nod->ln_Succ)
        {
            struct Node *nxt = nod->ln_Succ;

            if(((struct IntuiMessage *) nod)->IDCMPWindow == med->Win)
            {
                Remove(nod);
                ReplyMsg((struct Message *) nod);
            }

            nod = nxt;
        }

        med->Win->UserPort = NULL;
        ModifyIDCMP(med->Win, 0);
        Permit();

        struct Screen *scr = med->Win->WScreen;
        CloseWindow(med->Win);

        // The object before its scrollers: it notifies their model.
        DisposeDTObject(med->DTO);
        med->DTO = NULL;
        h_media_unscroll(med, scr);
    }

    if(med->DTO)
    {
        DisposeDTObject(med->DTO);
    }

    free(med);
}

//------------------------------------------------------------------------------
// IGMediaInput - Serve the media windows' port: refresh an object when its
//                layout is done (DTA_Sync) and show the busy pointer while
//                it works (DTA_Busy). Keys are ignored, as in 44.10.
// Input:         -
// Return:        0
//------------------------------------------------------------------------------
MUIDSP IGMediaInput(Class *cls, Object *obj)
{
    struct IGData *my = INST_DATA(cls, obj);
    struct IntuiMessage *imsg;

    (void) obj;

    while(my->MediaPort &&
          (imsg = (struct IntuiMessage *) GetMsg(my->MediaPort)) != NULL)
    {
        if(imsg->Class == IDCMP_IDCMPUPDATE)
        {
            struct IGMedia *med = my->Media;

            while(med && (!med->Win || med->Win != imsg->IDCMPWindow))
            {
                med = med->Next;
            }

            if(med)
            {
                struct TagItem *tgs = (struct TagItem *) imsg->IAddress,
                               *bsy = FindTagItem(DTA_Busy, tgs);

                if(bsy)
                {
                    struct TagItem bpt[] =
                    {
                        { WA_BusyPointer, bsy->ti_Data ? TRUE : FALSE },
                        { TAG_DONE, 0 }
                    };

                    SetWindowPointerA(med->Win, bpt);
                }

                if(FindTagItem(DTA_Sync, tgs))
                {
                    RefreshDTObjectA(med->DTO, med->Win, NULL, NULL);
                }

                // A title of its own, e.g. a guide's node: keep a copy, the
                // window refers to it. Not on a window without a border,
                // which has no title bar (#159).
                const struct TagItem *ttl = FindTagItem(DTA_Title, tgs);

                if(ttl && ttl->ti_Data &&
                   !(med->Win->Flags & WFLG_BORDERLESS))
                {
                    strncpy(med->Title, (char *) ttl->ti_Data,
                            sizeof(med->Title) - 1);
                    SetWindowTitles(med->Win, (STRPTR) med->Title,
                                    (STRPTR) ~0);
                }
            }
        }

        ReplyMsg((struct Message *) imsg);
    }

    return 0;
}

//------------------------------------------------------------------------------
// IGCloseAllMedia - Close every open media, and the port of their windows:
//                   before the installer window and its screen close, as in
//                   44.10.
// Input:            -
// Return:           G_TRUE
//------------------------------------------------------------------------------
MUIDSP IGCloseAllMedia(Class *cls, Object *obj)
{
    struct IGData *my = INST_DATA(cls, obj);

    while(my->Media)
    {
        struct IGMedia *med = my->Media;
        my->Media = med->Next;
        h_media_close(obj, my, med);
    }

    if(my->MediaPort)
    {
        struct Message *rem;

        DoMethod(_app(obj), MUIM_Application_RemInputHandler, &my->MediaInput);

        while((rem = GetMsg(my->MediaPort)) != NULL)
        {
            ReplyMsg(rem);
        }

        DeleteMsgPort(my->MediaPort);
        my->MediaPort = NULL;
    }

    return G_TRUE;
}

//------------------------------------------------------------------------------
// IGCloseMedia - Close a (showmedia).
// Input:         MediaID - The media ID.
// Return:        G_TRUE / G_FALSE (no such media).
//------------------------------------------------------------------------------
MUIDSP IGCloseMedia(Class *cls, Object *obj, const struct MUIP_IG_CloseMedia
    *msg)
{
    struct IGData *my = INST_DATA(cls, obj);
    struct IGMedia **pre = &my->Media;

    while(*pre && (*pre)->ID != msg->MediaID)
    {
        pre = &(*pre)->Next;
    }

    if(!*pre)
    {
        // Invalid / non existing ID.
        return G_FALSE;
    }

    struct IGMedia *med = *pre;
    *pre = med->Next;
    h_media_close(obj, my, med);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// IGSetMedia - Perform a (setmedia) action: a DTM_TRIGGER with the STM_*
//              function, as 44.10 does. Pictures, in MUI windows, take none.
// Input:       MediaID - The media ID.
//              Action - STM_*.
//              Parameter - The string of STM_COMMAND, the number of
//                          STM_LOCATE, else 0.
// Return:      G_TRUE / G_FALSE (no such media).
//------------------------------------------------------------------------------
MUIDSP IGSetMedia(Class *cls, Object *obj, const struct MUIP_IG_SetMedia *msg)
{
    struct IGData *my = INST_DATA(cls, obj);
    struct IGMedia *med = h_media_find(my, msg->MediaID);

    (void) obj;

    if(!med)
    {
        // Invalid / non existing ID.
        return G_FALSE;
    }

    if(med->DTO)
    {
        struct dtTrigger dtt;

        dtt.MethodID = DTM_TRIGGER;
        dtt.dtt_GInfo = NULL;
        dtt.dtt_Function = (ULONG) msg->Action;
        dtt.dtt_Data = (APTR) msg->Parameter;

        DoDTMethodA(med->DTO, med->Win, NULL, (Msg) &dtt);
    }

    return G_TRUE;
}

//------------------------------------------------------------------------------
// IGGetCustomScreen - Get custom screen.
// Input:            -
// Return:           struct Screen * if open, NULL otherwise.
//------------------------------------------------------------------------------
MUIDSP IGGetCustomScreen(Class *cls, Object *obj)
{
    const struct IGData *my = INST_DATA(cls, obj);
    return (IPTR) my->Scr;
}

//------------------------------------------------------------------------------
// IGGetScreenProp   FIXME
// Input:            FIXME
// Return:           FIXME
//------------------------------------------------------------------------------
MUIDSP IGGetScreenProp(Class *cls, Object *obj,
                       struct MUIP_IG_GetScreenProp *msg)
{
    (void) cls;

    struct Screen *scr = NULL;
    get(obj, MUIA_Window_Screen, &scr);

    if(!scr)
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    int32_t *width = (int32_t *) msg->Width, *height = (int32_t *) msg->Height,
            *depth = (int32_t *) msg->Depth, *colors = (int32_t *) msg->Colors;

    *width = scr->Width;
    *height = scr->Height;
    *depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    *colors = 1 << (*depth > 24 ? 24 : *depth);

    return G_TRUE;
}

//------------------------------------------------------------------------------
// IGGetWindowProp   FIXME
// Input:            FIXME
// Return:           FIXME
//------------------------------------------------------------------------------
MUIDSP IGGetWindowProp(Class *cls, Object *obj,
                       struct MUIP_IG_GetWindowProp *msg)
{
    (void) cls;

    struct Window *win = NULL;
    struct Screen *scr = NULL;

    get(obj, MUIA_Window_Window, &win);
    get(obj, MUIA_Window_Screen, &scr);

    if(!win || !scr)
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    int32_t *width = (int32_t *) msg->Width, *height = (int32_t *) msg->Height,
        *upper = (int32_t *) msg->Upper, *lower  = (int32_t *) msg->Lower,
        *left  = (int32_t *) msg->Left, *right   = (int32_t *) msg->Right;

    *width = win->Width;
    *height = win->Height;
    *left = win->LeftEdge;
    *right = scr->Width - *width - *left;
    *upper = win->TopEdge;
    *lower = scr->Height - *height - *upper;

    return G_TRUE;
}

//------------------------------------------------------------------------------
// IGShowPicture -  FIXME
// Input:           Picture - Image file.
//                  Action - FIXME
// Return:          FIXME
//------------------------------------------------------------------------------
MUIDSP IGShowPicture(Class *cls, Object *obj, struct MUIP_IG_ShowPicture *msg)
{
    struct IGData *my = INST_DATA(cls, obj);
    Object *win = NULL;
    BOOL place = FALSE;

    // We need something to show.
    if(msg->Picture)
    {
        // Default behaviour is to put the window in the center and leave the
        // size as is.
        IPTR xs = 0, ys = 0, yp = MUIV_Window_TopEdge_Centered,
              xp = MUIV_Window_LeftEdge_Centered;

        // A picture with a size and a border: 44.10's size and position.
        // Without them: its own size, moved to the position once open.
        struct Screen *scr = NULL;
        get(obj, MUIA_Window_Screen, &scr);

        if((msg->Action & G_SIZE) && (msg->Action & G_BORDER) && scr)
        {
            LONG lft, top, wid = 0, hgt = 0;
            h_media_geometry(scr, msg->Action, &lft, &top, &wid, &hgt);
            xs = (IPTR) wid;
            ys = (IPTR) hgt;
            xp = (IPTR) lft;
            yp = (IPTR) top;
        }
        else
        {
            // Without them: opened in the middle, then moved to the
            // position once open, when its size is known (h_window_place).
            place = TRUE;
        }

        // Proper window unless borderless is set.
        if(msg->Action & G_BORDER)
        {
            // Take size and placement into account. Make sure that this
            // window is not activated and that it's not possible to close it.
            win = (Object *) MUI_NewObject
            (
                MUIC_Window,
                my->Scr ? MUIA_Window_Screen : TAG_IGNORE, my->Scr,
                MUIA_Window_TopEdge, yp,
                MUIA_Window_LeftEdge, xp,
                xs ? MUIA_Window_Width : TAG_IGNORE, xs,
                ys ? MUIA_Window_Height : TAG_IGNORE, ys,
                MUIA_Window_Activate, FALSE,
                MUIA_Window_CloseGadget, FALSE,
                MUIA_Window_RootObject, (Object *) MUI_NewObject(
                    MUIC_Scrollgroup,
                    MUIA_Scrollgroup_Contents, (Object *) MUI_NewObject(
                        MUIC_Virtgroup,
                        MUIA_Group_Child, (Object *) MUI_NewObject(
                            MUIC_Dtpic,
                            MUIA_Dtpic_Name, msg->Picture,
                            TAG_END),
                        TAG_END),
                    TAG_END),
                TAG_END
            );
        }
        else
        {
            // Take placement into account, ignore size. Create no gadgets
            // whatsoever, and it should be inactive. A backdrop window, as
            // 44.10 opens a picture without a border: behind the installer
            // window, so a picture at its corner never covers its buttons.
            win = (Object *) MUI_NewObject
            (
                MUIC_Window,
                my->Scr ? MUIA_Window_Screen : TAG_IGNORE, my->Scr,
                MUIA_Window_TopEdge, yp,
                MUIA_Window_LeftEdge, xp,
                MUIA_Window_DragBar, FALSE,
                MUIA_Window_Activate, FALSE,
                MUIA_Window_Backdrop, TRUE,
                MUIA_Window_Borderless, TRUE,
                MUIA_Window_SizeGadget, FALSE,
                MUIA_Window_CloseGadget, FALSE,
                MUIA_Window_DepthGadget, FALSE,
                MUIA_Window_RootObject, (Object *) MUI_NewObject(
                    MUIC_Dtpic,
                    MUIA_Dtpic_Name, msg->Picture,
                    TAG_END),
                TAG_END
            );
        }
    }

    // On success, let the application manage the new window. With a border
    // it opens in front of the installer window, without one behind it, as
    // in 44.10.
    if(win)
    {
        DoMethod(_app(obj), OM_ADDMEMBER, win);
        set(win, MUIA_Window_Open, TRUE);

        if(place)
        {
            h_window_place(win, msg->Action);
        }

        DoMethod(win, MUIM_Show);
    }

    // FIXME
    return (IPTR) win;
}

//------------------------------------------------------------------------------
// IGShowMedia - Show a (showmedia): a picture in an MUI window, anything else
//               datatypes can open as 44.10 does (h_media_open).
// Input:        MediaID - Out: the media ID.
//               Media - Media file.
//               Action - G_* flags.
// Return:       G_TRUE / G_FALSE (could not be shown) / G_ERR (no file name).
//------------------------------------------------------------------------------
MUIDSP IGShowMedia(Class *cls, Object *obj, struct MUIP_IG_ShowMedia *msg)
{
    struct IGData *my = INST_DATA(cls, obj);
    IPTR mid = my->MediaID;

    if(!msg->Media)
    {
        // Invalid input.
        return G_ERR;
    }

    // The datatype group, if the file can be read.
    BPTR flk = Lock((STRPTR) msg->Media, ACCESS_READ);
    struct DataType *dtp = NULL;
    ULONG gid = 0;

    if(flk)
    {
        dtp = ObtainDataTypeA(DTST_FILE, (APTR) flk, NULL);

        if(dtp)
        {
            gid = dtp->dtn_Header->dth_GroupID;
            ReleaseDataType(dtp);
        }

        UnLock(flk);
    }

    struct IGMedia *med = dtp ? calloc(1, sizeof(struct IGMedia)) : NULL;

    if(!med)
    {
        // Unknown data, or out of memory.
        return G_FALSE;
    }

    med->ID = mid;

    if(gid == GID_PICTURE)
    {
        med->Pic = (Object *) DoMethod(obj, MUIM_IG_ShowPicture, mid,
                                       msg->Media, msg->Action);

        // With a border, the window's title is the file's name as the script
        // gives it, as in 44.10 ("Installer/welcome.iff" in AW2.20-Demo).
        if(med->Pic && (msg->Action & G_BORDER))
        {
            strncpy(med->Title, (char *) msg->Media, sizeof(med->Title) - 1);
            set(med->Pic, MUIA_Window_Title, med->Title);
        }
    }

    if(!med->Pic && (gid == GID_PICTURE ||
       !h_media_open(obj, my, med, (STRPTR) msg->Media, gid, msg->Action)))
    {
        free(med);
        return G_FALSE;
    }

    // Keep it, and return its ID.
    med->Next = my->Media;
    my->Media = med;
    *((int32_t *) msg->MediaID) = (int32_t) mid;
    my->MediaID = mid + 1;
    return G_TRUE;
}

//------------------------------------------------------------------------------
// IGMessage - Show message
// Input:      Message - The prompt
//             Back - Use 'Back' instead of 'Abort'.
// Return:     G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGMessage(Class *cls, Object *obj, struct MUIP_IG_Message *msg)
{
    // Set correct page and button combination.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, NULL, P_MESSAGE,
       B_PROCEED_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    struct IGData *my = INST_DATA(cls, obj);

    // Return code.
    inp_t rc;

    // Use 'Abort' or 'Back'?
    if(msg->Back)
    {
        // Set 'Back' button.
        set(my->Abort, MUIA_Text_Contents, tr(S_BACK));

        // Wait for 'Proceed' or 'Back'.
        rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));

        // Restore 'Abort' button.
        set(my->Abort, MUIA_Text_Contents, tr(S_ABRT));
    }
    else
    {
        // Wait for 'Proceed' or 'Abort'.
        rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));
    }

    // G_TRUE / G_ABORT / G_EXIT
    return rc;
}

//------------------------------------------------------------------------------
// IGFinish - Show final message
// Input:     Message - The message
// Return:    G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGFinish(Class *cls, Object *obj, struct MUIP_IG_Finish *msg)
{
    // Silence.
    (void) cls;

    // Set correct page and button combination.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, NULL, P_MESSAGE, B_OK))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    // No need to wait for anything specific.
    return IGTrans(IGWait(obj, MUIV_IG_Ok, 1));
}

//------------------------------------------------------------------------------
// IGAbort - Show message and abort
// Input:    Message - The message to be shown
// Return:   G_ABORT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGAbort(Class *cls, Object *obj, struct MUIP_IG_Abort *msg)
{
    // Silence.
    (void) cls;

    // Set correct page and button combination.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, NULL, P_MESSAGE, B_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    // Wait for abort.
    return IGTrans(IGWait(obj, MUIV_IG_AbortOnly, 1));
}

//------------------------------------------------------------------------------
// h_columns - [PRIVATE] Put the choices of a long ASKOPTIONS in columns side
//             by side, as 44.10 does with more than G_ROWS choices: as many
//             columns as it takes to have at most G_ROWS rows in each, the
//             rows shared out evenly, all the choices counted, hidden ones
//             too; then the ones shown go down the first column and on to
//             the next, so that a hidden one leaves a column short (#411: 15
//             choices with one hidden are 8 + 6). The columns are spread over
//             the width, as in 44.10: the space left and right of them and
//             between them is the same, and the columns and the choices take
//             none of it (MUIA_HorizWeight 0), nor do the choices take any
//             of the height, so a short column keeps its rows at the top
//             (MUIA_VertWeight 0). For the width, the group they're put in
//             (my->Empty) has to take the page's (h_spread).
// Input:      one - The choices shown, in order.
//             vis - How many.
//             cnt - How many choices there are, hidden ones included, more
//                   than G_ROWS and at most 32.
// Return:     The group of the columns, or NULL on failure, the choices then
//             all left outside.
//------------------------------------------------------------------------------
static Object *h_columns(Object **one, size_t vis, size_t cnt)
{
    size_t col = (cnt + G_ROWS - 1) / G_ROWS, row = (cnt + col - 1) / col;
    Object *grp = (Object *) MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE,
                                           TAG_END), *box[3] = { NULL },
           *spc[4] = { NULL }, *gap[3] = { NULL };
    bool bad = !grp || col > 3;

    // The columns, the space around them and below a short one.
    for(size_t ndx = 0; !bad && ndx <= col; ndx++)
    {
        spc[ndx] = (Object *) MUI_MakeObject(MUIO_HSpace, 0);
        bad = !spc[ndx];

        if(!bad && ndx < col)
        {
            box[ndx] = (Object *) MUI_NewObject(MUIC_Group,
                                                MUIA_HorizWeight, 0, TAG_END);
            gap[ndx] = (Object *) MUI_MakeObject(MUIO_VSpace, 0);
            bad = !box[ndx] || !gap[ndx];
        }
    }

    if(bad)
    {
        for(size_t ndx = 0; ndx < 4; ndx++)
        {
            Object *obs[] = { spc[ndx], ndx < 3 ? box[ndx] : NULL,
                              ndx < 3 ? gap[ndx] : NULL };

            for(size_t num = 0; num < 3; num++)
            {
                if(obs[num])
                {
                    MUI_DisposeObject(obs[num]);
                }
            }
        }

        if(grp)
        {
            MUI_DisposeObject(grp);
        }

        return NULL;
    }

    for(size_t ndx = 0; ndx < col; ndx++)
    {
        // Down the column, then space below to keep the rows at the top.
        for(size_t num = ndx * row; num < vis && num < (ndx + 1) * row; num++)
        {
            DoMethod(box[ndx], OM_ADDMEMBER, one[num]);
        }

        DoMethod(box[ndx], OM_ADDMEMBER, gap[ndx]);
        DoMethod(grp, OM_ADDMEMBER, spc[ndx]);
        DoMethod(grp, OM_ADDMEMBER, box[ndx]);
    }

    DoMethod(grp, OM_ADDMEMBER, spc[col]);
    return grp;
}

//------------------------------------------------------------------------------
// h_spread - [PRIVATE] Let the group that holds the choices of ASKCHOICE and
//            ASKOPTIONS (my->Empty) take all of the page's width for the
//            columns (h_columns), the spaces left and right of it none
//            (my->Around), so that the columns' own spaces are the margins,
//            as wide as the gaps between them; or give those spaces back
//            their share, to centre the choices, when the columns are gone.
//            Before MUIM_Group_ExitChange, which lays the page out again.
// Input:     my - The window's data.
//            on - The columns are there.
// Return:    -
//------------------------------------------------------------------------------
static void h_spread(struct IGData *my, bool on)
{
    set(my->Around[0], MUIA_HorizWeight, on ? 0 : 100);
    set(my->Around[1], MUIA_HorizWeight, on ? 0 : 100);
}

//------------------------------------------------------------------------------
// h_choices - [PRIVATE] The radio buttons of a long ASKCHOICE in columns side
//             by side, as 44.10 has them with more than G_ROWS choices, in
//             the same way as the check boxes of an ASKOPTIONS (h_columns):
//             MUI's radio class has one column. One button each, picked
//             alone (IGChoicePick), in my->Choice.
// Input:      obj - The window.
//             my - Its data.
//             nms - The choices shown.
//             vis - How many, at most 32.
//             cnt - How many choices there are, hidden ones included, more
//                   than G_ROWS.
//             def - The one picked, none if vis.
// Return:     The group of the columns or NULL on failure.
//------------------------------------------------------------------------------
static Object *h_choices(Object *obj, struct IGData *my, char **nms,
                         size_t vis, size_t cnt, size_t def)
{
    my->Choices = 0;

    if(vis > 32)
    {
        return NULL;
    }

    for(size_t ndx = 0; ndx < vis; ndx++)
    {
        LONG sel = ndx == def ? TRUE : FALSE;

        // Rows that take no space of the columns' (h_columns).
        my->Choice[ndx] = (Object *) MUI_NewObject
        (
            MUIC_Group,
            MUIA_Group_Horiz, TRUE,
            MUIA_InputMode, MUIV_InputMode_Immediate,
            MUIA_Selected, sel,
            MUIA_HorizWeight, 0,
            MUIA_VertWeight, 0,
            MUIA_Group_Child, (Object *) MUI_NewObject(
                MUIC_Image,
                MUIA_Image_Spec, MUII_RadioButton,
                MUIA_Image_FreeVert, TRUE,
                MUIA_ShowSelState, FALSE,
                MUIA_Selected, sel,
                TAG_END),
            MUIA_Group_Child, (Object *) MUI_NewObject(
                MUIC_Text,
                MUIA_Text_Contents, nms[ndx],
                TAG_END),
            TAG_END
        );

        if(!my->Choice[ndx])
        {
            // Free what there is.
            while(ndx--)
            {
                MUI_DisposeObject(my->Choice[ndx]);
            }

            return NULL;
        }
    }

    Object *grp = h_columns(my->Choice, vis, cnt);

    if(!grp)
    {
        for(size_t ndx = 0; ndx < vis; ndx++)
        {
            MUI_DisposeObject(my->Choice[ndx]);
        }

        return NULL;
    }

    // One picked unpicks the others.
    for(size_t ndx = 0; ndx < vis; ndx++)
    {
        DoMethod(my->Choice[ndx], MUIM_Notify, MUIA_Selected, TRUE, obj, 2,
                 MUIM_IG_ChoicePick, ndx);
    }

    my->Choices = vis;
    return grp;
}

//------------------------------------------------------------------------------
// IGChoicePick - [PRIVATE] A radio button of a long ASKCHOICE (h_choices) is
//                picked: unpick the others.
// Input:         Index - The one picked.
// Return:        0.
//------------------------------------------------------------------------------
MUIDSP IGChoicePick(Class *cls, Object *obj, const struct MUIP_IG_ChoicePick
                    *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    for(size_t ndx = 0; ndx < my->Choices; ndx++)
    {
        if(ndx != msg->Index)
        {
            set(my->Choice[ndx], MUIA_Selected, FALSE);
        }
    }

    return 0;
}

//------------------------------------------------------------------------------
// IGRadio - Show radio buttons, in columns when there are more than G_ROWS
//           choices, hidden ones counted (h_choices).
// Input:    Message - The prompt
//           Help - Help text
//           Names - Array of choices (strings), the ones shown
//           Count - The number of choices, hidden ones included
//           Default - Default selection
//           Back - Use 'Back' instead of 'Abort'.
//           Select - Zero index representing the selected button
// Return:   G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
MUIDSP IGRadio(Class *cls, Object *obj, struct MUIP_IG_Radio *msg)
{

    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, msg->Help, P_MESSAGE,
       B_PROCEED_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    char **nms = (char **) msg->Names;

    if(nms && *nms)
    {
        struct IGData *my = INST_DATA(cls, obj);
        int32_t def = (int32_t) msg->Default, cnt = 0;
        bool none = def < 0;
        ULONG picked = FALSE;

        while(nms[cnt])
        {
            cnt++;
        }

        // A negative default selects none, as the CBM installer does when
        // the default choice is hidden: an active button past the last one.
        // Unless the user picks one, the result is then -1, whatever the
        // radio class makes of it. Use 0 for any other default out of range.
        def = def < 0 ? cnt : (def < cnt ? def : 0);

        // Unlike most other pages, this one is partly generated on the fly,
        // we have no choice.
        Object *r = (int32_t) msg->Count > G_ROWS ?
                    h_choices(obj, my, nms, (size_t) cnt, (size_t) msg->Count,
                              (size_t) def) :
                    (Object *) MUI_NewObject
        (
            MUIC_Radio,
            MUIA_Radio_Active, def,
            MUIA_Radio_Entries, msg->Names,
            TAG_END
        );

        if(r)
        {
            // Note if the user picks a button.
            if(!my->Choices)
            {
                DoMethod
                (
                    r, MUIM_Notify,
                    MUIA_Radio_Active, MUIV_EveryTime, MUIV_Notify_Self, 3,
                    MUIM_WriteLong, TRUE, &picked
                );
            }

            // Prepare before adding radio buttons.
            if(DoMethod(my->Empty, MUIM_Group_InitChange))
            {
                // Return code.
                inp_t rc;

                // Use 'Abort' or 'Back'?
                if(msg->Back)
                {
                    // Set 'Back' button.
                    set(my->Abort, MUIA_Text_Contents, tr(S_BACK));
                }

                // Add radio buttons, the columns over the width.
                DoMethod(my->Empty, OM_ADDMEMBER, r);
                h_spread(my, my->Choices != 0);

                // We're done adding things.
                DoMethod(my->Empty, MUIM_Group_ExitChange);

                // Wait for 'Proceed' or 'Back'.
                my->Answer = r;
                rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));
                my->Answer = NULL;

                if(msg->Back)
                {
                    // Restore 'Abort' if needed.
                    set(my->Abort, MUIA_Text_Contents, tr(S_ABRT));
                }

                // Prepare before removing radio buttons.
                if(DoMethod(my->Empty, MUIM_Group_InitChange))
                {
                    // Remove radio buttons.
                    DoMethod(my->Empty, OM_REMMEMBER, r);
                    h_spread(my, false);

                    // We're done removing things.
                    DoMethod(my->Empty, MUIM_Group_ExitChange);

                    // Get value from buttons and then kill them. A halt
                    // above will not make any difference. In columns, the
                    // one that is picked, if one is.
                    if(my->Choices)
                    {
                        *((int32_t *) msg->Select) = -1;

                        for(size_t ndx = 0; ndx < my->Choices; ndx++)
                        {
                            ULONG sel = FALSE;
                            get(my->Choice[ndx], MUIA_Selected, &sel);

                            if(sel)
                            {
                                *((int32_t *) msg->Select) = (int32_t) ndx;
                            }
                        }
                    }
                    else
                    {
                        get(r, MUIA_Radio_Active, (int32_t *) msg->Select);
                    }

                    // None picked, none selected; in columns, as found.
                    if(none && !picked && !my->Choices)
                    {
                        *((int32_t *) msg->Select) = -1;
                    }

                    MUI_DisposeObject(r);
                    my->Choices = 0;

                    // Unknown status.
                    return rc;
                }
            }

            // The GUI is broken.
            MUI_DisposeObject(r);
            my->Choices = 0;
        }
    }

    // Unknown error.
    GERR(tr(S_UNER));
    return G_ERR;
}

//------------------------------------------------------------------------------
// IGBool - Get boolean value from user
// Input:   Message - The prompt
//          Help - Help text
//          Yes - True string value
//          No - False string value
//          Back - Use 'Back' instead of 'Abort'.
// Return:  G_TRUE / G_FALSE / G_ABORT / G_ERR
//------------------------------------------------------------------------------
MUIDSP IGBool(Class *cls, Object *obj, struct MUIP_IG_Bool *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // Return code.
    inp_t rc;

    // Set values of true and false. A text object gets the width of its text
    // only when the window is laid out, so a label longer than the one before
    // it was cut to the old width (Art Expression: 14 of 16 and 23 characters
    // shown). The CBM installer shows the labels in full. Taking the buttons
    // out of their group and putting them back, in the same order, makes MUI
    // lay the window out anew: the buttons get the width of their labels and
    // the window grows if it must. This comes before MUIM_IG_PageSet, which
    // shows the page: done after it, the page was drawn first with the
    // previous labels and then laid out again (Art Expression v1.04, caught
    // half drawn by the test machine's screenshot). Not on AROS: Zune lays
    // the window out anew on every ExitChange, and it counts disables. The
    // buttons of the page before are still disabled here (IGWait), and a
    // child added to a disabled group gets one more that taking it out
    // doesn't undo, so the page's enable left Yes, No and Abort disabled:
    // MUI-Vim's (askbool) at average on AROS x86_64 hung there with dead
    // buttons.
    if(DoMethod(my->YesNo, MUIM_Group_InitChange))
    {
        #if !defined(__AROS__)
        DoMethod(my->YesNo, OM_REMMEMBER, my->Yes);
        DoMethod(my->YesNo, OM_REMMEMBER, my->No);
        DoMethod(my->YesNo, OM_REMMEMBER, my->AbortYes);
        #endif

        set(my->No, MUIA_Text_Contents, msg->No);
        set(my->Yes, MUIA_Text_Contents, msg->Yes);

        #if !defined(__AROS__)
        DoMethod(my->YesNo, OM_ADDMEMBER, my->Yes);
        DoMethod(my->YesNo, OM_ADDMEMBER, my->No);
        DoMethod(my->YesNo, OM_ADDMEMBER, my->AbortYes);
        #endif

        DoMethod(my->YesNo, MUIM_Group_ExitChange);
    }
    else
    {
        set(my->No, MUIA_Text_Contents, msg->No);
        set(my->Yes, MUIA_Text_Contents, msg->Yes);
    }

    // Show the message with the buttons.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, msg->Help, P_MESSAGE,
       B_YES_NO_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    if(msg->Back)
    {
        // Set back.
        set(my->AbortYes, MUIA_Text_Contents, tr(S_BACK));

        // Wait for yes, no or back.
        rc = IGTrans(IGWait(obj, MUIV_IG_Yes, 3));

        // Restore abort.
        set(my->AbortYes, MUIA_Text_Contents, tr(S_ABRT));
    }
    else
    {
        // Wait for yes, no or abort.
        rc = IGTrans(IGWait(obj, MUIV_IG_Yes, 3));
    }

    return rc;
}

//------------------------------------------------------------------------------
// IGString - Get string value from user.
// Input:     Message - The prompt
//            Help - Help text
//            Default - Default string value
//            Back - Use 'Back' instead of 'Abort'.
//            String - String return value
// Return:    G_TRUE / G_FALSE / G_ABORT / G_ERR
//------------------------------------------------------------------------------
MUIDSP IGString(Class *cls, Object *obj, struct MUIP_IG_String *msg)
{
    // Show string widget page.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, msg->Help, P_STRING,
       B_PROCEED_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    struct IGData *my = INST_DATA(cls, obj);

    // Return code.
    inp_t rc;

    // Set initial value of string.
    set(my->String, MUIA_String_Contents, msg->Default);
    my->Answer = my->String;

    // Use 'Abort' or 'Back'?
    if(msg->Back)
    {
        // Set 'Back' button.
        set(my->Abort, MUIA_Text_Contents, tr(S_BACK));

        // Wait for 'Proceed' or 'Back'.
        rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));

        // Restore 'Abort' button.
        set(my->Abort, MUIA_Text_Contents, tr(S_ABRT));
    }
    else
    {
        // Wait for 'Proceed' or 'Abort'.
        rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));
    }

    // No matter what, get string.
    my->Answer = NULL;
    get(my->String, MUIA_String_Contents, (char **) msg->String);

    // Return status.
    return rc;
}

//------------------------------------------------------------------------------
// IGNumber - Get numerical value from user
// Input:     Message - The prompt
//            Help - Help text
//            Min - Minimum allowed value
//            Max - Maximum allowed value
//            Default - Default value
//            Back - Use 'Back' instead of 'Abort'
//            Number - Return value
// Return:    G_TRUE / G_ABORT / G_EXIT / G_ERR
//------------------------------------------------------------------------------
MUIDSP IGNumber(Class *cls, Object *obj, struct MUIP_IG_Number *msg)
{
    // Show slider.
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, msg->Help, P_NUMBER,
       B_PROCEED_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    struct IGData *my = INST_DATA(cls, obj);

    // Return code.
    inp_t rc;

    // Set min, max and default value.
    set(my->Number, MUIA_Numeric_Min, msg->Min);
    set(my->Number, MUIA_Numeric_Max, msg->Max);
    set(my->Number, MUIA_Numeric_Value, msg->Default);
    my->Answer = my->Number;

    // Use 'Abort' or 'Back'?
    if(msg->Back)
    {
        // Set 'Back' button.
        set(my->Abort, MUIA_Text_Contents, tr(S_BACK));

        // Wait for 'Proceed' or 'Back'.
        rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));

        // Restore 'Abort' button.
        set(my->Abort, MUIA_Text_Contents, tr(S_ABRT));
    }
    else
    {
        // Wait for 'Proceed' or 'Abort'.
        rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));
    }

    // No matter what, get numerical value.
    my->Answer = NULL;
    get(my->Number, MUIA_Numeric_Value, (int32_t *) msg->Number);

    // Success or halt.
    return rc;
}


//------------------------------------------------------------------------------
// h_boxes_free - [PRIVATE] Free the check boxes of an ASKOPTIONS page, and
//                the columns that hold them, if any (h_columns), that are no
//                longer on the page.
// Input:         box - The check boxes, one for each choice.
//                nms - The choices.
//                cnt - How many.
//                grp - The columns or NULL.
// Return:        -
//------------------------------------------------------------------------------
static void h_boxes_free(Object **box, char **nms, size_t cnt, Object *grp)
{
    for(size_t ndx = 0; ndx < cnt; ndx++)
    {
        // The columns hold the ones that are shown.
        if(!grp || !*nms[ndx])
        {
            MUI_DisposeObject(box[ndx]);
        }
    }

    if(grp)
    {
        MUI_DisposeObject(grp);
    }
}

//------------------------------------------------------------------------------
// IGCheckBoxes - Show list of check boxes, in columns when there are more
//                than G_ROWS (h_columns).
// Input:         Message - The prompt
//                Help - Help text
//                Names - Array of choices (strings)
//                Default - Default bitmask
//                Back - Use 'Back' instead of 'Abort'
//                Bitmap - A bitmask representing the selected button(s)
// Return:        G_TRUE / G_ABORT / G_EXIT / G_ERR
//------------------------------------------------------------------------------
MUIDSP IGCheckBoxes(Class *cls, Object *obj, struct MUIP_IG_CheckBoxes *msg)
{
    if(!DoMethod(obj, MUIM_IG_PageSet, msg->Message, msg->Help, P_MESSAGE,
       B_PROCEED_ABORT))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    struct IGData *my = INST_DATA(cls, obj);
    Object **cb = my->Boxes;
    char **cs = (char **) msg->Names, **nms = cs;
    size_t i = 0, vis = 0, cnt = 0;
    Object *one[32];

    // In columns past G_ROWS choices, hidden ones counted (h_columns).
    while(cnt < 32 && nms[cnt])
    {
        cnt++;
    }

    // We have no choice but to generate this page on the fly. The maximum
    // number of choices is 32.
    while(*cs && i < 32)
    {
        // Default selection.
        LONG sel = (msg->Default & (1u << i)) ? TRUE : FALSE;

        // New checkbox with default selection. An empty choice is hidden but
        // keeps its default bit, as in CBM Installer 44.10.
        Object *c = (Object *) MUI_NewObject
        (
            MUIC_Group,
            MUIA_Group_Horiz, TRUE,
            MUIA_ShowMe, *(*cs) ? TRUE : FALSE,
            MUIA_InputMode, MUIV_InputMode_Toggle,
            MUIA_Selected, sel,
            MUIA_HorizWeight, cnt > G_ROWS ? 0 : 100,
            MUIA_VertWeight, cnt > G_ROWS ? 0 : 100,
            MUIA_Group_Child, (Object *) MUI_NewObject(
                MUIC_Image,
                MUIA_Frame, MUIV_Frame_ImageButton,
                MUIA_Image_Spec, MUII_CheckMark,
                MUIA_Background, MUII_ButtonBack,
                MUIA_Image_FreeVert, TRUE,
                MUIA_ShowSelState, FALSE,
                MUIA_Selected, sel,
                TAG_END),
            MUIA_Group_Child, (Object *) MUI_NewObject(
                MUIC_Text,
                MUIA_Text_Contents, *cs,
                TAG_END),
            TAG_END
        );

        if(!c)
        {
            // On error, free all the previous ones and bail out.
            GERR(tr(S_UNER));
            h_boxes_free(cb, nms, i, NULL);
            return G_ERR;
        }

        if(*(*cs))
        {
            one[vis++] = c;
        }

        cb[i++] = c;
        cs++;
    }

    // Up to G_ROWS one under the other, on the page itself, more in columns.
    my->Columns = i > G_ROWS ? h_columns(one, vis, i) : NULL;

    if((i > G_ROWS && !my->Columns) ||
       !DoMethod(my->Empty, MUIM_Group_InitChange))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        h_boxes_free(cb, nms, i, my->Columns);
        my->Columns = NULL;
        return G_ERR;
    }

    // Use 'Abort' or 'Back'?
    if(msg->Back)
    {
        // Set 'Back' button.
        set(my->Abort, MUIA_Text_Contents, tr(S_BACK));
    }

    if(my->Columns)
    {
        DoMethod(my->Empty, OM_ADDMEMBER, my->Columns);
        h_spread(my, true);
    }
    else
    {
        for(size_t ndx = 0; ndx < i; ndx++)
        {
            DoMethod(my->Empty, OM_ADDMEMBER, cb[ndx]);
        }
    }

    // We're done modifying the group.
    DoMethod(my->Empty, MUIM_Group_ExitChange);

    // Wait for 'Proceed' or 'Back'.
    my->AnswerBox = cb;
    my->AnswerBoxes = i;
    inp_t rc = IGTrans(IGWait(obj, MUIV_IG_Proceed, 2));
    my->AnswerBox = NULL;
    my->AnswerBoxes = 0;

    if(msg->Back)
    {
        // Restore 'Abort' if needed.
        set(my->Abort, MUIA_Text_Contents, tr(S_ABRT));
    }

    // The return value.
    *((int32_t *) msg->Bitmap) = 0;

    for(size_t ndx = 0; ndx < i; ndx++)
    {
        ULONG sel = 0;

        get(cb[ndx], MUIA_Selected, &sel);
        *((int32_t *) msg->Bitmap) |= (int32_t) (sel ? (1u << ndx) : 0u);
    }

    // Remove all dynamic objects in group.
    if(DoMethod(my->Empty, MUIM_Group_InitChange))
    {
        if(my->Columns)
        {
            DoMethod(my->Empty, OM_REMMEMBER, my->Columns);
            h_spread(my, false);
        }
        else
        {
            for(size_t ndx = 0; ndx < i; ndx++)
            {
                DoMethod(my->Empty, OM_REMMEMBER, cb[ndx]);
            }
        }

        // All cleared.
        DoMethod(my->Empty, MUIM_Group_ExitChange);
        h_boxes_free(cb, nms, i, my->Columns);
        my->Columns = NULL;

        // Unknown status.
        return rc;
    }

    // Unknown error.
    GERR(tr(S_UNER));
    return G_ERR;
}

//------------------------------------------------------------------------------
// IGTitle - [PRIVATE] The window's title: the APPNAME argument or tool type,
//           else the script's path, as in the CBM installer (44.10's title
//           without APPNAME, the test machine's run, 2026-12-24).
// Return:   The title.
//------------------------------------------------------------------------------
static const char *IGTitle(void)
{
    const char *app = arg_get(ARG_APPNAME), *scr = arg_get(ARG_SCRIPT);
    return app && *app ? app : (scr ? scr : "");
}

//------------------------------------------------------------------------------
// IGComplete - Show progress
// Input:       Progress - Installer progress in %
// Return:      G_TRUE / G_FALSE.
//------------------------------------------------------------------------------
MUIDSP IGComplete(Class *cls, Object *obj, const struct MUIP_IG_Complete *msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // Scripts often set the same progress many times, once for every file
    // they copy. Setting the title redraws it, so only do it on a change.
    if(my->Complete != msg->Progress + 1)
    {
        my->Complete = msg->Progress + 1;
        snprintf(my->Title, sizeof(my->Title), "%s (%lu%%)", IGTitle(),
            msg->Progress);
        set(Win, MUIA_Window_Title, my->Title);
    }
    return LG_TRUE;
}

//------------------------------------------------------------------------------
// IGConfirm - Get user confirmation.
// Input:      Message - The prompt
//             Help - Help text
//             Back - Use 'Back' instead of 'Abort'.
// Return:     '1' = proceed, '0' = skip, '-1' = abort
//------------------------------------------------------------------------------
MUIDSP IGConfirm(Class *cls, Object *obj, struct MUIP_IG_Confirm *msg)
{
    struct IGData *my = INST_DATA(cls, obj);
    ULONG top = 0, btm = 0;

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8
    IPTR str = 0;
#else
    ULONG str = 0;
#endif /* __SIZEOF_POINTER__ */

    // Save the current state of whatever we're showing before we ask for
    // confirmation.
    if(!get(my->Top, MUIA_Group_ActivePage, &top) ||
       !get(my->Bottom, MUIA_Group_ActivePage, &btm) ||
       !get(my->Text, MUIA_Text_Contents, &str))
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    // Allocate memory to hold a copy of the current message.
    size_t osz = strlen((char *) str) + 1;
    char *ost = calloc(osz, 1);

    if(!ost)
    {
        // Unknown error.
        GERR(tr(S_UNER));
        return G_ERR;
    }

    // Copy the current message.
    memcpy(ost, (char *) str, osz);

    // Prompt for confirmation.
    if(DoMethod(obj, MUIM_IG_PageSet, msg->Message, msg->Help,
                P_MESSAGE, B_PROCEED_SKIP_ABORT))
    {
        // Return code.
        inp_t rc;

        // Use 'Abort' or 'Back'?
        if(msg->Back)
        {
            // Set 'Back' button.
            set(my->AbortRun, MUIA_Text_Contents, tr(S_BACK));

            // Wait for 'Proceed', 'Skip' or 'Back'.
            rc = IGTrans(IGWait(obj, MUIV_IG_ProceedRun, 3));

            // Restore 'Abort' button.
            set(my->AbortRun, MUIA_Text_Contents, tr(S_ABRT));
        }
        else
        {
            // Wait for 'Proceed', 'Skip' or 'Abort'.
            rc = IGTrans(IGWait(obj, MUIV_IG_ProceedRun, 3));
        }

        // Asked while (copyfiles) copies: put its progress page back, as it
        // goes on. Otherwise, the page stays up, its buttons ghosted (IGWait),
        // until the next one is shown, as in the CBM installer. Putting the
        // page before it back showed its text, without its gadgets, and live
        // looking buttons that did nothing, while a (run) after a (startup)
        // page ran (xpkDisk37_8c at expert, #296).
        if(my->Copying)
        {
            set(my->Top, MUIA_Group_ActivePage, top);
            set(my->Bottom, MUIA_Group_ActivePage, btm);
            set(my->Bottom, MUIA_Disabled, FALSE);

            // A text in the box that scrolls goes back the long way.
            if(my->TallOn)
            {
                IGSetText(my, ost, true);
            }
            else
            {
                set(my->Text, MUIA_Text_Contents, ost);
            }
        }

        // We no longer need the old message.
        free(ost);

        // Take care of the user input.
        return rc;
    }

    // We never did show the new message so we can get rid of the old
    // (current).
    free(ost);

    // Unknown error.
    GERR(tr(S_UNER));
    return G_ERR;
}

//------------------------------------------------------------------------------
// IGNew - Overloading OM_NEW
// Input:  See BOOPSI docs
// Return: See BOOPSI docs
//------------------------------------------------------------------------------
MUIDSP IGNew(Class *cls, Object *obj, struct opSet *msg)
{
    // Temp widgets.
    Object *el, *ul, *fp, *pr, *st, *nm, *bp, *em, *tx, *ls, *lg, *tp, *af,
        *ys, *no, *ya, *ab, *ao, *ar, *yn, *el0, *el1, *kp = NULL, *lv = NULL,
        *tl = NULL, *tv = NULL, *tt = NULL;

    // Radio button strings.
    static const char *lev[4], *pre[3], *log[3];

    // Clear to enable check.
    el = ul = fp = pr = st = nm = bp = em = tx = ls = lg = tp = af = ys =
    no = ya = ab = ao = ar = yn = NULL;

    // User level.
    lev[0] = tr(S_ULNV); // Novice
    lev[1] = tr(S_ULIN); // Intermediate
    lev[2] = tr(S_ULEX); // Expert

    // Pretend mode.
    pre[0] = tr(S_INRL); // For real
    pre[1] = tr(S_INDR); // Dry run

    // Logging mode.
    log[0] = tr(S_NOLG); // No logging
    log[1] = tr(S_SILG); // Log to file

    // Screen / window backdrop.
    struct Screen *scr = NULL;
    struct Window *win = NULL;

    // Application banner.
    char *img = arg_get(ARG_APPBANNER);

    // Open backdrop screen / window on demand.
    if(GetTagData(MUIA_IG_UseCustomScreen, FALSE, msg->ops_AttrList))
    {
        scr = OpenScreenTags(NULL, SA_PubName, "Installer", SA_LikeWorkbench,
            TRUE, SA_ShowTitle, FALSE, TAG_END);

        if(scr)
        {
            win = OpenWindowTags(NULL, WA_CustomScreen, scr, WA_Borderless,
                TRUE, WA_Backdrop, TRUE, WA_Left, 0, WA_Top, 0, WA_Width,
                scr->Width, WA_Height, scr->Height, TAG_END);
        }

        if(!scr || !win)
        {
            // Unknown error.
            GERR(tr(S_UNER));
        }
    }

    // Menu: Project/About..., About MUI..., Quit and Settings/MUI..., as in
    // other MUI applications. The items get their notifications in IGInit,
    // when the window has an application.
    Object *ma = NULL, *mm = NULL, *mq = NULL, *ms = NULL,
        *mn = (Object *) MUI_NewObject(
        MUIC_Menustrip,
        MUIA_Family_Child, MUI_NewObject(
            MUIC_Menu,
            MUIA_Menu_Title, tr(S_MPRJ),
            MUIA_Family_Child, ma = MUI_NewObject(
                MUIC_Menuitem,
                MUIA_Menuitem_Title, tr(S_MABT),
                MUIA_Menuitem_Shortcut, "?",
                TAG_END),
            MUIA_Family_Child, mm = MUI_NewObject(
                MUIC_Menuitem,
                MUIA_Menuitem_Title, tr(S_MAMU),
                TAG_END),
            MUIA_Family_Child, MUI_NewObject(
                MUIC_Menuitem,
                MUIA_Menuitem_Title, NM_BARLABEL,
                TAG_END),
            MUIA_Family_Child, mq = MUI_NewObject(
                MUIC_Menuitem,
                MUIA_Menuitem_Title, tr(S_MQUT),
                MUIA_Menuitem_Shortcut, "Q",
                TAG_END),
            TAG_END),
        MUIA_Family_Child, MUI_NewObject(
            MUIC_Menu,
            MUIA_Menu_Title, tr(S_MSET),
            MUIA_Family_Child, ms = MUI_NewObject(
                MUIC_Menuitem,
                MUIA_Menuitem_Title, tr(S_MMUI),
                TAG_END),
            TAG_END),
        TAG_END);

    // The size and place of the window, as 44.10's. The default public
    // screen is the one MUI uses unless told otherwise.
    LONG wxp = 0, wyp = 0, wxs = 0, wys = 0;
    struct Screen *wsc = scr ? scr : LockPubScreen(NULL);

    if(wsc)
    {
        h_main_geometry(wsc, &wxp, &wyp, &wxs, &wys);

        if(wsc != scr)
        {
            UnlockPubScreen(NULL, wsc);
        }
    }

    // The GUI is, as far as possible, a static construct. We're not
    // constructing things on the fly, instead we use paging to let
    // widgets become visible / disappear.
#ifndef __VBCC__
    obj = (Object *) DoSuperNew
    (
        cls, obj,
        MUIA_Window_Title, IGTitle(),
        MUIA_Window_AppWindow, TRUE,
        MUIA_Window_ID, MAKE_ID('W','D','L','A'),
        wxs ? MUIA_Window_LeftEdge : TAG_IGNORE, wxp,
        wxs ? MUIA_Window_TopEdge : TAG_IGNORE, wyp,
        wxs ? MUIA_Window_Width : TAG_IGNORE, wxs,
        wxs ? MUIA_Window_Height : TAG_IGNORE, wys,
        MUIA_Window_Menustrip, mn,
        // Esc does nothing, as in the CBM installer: MUI's keystroke for
        // closing a window (Esc unless the user's MUI settings say otherwise)
        // ended the install at once (#26, the test machine's probe of 44.10).
        MUIA_Window_DisableKeys, MUIKEYF_WINDOW_CLOSE,
        scr ? MUIA_Window_Screen : TAG_IGNORE, scr,
        MUIA_Window_RootObject, MUI_NewObject(
            MUIC_Group,
            /* The width of the contents, kept (IGKeep) */
            MUIA_Group_Child, kp = NewObject(IGKeepClass->mcc_Class, NULL,
                                             TAG_END),
            /* Application banner */
            MUIA_Group_Child, MUI_NewObject(
                MUIC_Group,
                MUIA_ShowMe, (img && *img) ? TRUE : FALSE,
                MUIA_Group_Horiz, TRUE,
                MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Dtpic,
                    MUIA_Dtpic_Name, (img && *img) ? img : "",
                    TAG_END),
                MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                TAG_END),
            MUIA_Group_Child, (Object *) MUI_NewObject(
                MUIC_Rectangle,
                MUIA_Rectangle_HBar, TRUE,
                MUIA_ShowMe, (img && *img) ? TRUE : FALSE,
                TAG_END),
            /* Top text */
            MUIA_Group_Child, tx = (Object *) MUI_NewObject(
                MUIC_Text,
                MUIA_Text_Contents, "\n\n\n\n\n\n\n\n\n\n",
                MUIA_Text_SetMax, FALSE,
                MUIA_Text_PreParse, "\33c",
                TAG_END),
            /* The top text when it's too tall for the screen: in a box that
               scrolls, as tall as the screen allows (IGSetText). */
            MUIA_Group_Child, tl = NewObject(
                IGTallClass->mcc_Class, NULL,
                MUIA_ShowMe, FALSE,
                // The window's spare height, more than the spaces get.
                MUIA_VertWeight, 1000,
                MUIA_Scrollgroup_FreeHoriz, FALSE,
                MUIA_Scrollgroup_Contents, tv = MUI_NewObject(
                    MUIC_Virtgroup,
                    MUIA_Frame, MUIV_Frame_Virtual,
                    MUIA_Group_Child, tt = MUI_NewObject(
                        MUIC_Text,
                        MUIA_Text_SetMax, FALSE,
                        MUIA_Text_PreParse, "\33c",
                        TAG_END),
                    TAG_END),
                TAG_END),
            /* Top pager. A page group can be no taller than the least tall
               of its pages can be (MUI 3.8 and Zune alike), so every page can
               stretch, its contents between spaces, for the file list's page
               to have the room (IGPagerWeight). */
            MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
            MUIA_Group_Child, tp = MUI_NewObject(
                MUIC_Group,
                MUIA_Group_PageMode, TRUE,
                /* Page 0 - P_WELCOME */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Group,
                        MUIA_Group_Horiz, TRUE,
                        MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                        // The user levels: all three, or from 'average'
                        // on (IGWelcome).
                        MUIA_Group_Child, lv = MUI_NewObject(
                            MUIC_Group,
                            MUIA_Group_PageMode, TRUE,
                            MUIA_Group_Child, ul = (Object *) MUI_NewObject(
                                MUIC_Radio,
                                MUIA_Radio_Entries, lev,
                                TAG_END),
                            MUIA_Group_Child, el = (Object *) MUI_NewObject(
                                MUIC_Radio,
                                MUIA_Radio_Entries, lev + 1,
                                TAG_END),
                            TAG_END),
                        MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    TAG_END),
                /* Page 1 - P_COPYFILES */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    MUIA_Group_Child, fp = MUI_NewObject(
                        MUIC_Gauge,
                        MUIA_Frame, MUIV_Frame_Gauge,
                        MUIA_ShowMe, TRUE,
                        MUIA_Gauge_Horiz, TRUE,
                        MUIA_Gauge_InfoText, "-",
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    TAG_END),
                /* Page 2 - P_FILEDEST */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    // Always shown: the page is used for this list only, and
                    // only with files in it. Hidden until the first file was
                    // added, it stayed at no size on Zune, a dot in an empty
                    // page (AROS x86_64, MUI-Vim at Expert, 2026-12-27).
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Listview,
                        MUIA_Listview_Input, FALSE,
                        MUIA_Listview_List, ls = NewObject(
                            IGTickClass->mcc_Class, NULL,
                            MUIA_Frame, MUIV_Frame_InputList,
                            MUIA_Background, MUII_ListBack,
                            TAG_END),
                        TAG_END),
                    TAG_END),
                /* Page 3 - P_PRETEND_LOG */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Group,
                        MUIA_Group_Horiz, TRUE,
                        MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                        MUIA_Group_Child, pr = (Object *) MUI_NewObject(
                            MUIC_Radio,
                            MUIA_Radio_Entries, pre,
                            TAG_END),
                        MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                        MUIA_Group_Child, lg = (Object *) MUI_NewObject(
                            MUIC_Radio,
                            MUIA_Radio_Entries, log,
                            TAG_END),
                        MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    TAG_END),
                /* Page 4 - P_MESSAGE */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    // At its smallest, for the spaces around it to centre it.
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Group,
                        MUIA_Group_Horiz, TRUE,
                        MUIA_VertWeight, 0,
                        MUIA_Group_Child, el0 = (Object *) MUI_MakeObject(
                            MUIO_HSpace, 0),
                        // The radio buttons and checkboxes of (askchoice) and
                        // (askoptions) go below this, which holds the group
                        // open while empty and doesn't stretch.
                        MUIA_Group_Child, em = (Object *) MUI_NewObject(
                            MUIC_Group,
                            MUIA_Group_Child, (Object *) MUI_NewObject(
                                MUIC_Rectangle,
                                MUIA_HorizWeight, 0,
                                MUIA_VertWeight, 0,
                                TAG_END),
                            TAG_END),
                        MUIA_Group_Child, el1 = (Object *) MUI_MakeObject(
                            MUIO_HSpace, 0),
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    TAG_END),
                /* Page 5 - P_STRING */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    MUIA_Group_Child, st = (Object *) MUI_NewObject(
                        MUIC_String,
                        MUIA_Frame, MUIV_Frame_String,
                        MUIA_String_MaxLen, BUFSIZ,
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    TAG_END),
                /* Page 6 - P_NUMBER */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    MUIA_Group_Child, nm = (Object *) MUI_NewObject(
                        MUIC_Slider,
                        MUIA_Slider_Horiz, TRUE,
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    TAG_END),
                /* Page 7 - P_ASKFILE */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    // The file or drawer gadget of ASKFILE / ASKDIR goes in
                    // this, beside a space with no height that can be as wide
                    // as the window. Empty, the group could be no wider than
                    // nothing, and a page group no wider than the least wide
                    // of its pages can be (MUI 3.8 and Zune alike): every
                    // page was as narrow as the widest page had to be, with
                    // window grey left and right of it (#411: 41 px each side
                    // of ASKOPTIONS' columns on 3.9, 32 of the file list).
                    MUIA_Group_Child, af = MUI_NewObject(
                        MUIC_Group,
                        MUIA_VertWeight, 0,
                        MUIA_Group_Spacing, 0,
                        MUIA_Group_Child, MUI_NewObject(
                            MUIC_Rectangle,
                            MUIA_VertWeight, 0,
                            TAG_END),
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
                    TAG_END),
                /* Page 8 - P_QUESTION, nothing but the text (h_close). A
                   space that can grow both ways: a page that can't be wide
                   keeps the others from being wide (P_ASKFILE). */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Child, MUI_NewObject(MUIC_Rectangle, TAG_END),
                    TAG_END),
                TAG_END),
            /* Bottom pager */
            MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_VSpace, 0),
            MUIA_Group_Child, bp = MUI_NewObject(
                MUIC_Group,
                MUIA_Group_PageMode, TRUE,
                /* Page 0 - B_PROCEED_ABORT */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Horiz, TRUE,
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_Proceed,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_PRCD),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                    MUIA_Group_Child, ab = MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_Abort,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_ABRT),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    TAG_END),
                /* Page 1 - B_YES_NO_ABORT */
                MUIA_Group_Child, yn = MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Horiz, TRUE,
                    MUIA_Group_Child, ys = (Object *) MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_Yes,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_AYES),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, no = (Object *) MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_No,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_NONO),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, ya = (Object *) MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_AbortYes,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_ABRT),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    TAG_END),
                /* Page 2 - B_ABORT */
                MUIA_Group_Child, (Object *) MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Horiz, TRUE,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                    MUIA_Group_Child, ao = MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_AbortOnly,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_ABRT),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                    TAG_END),
                /* Page 3 - B_PROCEED_SKIP_ABORT */
                MUIA_Group_Child, (Object *) MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Horiz, TRUE,
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_ProceedRun,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_PRCD),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_SkipRun,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_SKIP),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, ar = MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_AbortRun,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_ABRT),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    TAG_END),
                /* Page 4 - B_OK */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Horiz, TRUE,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_Ok,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_OKEY),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                    TAG_END),
                /* Page 5 - B_NONE */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Horiz, TRUE,
                    MUIA_Group_Child, (Object *) MUI_MakeObject(MUIO_HSpace, 0),
                    TAG_END),
                /* Page 6 - B_YES_NO, to abort or not (h_close) */
                MUIA_Group_Child, MUI_NewObject(
                    MUIC_Group,
                    MUIA_Group_Horiz, TRUE,
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_CloseYes,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_AYES),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    MUIA_Group_Child, MUI_NewObject(
                        MUIC_Text,
                        MUIA_UserData, MUIV_IG_CloseNo,
                        MUIA_Frame, MUIV_Frame_Button,
                        MUIA_Text_Contents, tr(S_NONO),
                        MUIA_Text_PreParse, "\33c",
                        MUIA_InputMode, MUIV_InputMode_RelVerify,
                        MUIA_Background, MUII_ButtonBack,
                        TAG_END),
                    TAG_END),
                TAG_END),
            TAG_END),
        TAG_END
    );
#else
    obj = (Object *) DoSuperNew
    (
        cls, obj,
        MUIA_Window_Title, IGTitle(),
        MUIA_Window_AppWindow, TRUE,
        MUIA_Window_ID, MAKE_ID('W','D','L','A'),
        wxs ? MUIA_Window_LeftEdge : TAG_IGNORE, wxp,
        wxs ? MUIA_Window_TopEdge : TAG_IGNORE, wyp,
        wxs ? MUIA_Window_Width : TAG_IGNORE, wxs,
        wxs ? MUIA_Window_Height : TAG_IGNORE, wys,
        MUIA_Window_Menustrip, mn,
        MUIA_Window_DisableKeys, MUIKEYF_WINDOW_CLOSE,
        scr ? MUIA_Window_Screen : TAG_IGNORE, scr,
        TAG_END
    );
#endif /* !__VBCC__ */

    // Initialize the rest if the parent is OK.
    if(obj)
    {
        struct IGData *my = INST_DATA(cls, obj);

        // Backdrop.
        my->Scr = scr;
        my->Win = win;

        // No page is up yet, for the ARexx port.
        my->PageKind = h_page_none;

        // The width to widen the window to once it's open.
        my->Keep = kp;
        my->Want = wxs;

        // Save widgets.
        if(el && ul && fp && pr && st && nm && bp && em && tx &&
           ls && lg && tp && af && ys && no && ab && ao && ar && yn &&
           tl && tv && tt && mn && ma && mm && mq && ms)
        {
            my->MenuAbout = ma;
            my->MenuMUI = ms;
            my->MenuAboutMUI = mm;
            my->MenuQuit = mq;
            my->ExpertLevel = el;
            my->Levels = lv;
            my->AbortOnly = ao;
            my->UserLevel = ul;
            my->Progress = fp;
            my->AbortRun = ar;
            my->AbortYes = ya;
            my->Pretend = pr;
            my->String = st;
            my->Number = nm;
            my->Bottom = bp;
            my->Empty = em;
            my->Around[0] = el0;
            my->Around[1] = el1;
            my->Abort = ab;
            my->Text = tx;
            my->Tall = tl;
            my->TallVirt = tv;
            my->TallText = tt;
            my->List = ls;
            my->Log = lg;
            my->Top = tp;
            my->PagerWeight = 100;
            my->Ask = af;
            my->Yes = ys;
            my->No = no;
            my->YesNo = yn;
        }
        else
        {
            // Forgot something.
            MUI_DisposeObject(obj);
            GERR(tr(S_UNER));
            obj = NULL;
        }
    }

    // Done.
    return (IPTR) obj;
}

//------------------------------------------------------------------------------
// IGSetup - Overloading MUIM_Setup
// Input:    See MUI docs
// Return:   See MUI docs
//------------------------------------------------------------------------------
MUIDSP IGSetup(Class *cls, Object *obj, struct MUI_RenderInfo *msg)
{
    // Let our parent set itself up first
    if(!DoSuperMethodA (cls, obj, (Msg) msg))
    {
        GERR(tr(S_STFL));
        return FALSE;
    }

    // Nothing to do.
    return TRUE;
}

//------------------------------------------------------------------------------
// IGDispose - Overloading OM_DISPOSE
// Input:      See BOOPSI docs
// Return:     See BOOPSI docs
//------------------------------------------------------------------------------
MUIDSP IGDispose (Class *cls, Object *obj, Msg msg)
{
    struct IGData *my = INST_DATA(cls, obj);

    // Close backdrop window, and forget what (effect) left on it and the
    // picture that (backdrop) put there.
    free(my->FxOn);

    if(my->Back)
    {
        DisposeDTObject(my->Back);
    }

    // The last ITEMS answer of the ARexx port, and the values that SET
    // replaced.
    free(my->ItemsBuf);

    for(size_t i = 0; i < my->Olds; i++)
    {
        del(my->Old[i]);
    }

    free(my->Old);

    if(my->Win)
    {
        CloseWindow(my->Win);
    }

    return DoSuperMethodA(cls, obj, msg);
}

//------------------------------------------------------------------------------
// IGCleanup - Overloading MUIM_Cleanup
// Input:      See MUI docs
// Return:     See MUI docs
//------------------------------------------------------------------------------
MUIDSP IGCleanup (Class *cls, Object *obj, Msg msg)
{
    return (IPTR) DoSuperMethodA(cls, obj, (Msg) msg);
}

//------------------------------------------------------------------------------
// IGKeepDispatch - The dispatcher of the space that keeps the width of the
//                  window's contents (see CLASS_DEF(IGKeep)).
// Input:           Pass through
// Return:          Pass through
//------------------------------------------------------------------------------
DISPATCH(IGKeep)
{
    DISPATCH_HEAD;
    IPTR ret = DoSuperMethodA(cls, obj, msg);
    struct IGKeepData *my = INST_DATA(cls, obj);

    switch(msg->MethodID)
    {
        // A new screen, font or window: start from what the pages need.
        case MUIM_Setup:
            my->Width = 0;
            my->Shown = FALSE;
            break;

        case MUIM_Show:
            my->Shown = TRUE;
            break;

        // Asked before a new layout: the width it has until then, that of
        // the contents (it can be as wide as the group), is the least it
        // takes. The height is a Rectangle's, as before.
        case MUIM_AskMinMax:
        {
            struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *) msg)->MinMaxInfo;

            if(my->Shown && _mwidth(obj) > my->Width)
            {
                my->Width = (WORD) _mwidth(obj);
            }

            mm->MinWidth = mm->DefWidth = my->Width > my->Least ?
                                          my->Width : my->Least;
            mm->MaxWidth = MUI_MAXMAX;
            break;
        }

        default:
            break;
    }

    return ret;
}

//------------------------------------------------------------------------------
// IGTallDispatch - The dispatcher of the box that scrolls a text too tall for
//                  the screen (see CLASS_DEF(IGTall)).
// Input:           Pass through
// Return:          Pass through
//------------------------------------------------------------------------------
DISPATCH(IGTall)
{
    DISPATCH_HEAD;
    IPTR ret = DoSuperMethodA(cls, obj, msg);

    // As tall as it was told: the room the screen has for the text. A
    // Scrollgroup asks for a few lines only.
    if(msg->MethodID == MUIM_AskMinMax)
    {
        const struct IGTallData *my = INST_DATA(cls, obj);
        struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *) msg)->MinMaxInfo;

        if(mm->MinHeight < my->Least)
        {
            mm->MinHeight = my->Least;
        }

        if(mm->DefHeight < mm->MinHeight)
        {
            mm->DefHeight = mm->MinHeight;
        }

        if(mm->MaxHeight < mm->DefHeight)
        {
            mm->MaxHeight = mm->DefHeight;
        }
    }

    return ret;
}

//------------------------------------------------------------------------------
// The hooks of IGTick's entries, called as dispatchers are: the hook in a0,
// the object in a2, the message in a1.
//------------------------------------------------------------------------------
#ifdef __MORPHOS__
# define TICK_HOOK(F) \
  static IPTR F(void); \
  static const struct EmulLibEntry F ## _gate = \
  { TRAP_LIB, 0, (void (*) (void)) F }
# define TICK_ENTRY(F) ((HOOKFUNC) &F ## _gate)
#else
# define TICK_HOOK(F) static IPTR F(DISPATCH_ARGS)
# define TICK_ENTRY(F) ((HOOKFUNC) F)
#endif

TICK_HOOK(h_tick_make);
TICK_HOOK(h_tick_kill);
TICK_HOOK(h_tick_show);

//------------------------------------------------------------------------------
// h_tick_make - [PRIVATE] An entry of IGTick, ticked, from a name.
// Input:        The pool in a2, the name in a1.
// Return:       The entry, or NULL if out of memory.
//------------------------------------------------------------------------------
// cppcheck-suppress constParameterCallback
static IPTR h_tick_make(DISPATCH_ARGS)
{
    DISPATCH_HEAD;
    const char *name = (const char *) msg;
    ULONG size = sizeof(struct IGTickEntry) + strlen(name ? name : "") + 1;
    struct IGTickEntry *ent = AllocPooled((APTR) obj, size);

    (void) cls;

    if(ent)
    {
        ent->Size = size;
        ent->On = TRUE;
        strcpy(ent->Name, name ? name : "");
    }

    return (IPTR) ent;
}

//------------------------------------------------------------------------------
// h_tick_kill - [PRIVATE] Free an entry of IGTick.
// Input:        The pool in a2, the entry in a1.
// Return:       0
//------------------------------------------------------------------------------
// cppcheck-suppress constParameterCallback
static IPTR h_tick_kill(DISPATCH_ARGS)
{
    DISPATCH_HEAD;
    struct IGTickEntry *ent = (struct IGTickEntry *) msg;

    (void) cls;

    if(ent)
    {
        FreePooled((APTR) obj, ent, ent->Size);
    }

    return 0;
}

//------------------------------------------------------------------------------
// h_tick_show - [PRIVATE] The line of an entry of IGTick: its checkbox, as
//               an image of the list (MUIM_List_CreateImage), and its name.
// Input:        The hook in a0, its data the class data; the columns in a2,
//               the entry in a1 (NULL for a title, which there is none of).
// Return:       0
//------------------------------------------------------------------------------
// cppcheck-suppress constParameterCallback
static IPTR h_tick_show(DISPATCH_ARGS)
{
    DISPATCH_HEAD;
    struct IGTickData *my = ((struct Hook *) cls)->h_Data;
    const struct IGTickEntry *ent = (const struct IGTickEntry *) msg;
    char **col = (char **) obj;

    if(!ent)
    {
        col[0] = "";
        return 0;
    }

    APTR img = my->Img[ent->On ? 1 : 0];

    if(img)
    {
        snprintf(my->Line, sizeof(my->Line), "\033O[%08lx] %s",
                 (unsigned long) (IPTR) img, ent->Name);
        col[0] = my->Line;
    }
    else
    {
        col[0] = (char *) ent->Name;
    }

    return 0;
}

//------------------------------------------------------------------------------
// h_tick_click - [PRIVATE] Tick or untick the entry clicked on, if a click.
// Input:        Class *cls:             IGTick.
//               Object *obj:            The list.
//               struct IntuiMessage *im: The input.
// Return:       bool:                   'true' if it was taken.
//------------------------------------------------------------------------------
static bool h_tick_click(Class *cls, Object *obj, const struct IntuiMessage *im)
{
    struct IGTickData *my = INST_DATA(cls, obj);
    struct MUI_List_TestPos_Result pos = { 0 };
    struct IGTickEntry *ent = NULL;

    if(!im || im->Class != IDCMP_MOUSEBUTTONS || im->Code != SELECTDOWN ||
       im->MouseX < _mleft(obj) || im->MouseX > _mright(obj) ||
       im->MouseY < _mtop(obj) || im->MouseY > _mbottom(obj))
    {
        return false;
    }

    // Once per click, if it comes twice: from this handler and the list's.
    if(im->Seconds == my->Sec && im->Micros == my->Mic)
    {
        return true;
    }

    my->Sec = im->Seconds;
    my->Mic = im->Micros;

    pos.entry = -1;
    DoMethod(obj, MUIM_List_TestPos, im->MouseX, im->MouseY, &pos);

    if(pos.entry < 0)
    {
        return false;
    }

    DoMethod(obj, MUIM_List_GetEntry, pos.entry, &ent);

    if(ent)
    {
        ent->On = !ent->On;
        DoMethod(obj, MUIM_List_Redraw, pos.entry);
    }

    return true;
}

//------------------------------------------------------------------------------
// IGTickDispatch - The dispatcher of the (confirm) file list (see
//                  CLASS_DEF(IGTick)).
// Input:           Pass through
// Return:          Pass through
//------------------------------------------------------------------------------
DISPATCH(IGTick)
{
    DISPATCH_HEAD;

    switch(msg->MethodID)
    {
        case OM_NEW:
        {
            Object *box[2] = { NULL, NULL };

            for(int i = 0; i < 2; i++)
            {
                box[i] = MUI_NewObject(
                    MUIC_Image,
                    MUIA_Frame, MUIV_Frame_ImageButton,
                    MUIA_Image_Spec, MUII_CheckMark,
                    MUIA_Background, MUII_ButtonBack,
                    MUIA_ShowSelState, FALSE,
                    MUIA_Selected, i ? TRUE : FALSE,
                    TAG_END);
            }

            obj = (Object *) DoSuperMethodA(cls, obj, msg);

            if(!obj)
            {
                for(int i = 0; i < 2; i++)
                {
                    if(box[i])
                    {
                        MUI_DisposeObject(box[i]);
                    }
                }

                return 0;
            }

            struct IGTickData *my = INST_DATA(cls, obj);
            memset(my, 0, sizeof(*my));
            my->Box[0] = box[0];
            my->Box[1] = box[1];
            my->Make.h_Entry = TICK_ENTRY(h_tick_make);
            my->Kill.h_Entry = TICK_ENTRY(h_tick_kill);
            my->Show.h_Entry = TICK_ENTRY(h_tick_show);
            my->Show.h_Data = my;

            SetAttrs(obj,
                     MUIA_List_ConstructHook, &my->Make,
                     MUIA_List_DestructHook, &my->Kill,
                     MUIA_List_DisplayHook, &my->Show,
                     TAG_END);

            return (IPTR) obj;
        }

        case OM_DISPOSE:
        {
            struct IGTickData *my = INST_DATA(cls, obj);

            // The entries go first, then the boxes they show.
            DoMethod(obj, MUIM_List_Clear);

            for(int i = 0; i < 2; i++)
            {
                if(my->Box[i])
                {
                    MUI_DisposeObject(my->Box[i]);
                }
            }

            break;
        }

        case MUIM_Setup:
        {
            struct IGTickData *my = INST_DATA(cls, obj);

            if(!DoSuperMethodA(cls, obj, msg))
            {
                return FALSE;
            }

            for(int i = 0; i < 2; i++)
            {
                my->Img[i] = my->Box[i] ? (APTR) DoMethod(obj,
                    MUIM_List_CreateImage, my->Box[i], 0) : NULL;
            }

            return TRUE;
        }

        case MUIM_Show:
        {
            struct IGTickData *my = INST_DATA(cls, obj);

            if(!DoSuperMethodA(cls, obj, msg))
            {
                return FALSE;
            }

            if(!my->Added)
            {
                my->Click.ehn_Priority = 0;
                my->Click.ehn_Flags = 0;
                my->Click.ehn_Object = obj;
                my->Click.ehn_Class = cls;
                my->Click.ehn_Events = IDCMP_MOUSEBUTTONS;
                DoMethod(_win(obj), MUIM_Window_AddEventHandler, &my->Click);
                my->Added = TRUE;
            }

            return TRUE;
        }

        case MUIM_Hide:
        {
            struct IGTickData *my = INST_DATA(cls, obj);

            if(my->Added)
            {
                DoMethod(_win(obj), MUIM_Window_RemEventHandler, &my->Click);
                my->Added = FALSE;
            }

            break;
        }

        case MUIM_Cleanup:
        {
            struct IGTickData *my = INST_DATA(cls, obj);

            for(int i = 0; i < 2; i++)
            {
                if(my->Img[i])
                {
                    DoMethod(obj, MUIM_List_DeleteImage, my->Img[i]);
                    my->Img[i] = NULL;
                }
            }

            break;
        }

        case MUIM_HandleEvent:
            if(h_tick_click(cls, obj, ((struct MUIP_HandleEvent *) msg)->imsg))
            {
                return MUI_EventHandlerRC_Eat;
            }
            break;

        default:
            break;
    }

    return DoSuperMethodA(cls, obj, msg);
}

//------------------------------------------------------------------------------
// Name:        h_scroll_update
// Description: IGScroll's OM_SET and OM_UPDATE, as 44.10's model: take the
//              tops, visibles and totals given, step a top for an arrow, keep
//              each top within what there is to show, then tell the members
//              what changed, or everything once the object's layout is done
//              (DTA_Sync). The object's DTA_Busy, DTA_Sync and DTA_Title go on
//              to the window's port.
// Input:       Class *cls:             IGScroll.
//              Object *obj:            The model.
//              struct opUpdate *msg:   OM_SET or OM_UPDATE.
// Return:      IPTR:                   0
//------------------------------------------------------------------------------
static IPTR h_scroll_update(Class *cls, Object *obj, struct opUpdate *msg)
{
    static const Tag tid[6] =
    {
        DTA_TopVert, DTA_VisibleVert, DTA_TotalVert,
        DTA_TopHoriz, DTA_VisibleHoriz, DTA_TotalHoriz
    };

    struct IGScrollData *my = INST_DATA(cls, obj);
    struct TagItem *tgs = msg->opu_AttrList, *tag, prt[4], out[7];
    size_t np = 0, no = 0;
    BOOL all = FALSE;
    LONG old[6];

    memcpy(old, my->Val, sizeof(old));

    while((tag = NextTagItem(&tgs)) != NULL)
    {
        switch(tag->ti_Tag)
        {
            case IGA_Scroll_Up:
                my->Val[0]--;
                break;

            case IGA_Scroll_Down:
                my->Val[0]++;
                break;

            case IGA_Scroll_Left:
                my->Val[3]--;
                break;

            case IGA_Scroll_Right:
                my->Val[3]++;
                break;

            case DTA_Sync:
            case DTA_Busy:
            case DTA_Title:
                all = all || tag->ti_Tag == DTA_Sync;

                if(np < 3)
                {
                    prt[np++] = *tag;
                }
                break;

            default:
                for(size_t i = 0; i < 6; i++)
                {
                    if(tag->ti_Tag == tid[i])
                    {
                        my->Val[i] = (LONG) tag->ti_Data;
                    }
                }
                break;
        }
    }

    // A top within 0 .. total - visible.
    for(size_t i = 0; i < 6; i += 3)
    {
        if(my->Val[i] > my->Val[i + 2] - my->Val[i + 1])
        {
            my->Val[i] = my->Val[i + 2] - my->Val[i + 1];
        }

        if(my->Val[i] < 0)
        {
            my->Val[i] = 0;
        }
    }

    // Dragging a knob is interim, as it was.
    ULONG flg = msg->MethodID == OM_UPDATE ?
                (msg->opu_Flags & OPUF_INTERIM) : 0;

    for(size_t i = 0; i < 6; i++)
    {
        if(all || my->Val[i] != old[i])
        {
            out[no].ti_Tag = tid[i];
            out[no++].ti_Data = (IPTR) my->Val[i];
        }
    }

    if(no)
    {
        out[no].ti_Tag = TAG_DONE;
        out[no].ti_Data = 0;

        struct opUpdate opu = { OM_NOTIFY, out, msg->opu_GInfo, flg };
        DoMethodA(obj, (Msg) &opu);
    }

    if(np)
    {
        prt[np].ti_Tag = TAG_DONE;
        prt[np].ti_Data = 0;

        struct opUpdate opu = { OM_UPDATE, prt, msg->opu_GInfo, flg };
        DoMethodA(my->Port, (Msg) &opu);
    }

    return 0;
}

//------------------------------------------------------------------------------
// IGScrollDispatch - The dispatcher of the media windows' scrollers' model
//                    (see BOOPSI_DEF(IGScroll)), a modelclass.
// Input:             Pass through
// Return:            Pass through
//------------------------------------------------------------------------------
DISPATCH(IGScroll)
{
    DISPATCH_HEAD;

    switch(msg->MethodID)
    {
        case OM_NEW:
        {
            Object *nob = (Object *) DoSuperMethodA(cls, obj, msg);

            if(nob)
            {
                struct IGScrollData *my = INST_DATA(cls, nob);
                struct TagItem pot[] =
                {
                    { ICA_TARGET, (IPTR) ICTARGET_IDCMP },
                    { TAG_DONE, 0 }
                };

                memset(my->Val, 0, sizeof(my->Val));
                my->Port = NewObjectA(NULL, (STRPTR) ICCLASS, pot);

                if(!my->Port)
                {
                    struct opSet dsp = { OM_DISPOSE, NULL, NULL };
                    DoSuperMethodA(cls, nob, (Msg) &dsp);
                    nob = NULL;
                }
            }

            return (IPTR) nob;
        }

        case OM_DISPOSE:
        {
            struct IGScrollData *my = INST_DATA(cls, obj);

            if(my->Port)
            {
                DisposeObject(my->Port);
            }
            break;
        }

        // Not while it tells its members, one of which leads back here.
        case OM_SET:
        case OM_UPDATE:
            return DoMethod(obj, ICM_CHECKLOOP) ? 0 :
                   h_scroll_update(cls, obj, (struct opUpdate *) msg);

        default:
            break;
    }

    return DoSuperMethodA(cls, obj, msg);
}

//------------------------------------------------------------------------------
// IGDispatch - MUI custom class dispatcher
// Input:       Pass through
// Return:      Pass through
//------------------------------------------------------------------------------
DISPATCH(IG)
{
    DISPATCH_HEAD;
    h_page_t old;

    // Dispatch according to MethodID
    switch (msg->MethodID)
    {
        case OM_NEW:
            return IGNew (cls, obj, (struct opSet *) msg);

        case MUIM_Setup:
            return IGSetup (cls, obj, (struct MUI_RenderInfo *) msg);

        case OM_DISPOSE:
            return IGDispose (cls, obj, msg);

        case MUIM_Cleanup:
            return IGCleanup (cls, obj, msg);

        case MUIM_IG_Init:
            return IGInit(cls, obj);

        case MUIM_IG_About:
            return IGAbout(cls, obj);

        case MUIM_IG_GetCustomScreen:
            return IGGetCustomScreen(cls, obj);

        case MUIM_IG_GetScreenProp:
            return IGGetScreenProp(cls, obj,
                                  (struct MUIP_IG_GetScreenProp *) msg);

        case MUIM_IG_GetWindowProp:
            return IGGetWindowProp(cls, obj,
                                  (struct MUIP_IG_GetWindowProp *) msg);

        case MUIM_IG_Welcome:
            old = IGPageBegin(cls, obj, "WELCOME", NULL);
            return IGPageEnd(cls, obj, old, IGWelcome(cls, obj, (struct MUIP_IG_Welcome *) msg));

        case MUIM_IG_AskFile:
            old = IGPageBegin(cls, obj, ((struct MUIP_IG_AskFile *) msg)->Dir ?
                              "ASKDIR" : "ASKFILE", NULL);
            return IGPageEnd(cls, obj, old, IGAskFile(cls, obj, (struct MUIP_IG_AskFile *)
                             msg));

        case MUIM_IG_PageSet:
            return IGPageSet(cls, obj, (struct MUIP_IG_PageSet *) msg);

        case MUIM_IG_CopyFilesStart:
            // Up until MUIM_IG_CopyFilesEnd, the copying included.
            (void) IGPageBegin(cls, obj, "COPYFILES", NULL);
            return IGCopyFilesStart(cls, obj, (struct MUIP_IG_CopyFilesStart *) msg);

        case MUIM_IG_CopyFilesSetCur:
            return IGCopyFilesSetCur(cls, obj, (struct MUIP_IG_CopyFilesSetCur *) msg);

        case MUIM_IG_CopyFilesEnd:
            old.kind = h_page_none;
            old.text = NULL;
            old.items = NULL;
            return IGPageEnd(cls, obj, old, IGCopyFilesEnd(cls, obj));

        case MUIM_IG_CopyFilesAdd:
            return IGCopyFilesAdd(cls, obj, (struct MUIP_IG_CopyFilesAdd *) msg);

        case MUIM_IG_Exit:
            return IGExit(cls, obj, (struct MUIP_IG_Exit *) msg);

        case MUIM_IG_Message:
            old = IGPageBegin(cls, obj, "MESSAGE", NULL);
            return IGPageEnd(cls, obj, old, IGMessage(cls, obj, (struct MUIP_IG_Message *) msg));

        case MUIM_IG_Finish:
            old = IGPageBegin(cls, obj, "FINISH", NULL);
            return IGPageEnd(cls, obj, old, IGFinish(cls, obj, (struct MUIP_IG_Finish *) msg));

        case MUIM_IG_Working:
            old = IGPageBegin(cls, obj, "WORKING", NULL);
            return IGPageEnd(cls, obj, old, IGWorking(cls, obj, (struct MUIP_IG_Working *) msg));

        case MUIM_IG_Effect:
            return IGEffect(cls, obj, (struct MUIP_IG_Effect *) msg);

        case MUIM_IG_Backdrop:
            return IGBackdrop(cls, obj, (struct MUIP_IG_Backdrop *) msg);

        case MUIM_IG_CloseMedia:
            return IGCloseMedia(cls, obj, (struct MUIP_IG_CloseMedia *) msg);

        case MUIM_IG_SetMedia:
            return IGSetMedia(cls, obj, (struct MUIP_IG_SetMedia *) msg);

        case MUIM_IG_ShowMedia:
            return IGShowMedia(cls, obj, (struct MUIP_IG_ShowMedia *) msg);

        case MUIM_IG_ShowPicture:
            return IGShowPicture(cls, obj, (struct MUIP_IG_ShowPicture *) msg);

        case MUIM_IG_MediaInput:
            return IGMediaInput(cls, obj);

        case MUIM_IG_ChoicePick:
            return IGChoicePick(cls, obj, (struct MUIP_IG_ChoicePick *) msg);

        case MUIM_IG_CloseAllMedia:
            return IGCloseAllMedia(cls, obj);

        case MUIM_IG_Abort:
            old = IGPageBegin(cls, obj, "ABORT", NULL);
            return IGPageEnd(cls, obj, old, IGAbort(cls, obj, (struct MUIP_IG_Abort *) msg));

        case MUIM_IG_Radio:
            old = IGPageBegin(cls, obj, "ASKCHOICE", (const char *const *)
                              ((struct MUIP_IG_Radio *) msg)->Names);
            return IGPageEnd(cls, obj, old, IGRadio(cls, obj, (struct MUIP_IG_Radio *) msg));

        case MUIM_IG_Bool:
        {
            // The page's items until IGPageEnd puts back the last page's.
            const char *yesno[] =
            {
                (const char *) ((struct MUIP_IG_Bool *) msg)->Yes,
                (const char *) ((struct MUIP_IG_Bool *) msg)->No,
                NULL
            };

            old = IGPageBegin(cls, obj, "ASKBOOL", yesno);
            return IGPageEnd(cls, obj, old, IGBool(cls, obj, (struct MUIP_IG_Bool *) msg));
        }

        case MUIM_IG_String:
            old = IGPageBegin(cls, obj, "ASKSTRING", NULL);
            return IGPageEnd(cls, obj, old, IGString(cls, obj, (struct MUIP_IG_String *) msg));

        case MUIM_IG_Number:
            old = IGPageBegin(cls, obj, "ASKNUMBER", NULL);
            return IGPageEnd(cls, obj, old, IGNumber(cls, obj, (struct MUIP_IG_Number *) msg));

        case MUIM_IG_CheckBoxes:
            old = IGPageBegin(cls, obj, "ASKOPTIONS", (const char *const *)
                              ((struct MUIP_IG_CheckBoxes *) msg)->Names);
            return IGPageEnd(cls, obj, old, IGCheckBoxes(cls, obj, (struct MUIP_IG_CheckBoxes *) msg));

        case MUIM_IG_Complete:
            return IGComplete(cls, obj, (struct MUIP_IG_Complete *) msg);

        case MUIM_IG_Ticker:
            return DoMethod(_app(obj), MUIM_Application_ReturnID, MUIV_IG_Tick);

        case MUIM_IG_Confirm:
            old = IGPageBegin(cls, obj, "CONFIRM", NULL);
            return IGPageEnd(cls, obj, old, IGConfirm(cls, obj, (struct MUIP_IG_Confirm *) msg));
    }

    // Unknown method, promote to parent.
    return DoSuperMethodA (cls, obj, msg);
}
#endif /* defined(AMIGA) && !defined(LG_TEST) */


//.   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .
//. . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . .
//::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+*****************************************************************************
//##############################################################################
//##############################################################################
//+*****************************************************************************
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::
//..............................................................................
//. . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . . .
//.   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .
//
// The gui_* functions below serve as glue between the ui_* functions (ui.c)
// and the Amiga specific Zune / MUI parts.

// Amiga style version string.
static char version[] __attribute__((used)) = VERSION_STRING;

#if defined(AMIGA) && !defined(LG_TEST)
//------------------------------------------------------------------------------
// Name:        h_main_widen
// Description: Make the open installer window as wide as 44.10's (see
//              h_main_geometry). MUI doesn't open a window wider than its
//              narrowest member allows, so the width given was cut to that
//              of the contents. With the window open, the borders and
//              spacing are known: IGKeep, as wide as the contents, is told
//              the width that makes the window 44.10's, and the window is
//              laid out again. The window grows to the right, its top left
//              corner where it is.
// Input:       Object *obj:    The window.
// Return:      -
//------------------------------------------------------------------------------
static void h_main_widen(Object *obj)
{
    struct IGData *my = INST_DATA(IGClass->mcc_Class, obj);
    struct Window *win = NULL;
    IPTR root = 0;

    get(obj, MUIA_Window_Window, &win);

    if(!win || !my->Keep)
    {
        return;
    }

    // Not past the right edge of the screen, wherever the window opened (a
    // position snapshot by the user, a narrow screen).
    LONG want = my->Want, room = win->WScreen ?
                win->WScreen->Width - win->LeftEdge : want;
    want = want > room ? room : want;

    if(want <= win->Width)
    {
        return;
    }

    struct IGKeepData *kd = INST_DATA(IGKeepClass->mcc_Class, my->Keep);
    kd->Least = (WORD) (_mwidth(my->Keep) + want - win->Width);

    if(get(obj, MUIA_Window_RootObject, &root) && root &&
       DoMethod((Object *) root, MUIM_Group_InitChange))
    {
        DoMethod((Object *) root, MUIM_Group_ExitChange);
    }
}

// The oldest muimaster.library InstallerLG runs on (MUI 3.8).
#define LG_MUI_VMIN 19

//------------------------------------------------------------------------------
// Name:        h_init_fail
// Description: gui_init helper. Tell why the GUI couldn't start, in the
//              error requester (gui_error(), no script line), as the CBM
//              installer does ("Can't open needed libraries.", 44.10
//              f_19a2e), and on the debug output. Without this the script
//              was skipped without a word (#219).
// Input:       const char *why:    What failed.
//              const char *what:   The library or object, or "".
//              long line:          The line in gui_init() that failed, for
//                                  the debug output (the three classes
//                                  share one message).
// Return:      inp_t:              G_ERR.
//------------------------------------------------------------------------------
static inp_t h_init_fail(const char *why, const char *what, long line)
{
    KPrintF((CONST_STRPTR) "ERR:\t%s%s%s\t(gui_init:%ld)\n", why,
            *what ? ": " : "", what, line);

    gui_error(0, why, what);
    return G_ERR;
}

//------------------------------------------------------------------------------
// InstallerLG's ARexx port, INSTALLERLG.1 (.2 for a second one): the commands
// below, besides MUI's own (QUIT, HIDE, SHOW, INFO, HELP...). MUI answers one
// when InstallerLG is back in its input loop, on a page or between blocks of a
// copy, and replies as soon as its hook returns: no command can wait for the
// next page (issue #252); a client asks PAGE until its number has grown.
//------------------------------------------------------------------------------
enum { R_PAGE, R_TEXT, R_SCRIPT, R_APPNAME, R_ITEMS, R_GET, R_SET, R_PROCEED,
       R_SKIP, R_BACK, R_ABORT, R_ANSWER, R_LAST };

#ifdef __MORPHOS__
static IPTR h_rexx(void);
static const struct EmulLibEntry h_rexx_gate =
{ TRAP_LIB, 0, (void (*) (void)) h_rexx };
# define H_REXX ((HOOKFUNC) &h_rexx_gate)
#else
# define H_REXX ((HOOKFUNC) h_rexx)
#endif

//------------------------------------------------------------------------------
// h_rexx_var - [PRIVATE] The value of one of the script's variables, for the
//              ARexx port. Unlike get_str(), never an error, and the order of
//              the symbols stays as it is, since the script is in the middle
//              of a statement.
// Input:       my - The window's data.
//              name - The variable.
//              buf, len - For a number.
// Return:      The value, a number as a string, or NULL if there is no such
//              variable or it has no value.
//------------------------------------------------------------------------------
static const char *h_rexx_var(const struct IGData *my, const char *name,
                              char *buf, size_t len)
{
    entry_p contxt = global(my->Script);

    for(entry_p *sym = contxt ? contxt->symbols : NULL; sym && exists(*sym);
        sym++)
    {
        const struct entry_s *val = (*sym)->resolved;

        if((*sym)->type != SYMBOL || strcasecmp((*sym)->name, name) || !val)
        {
            continue;
        }

        if(val->type == STRING)
        {
            return val->name;
        }

        if(val->type == NUMBER)
        {
            (void) snprintf(buf, len, "%d", (int) val->id);
            return buf;
        }

        break;
    }

    return NULL;
}

//------------------------------------------------------------------------------
// h_rexx_set - [PRIVATE] Give one of the script's variables a new value, for
//              SET. The variable must exist: the script sets it first. A
//              whole number is a number unless the variable holds a string;
//              anything else makes it a string, as (set) would. The old value
//              is kept until the window goes, since the statement that waits
//              for the user may have resolved it already.
// Input:       my - The window's data.
//              name - The variable.
//              text - The new value, NULL for "".
// Return:      RC 0; 5 if the script has no such variable; 20 out of memory.
//------------------------------------------------------------------------------
static IPTR h_rexx_set(struct IGData *my, const char *name, const char *text)
{
    entry_p contxt = global(my->Script);
    const char *txt = text ? text : "";

    for(entry_p *sym = contxt ? contxt->symbols : NULL; sym && exists(*sym);
        sym++)
    {
        if((*sym)->type != SYMBOL || strcasecmp((*sym)->name, name))
        {
            continue;
        }

        // Room to keep the old value before anything changes.
        entry_p cur = (*sym)->resolved,
                *old = realloc(my->Old, (my->Olds + 1) * sizeof(entry_p));

        if(!old)
        {
            return 20;
        }

        my->Old = old;

        // A number, or a string.
        char *rest = NULL;
        long num = strtol(txt, &rest, 10);
        bool isnum = *txt && rest && !*rest &&
                     !(cur && cur->type == STRING);
        entry_p val = isnum ? new_number((int32_t) num) :
                      new_string(DBG_ALLOC(strdup(txt)));

        if(!val)
        {
            return 20;
        }

        // Only a value of the symbol's own is kept, never the static end().
        if(cur && cur != end() && cur->parent == *sym)
        {
            cur->parent = NULL;
            my->Old[my->Olds++] = cur;
        }

        val->parent = *sym;
        (*sym)->resolved = val;
        return 0;
    }

    return 5;
}

//------------------------------------------------------------------------------
// h_rexx_items - [PRIVATE] The items of the page that is up, for ITEMS: the
//                choices of an ASKCHOICE or ASKOPTIONS, as they are shown, or
//                the two buttons of an ASKBOOL. One per line. A choice hidden
//                by an empty name isn't there: an ASKCHOICE gets only those
//                shown, an ASKOPTIONS all of them, the hidden ones too.
// Input:         my - The window's data.
// Return:        The items, "" if there are none. Valid until the next call.
//------------------------------------------------------------------------------

static const char *h_rexx_items(struct IGData *my)
{
    size_t len = 1;

    free(my->ItemsBuf);
    my->ItemsBuf = NULL;

    for(const char *const *itm = my->PageItems; itm && *itm; itm++)
    {
        len += strlen(*itm) + 1;
    }

    my->ItemsBuf = calloc(len, 1);

    for(const char *const *itm = my->PageItems; my->ItemsBuf && itm && *itm;
        itm++)
    {
        if(**itm)
        {
            (void) strcat(my->ItemsBuf, *my->ItemsBuf ? "\n" : "");
            (void) strcat(my->ItemsBuf, *itm);
        }
    }

    return my->ItemsBuf ? my->ItemsBuf : "";
}

//------------------------------------------------------------------------------
// h_rexx_ready - [PRIVATE] Is a page waiting for an answer, the one given if
//                one is, with buttons that can be clicked? For the commands
//                that answer it.
// Input:         my - The window's data.
//                num - The page meant, from PAGE, or NULL for the one up.
// Return:        RC 0 if so; 5 when no page waits for an answer (yet), or it
//                isn't page num; 10 when num isn't a number.
//------------------------------------------------------------------------------
static IPTR h_rexx_ready(const struct IGData *my, const char *num)
{
    IPTR off = FALSE;

    if(num)
    {
        char *rest = NULL;
        unsigned long pag = strtoul(num, &rest, 10);

        if(*num < '0' || *num > '9' || *rest)
        {
            return 10;
        }

        if(pag != my->PageNum)
        {
            return 5;
        }
    }

    // A page that waits for an answer, whose buttons can be clicked.
    return !my->WaitRange || (my->Bottom &&
           get(my->Bottom, MUIA_Disabled, &off) && off) ? 5 : 0;
}

//------------------------------------------------------------------------------
// h_rexx_press - [PRIVATE] Press a button of the page that waits for an answer,
//                for PROCEED, SKIP, BACK and ABORT, as a click does: IGWait
//                gets it once the command has its reply. ABORT and BACK are
//                the same button, named by the page.
// Input:         my - The window's data.
//                cmd - R_PROCEED, R_SKIP, R_BACK or R_ABORT.
//                num - The page meant, from PAGE, or NULL for the one up.
// Return:        RC 0; 5 and 10 as h_rexx_ready; 10 when the page has no such
//                button, such as PROCEED on an ASKBOOL page.
//------------------------------------------------------------------------------
static IPTR h_rexx_press(struct IGData *my, IPTR cmd, const char *num)
{
    IPTR rc = h_rexx_ready(my, num);

    if(rc)
    {
        return rc;
    }

    for(IPTR id = my->WaitFirst; id < my->WaitFirst + my->WaitRange; id++)
    {
        Object *but = (Object *) DoMethod(Win, MUIM_FindUData, id);
        const char *txt = NULL;
        IPTR is = 0;

        switch(id)
        {
            case MUIV_IG_Proceed:
            case MUIV_IG_ProceedRun:
            case MUIV_IG_Ok:
                is = R_PROCEED;
                break;

            case MUIV_IG_SkipRun:
                is = R_SKIP;
                break;

            case MUIV_IG_Abort:
            case MUIV_IG_AbortRun:
            case MUIV_IG_AbortYes:
            case MUIV_IG_AbortOnly:
                // 'Abort', or 'Back' where the script can go back.
                is = but && get(but, MUIA_Text_Contents, &txt) && txt &&
                     !strcmp(txt, tr(S_BACK)) ? R_BACK : R_ABORT;
                break;

            default:
                // The ticks of the copying, the two answers of an ASKBOOL.
                continue;
        }

        if(but && is == cmd)
        {
            my->Pressed = id;
            return 0;
        }
    }

    return 10;
}

//------------------------------------------------------------------------------
// h_rexx_number - [PRIVATE] A whole number, for ANSWER.
// Input:          str - The number, a '-' first for one below zero.
//                 val - Out: its value.
// Return:         true, or false if str isn't a number that fits.
//------------------------------------------------------------------------------
static bool h_rexx_number(const char *str, long *val)
{
    const char *dig = str + (*str == '-' ? 1 : 0);
    char *rest = NULL;

    if(*dig < '0' || *dig > '9')
    {
        return false;
    }

    errno = 0;
    *val = strtol(str, &rest, 10);
    return !*rest && errno != ERANGE;
}

//------------------------------------------------------------------------------
// h_rexx_ticks - [PRIVATE] Tick the choices of an ASKOPTIONS page given by
//                their lines in ITEMS, and untick the others shown. Nothing
//                changes unless each is the number of a line.
// Input:         my - The window's data.
//                val - The lines, apart by commas, or spaces in a value in
//                       quotes, "" for none.
// Return:        true, or false if one isn't the number of a line.
//------------------------------------------------------------------------------
static bool h_rexx_ticks(const struct IGData *my, const char *val)
{
    uint32_t tck = 0;

    while(*val)
    {
        size_t len = strcspn(val, " ,");
        char lin[16];
        long num = 0;

        if(len >= sizeof(lin))
        {
            return false;
        }

        (void) memcpy(lin, val, len);
        lin[len] = '\0';
        val += len + (val[len] ? 1 : 0);

        // Spaces and commas in a row.
        if(!len)
        {
            continue;
        }

        if(!h_rexx_number(lin, &num) || num < 1)
        {
            return false;
        }

        // The choice of that line: hidden ones have none (h_rexx_items).
        size_t ndx = 0;

        while(ndx < my->AnswerBoxes && (!*my->PageItems[ndx] || --num))
        {
            ndx++;
        }

        if(ndx == my->AnswerBoxes)
        {
            return false;
        }

        tck |= 1u << ndx;
    }

    for(size_t ndx = 0; ndx < my->AnswerBoxes; ndx++)
    {
        if(*my->PageItems[ndx])
        {
            set(my->AnswerBox[ndx], MUIA_Selected, (tck & (1u << ndx)) ? TRUE :
                FALSE);
        }
    }

    return true;
}

//------------------------------------------------------------------------------
// h_rexx_answer - [PRIVATE] Answer the page that waits with a value, for
//                 ANSWER, and go on, as typing the value does in the text based
//                 user interface. The value is:
//                 ASKCHOICE   The line of a choice in ITEMS, from 1.
//                 ASKBOOL     The line of a button in ITEMS, 1 or 2.
//                 ASKOPTIONS  The lines of the choices to tick, apart by
//                             commas, or spaces in a value in quotes: 'ANSWER
//                             1 3' is line 1 on page 3. Those not given are
//                             unticked.
//                 ASKNUMBER   A number within the range.
//                 ASKSTRING   The string, also for ASKDIR and ASKFILE.
// Input:          my - The window's data.
//                 val - The value, NULL if none was given.
//                 num - The page meant, from PAGE, or NULL for the one up.
// Return:         RC 0; 5 and 10 as h_rexx_ready; 10 without a value, with one
//                 the page can't take, or on a page that takes none.
//------------------------------------------------------------------------------
static IPTR h_rexx_answer(struct IGData *my, const char *val,
                          const char *num)
{
    IPTR rc = h_rexx_ready(my, num);
    long lin = 0;

    if(rc || !val)
    {
        return rc ? rc : 10;
    }

    // An ASKBOOL's buttons are its answers.
    if(my->WaitFirst == MUIV_IG_Yes)
    {
        if(!h_rexx_number(val, &lin) || lin < 1 || lin > 2)
        {
            return 10;
        }

        my->Pressed = lin == 1 ? MUIV_IG_Yes : MUIV_IG_No;
        return 0;
    }

    // The others go on with Proceed.
    if(my->WaitFirst != MUIV_IG_Proceed || (!my->Answer && !my->AnswerBox))
    {
        return 10;
    }

    if(my->AnswerBox)
    {
        if(!h_rexx_ticks(my, val))
        {
            return 10;
        }
    }
    else if(!strcmp(my->PageKind, "ASKCHOICE"))
    {
        long cnt = 0;

        while(my->PageItems && my->PageItems[cnt])
        {
            cnt++;
        }

        if(!h_rexx_number(val, &lin) || lin < 1 || lin > cnt)
        {
            return 10;
        }

        // In columns (h_choices), the button itself.
        if(my->Choices)
        {
            set(my->Choice[lin - 1], MUIA_Selected, TRUE);
        }
        else
        {
            set(my->Answer, MUIA_Radio_Active, lin - 1);
        }
    }
    else if(!strcmp(my->PageKind, "ASKNUMBER"))
    {
        IPTR min = 0, max = 0;

        if(!h_rexx_number(val, &lin) || !get(my->Answer, MUIA_Numeric_Min, &min) ||
           !get(my->Answer, MUIA_Numeric_Max, &max) || lin < (LONG) min ||
           lin > (LONG) max)
        {
            return 10;
        }

        set(my->Answer, MUIA_Numeric_Value, lin);
    }
    else
    {
        // ASKSTRING, ASKDIR and ASKFILE, as if typed.
        set(my->Answer, MUIA_String_Contents, val);
    }

    my->Pressed = MUIV_IG_Proceed;
    return 0;
}

//------------------------------------------------------------------------------
// h_rexx - [PRIVATE] Answer an ARexx command, refer to h_rexx_cmd. Called as a
//          hook (in a0, the application in a2, the arguments in a1), as a
//          dispatcher is.
// Return:  RC 0, the answer in MUIA_Application_RexxString; 10 when a
//          command that reads is given arguments, they take none, or GET or
//          SET none; 5 when GET or SET names no variable of the script.
//          PROCEED, SKIP, BACK and ABORT: refer to h_rexx_press; ANSWER:
//          h_rexx_answer.
//------------------------------------------------------------------------------
// cppcheck-suppress constParameterCallback
static IPTR h_rexx(DISPATCH_ARGS)
{
    DISPATCH_HEAD;
    struct IGData *my = INST_DATA(IGClass->mcc_Class, Win);
    const struct Hook *hook = (const struct Hook *) cls;
    const IPTR *arg = (const IPTR *) msg;
    char *res = my->RexxBuf;
    const size_t rsz = sizeof(my->RexxBuf);
    const char *ans = "";
    IPTR cmd = (IPTR) hook->h_Data;

    // The commands before GET take no arguments: anything after the command
    // is in ARGS/M.
    if(cmd < R_GET && arg && arg[0] && *((STRPTR *) arg[0]))
    {
        return 10;
    }

    // An answer, to the page given if one is.
    if(cmd > R_SET)
    {
        set(obj, MUIA_Application_RexxString, "");
        return cmd == R_ANSWER ?
               h_rexx_answer(my, arg ? (const char *) arg[0] : NULL,
                             arg ? (const char *) arg[1] : NULL) :
               h_rexx_press(my, cmd, arg ? (const char *) arg[0] : NULL);
    }

    switch(cmd)
    {
        case R_PAGE:
            // KIND N: the page that is up and its number, NONE between pages
            // with the number of the last one.
            (void) snprintf(res, rsz, "%s %lu", my->PageKind,
                            my->PageNum);
            ans = res;
            break;

        case R_TEXT:
            // The text of the page as the script gave it.
            ans = my->PageText;
            break;

        case R_SCRIPT:
            ans = arg_get(ARG_SCRIPT);
            break;

        case R_APPNAME:
            // As the welcome page has it: (set @app-name) included.
            ans = h_rexx_var(my, "@app-name", res, rsz);
            break;

        case R_ITEMS:
            // The choices of the page, one per line.
            ans = h_rexx_items(my);
            break;

        case R_GET:
            // A variable: RC 10 without one, like a command given the wrong
            // arguments (MUI's own answer to a VAR/A missing is -4); RC 5 if
            // there is no such variable.
            if(!arg || !arg[0])
            {
                return 10;
            }

            ans = h_rexx_var(my, (const char *) arg[0], res, rsz);

            if(!ans)
            {
                set(obj, MUIA_Application_RexxString, "");
                return 5;
            }
            break;

        case R_SET:
            // A new value for a variable, the rest of the line: RC 10 without
            // a variable, as for GET.
            set(obj, MUIA_Application_RexxString, "");
            return arg && arg[0] ? h_rexx_set(my, (const char *) arg[0],
                                              (const char *) arg[1]) : 10;
    }

    set(obj, MUIA_Application_RexxString, ans ? ans : "");
    return 0;
}

static struct Hook h_rexx_hook[R_LAST];

static struct MUI_Command h_rexx_cmd[] =
{
    { "PAGE", "ARGS/M", 1, &h_rexx_hook[R_PAGE], { 0 } },
    { "TEXT", "ARGS/M", 1, &h_rexx_hook[R_TEXT], { 0 } },
    { "SCRIPT", "ARGS/M", 1, &h_rexx_hook[R_SCRIPT], { 0 } },
    { "APPNAME", "ARGS/M", 1, &h_rexx_hook[R_APPNAME], { 0 } },
    { "ITEMS", "ARGS/M", 1, &h_rexx_hook[R_ITEMS], { 0 } },
    { "GET", "VAR", 1, &h_rexx_hook[R_GET], { 0 } },
    { "SET", "VAR,VALUE/F", 2, &h_rexx_hook[R_SET], { 0 } },
    { "PROCEED", "PAGE", 1, &h_rexx_hook[R_PROCEED], { 0 } },
    { "SKIP", "PAGE", 1, &h_rexx_hook[R_SKIP], { 0 } },
    { "BACK", "PAGE", 1, &h_rexx_hook[R_BACK], { 0 } },
    { "ABORT", "PAGE", 1, &h_rexx_hook[R_ABORT], { 0 } },
    { "ANSWER", "VALUE,PAGE", 2, &h_rexx_hook[R_ANSWER], { 0 } },
    { NULL, NULL, 0, NULL, { 0 } }
};

//------------------------------------------------------------------------------
// Name:        gui_init
// Description: Initialize and show GUI.
// Input:       bool scr:       Use custom screen.
//              entry_p contxt: The script, whose variables the ARexx port
//                              reads.
// Return:      inp_t: G_TRUE / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_init(bool scr, entry_p contxt)
{
# if defined(__amigaos3__) || defined(__amigaos4__)
    MUIMasterBase = OpenLibrary("muimaster.library", LG_MUI_VMIN);
# endif /* __amigaos3__ || __amigaos4__ */

    if(!MUIMasterBase)
    {
        // "muimaster.library, version 19 or newer", translated.
        snprintf(buf_get(B_KEY), buf_len(), tr(S_MUIV), "muimaster.library",
                 LG_MUI_VMIN);
        return h_init_fail(tr(S_FINT), buf_put(B_KEY), __LINE__);
    }

# ifdef __amigaos4__
    IMUIMaster = (struct MUIMasterIFace *)
        GetInterface(MUIMasterBase, "main", 1, NULL);

    if(!IMUIMaster)
    {
        // "muimaster.library, version 19 or newer", translated.
        snprintf(buf_get(B_KEY), buf_len(), tr(S_MUIV), "muimaster.library",
                 LG_MUI_VMIN);
        return h_init_fail(tr(S_FINT), buf_put(B_KEY), __LINE__);
    }
# endif /* __amigaos4__ */

    const Object *App;

    // The class of the space keeping the width of the window's contents
    // (IGKeep), used by the window class.
    IGKeepClass = (struct MUI_CustomClass *) MUI_CreateCustomClass
    (
        NULL, MUIC_Rectangle, NULL,
        sizeof (struct CLASS_DATA(IGKeep)),
        (APTR) DISPATCH_GATE (IGKeep)
    );

    if(!IGKeepClass)
    {
        return h_init_fail(tr(S_FMCC), "", __LINE__);
    }

    // The class of the (confirm) file list (IGTick), used by the window.
    IGTickClass = (struct MUI_CustomClass *) MUI_CreateCustomClass
    (
        NULL, MUIC_List, NULL,
        sizeof (struct CLASS_DATA(IGTick)),
        (APTR) DISPATCH_GATE (IGTick)
    );

    if(!IGTickClass)
    {
        return h_init_fail(tr(S_FMCC), "", __LINE__);
    }

    // The class of the box that scrolls a text too tall for the screen
    // (IGTall), used by the window.
    IGTallClass = (struct MUI_CustomClass *) MUI_CreateCustomClass
    (
        NULL, MUIC_Scrollgroup, NULL,
        sizeof (struct CLASS_DATA(IGTall)),
        (APTR) DISPATCH_GATE (IGTall)
    );

    if(!IGTallClass)
    {
        return h_init_fail(tr(S_FMCC), "", __LINE__);
    }

    // The class of the media windows' scrollers' model (IGScroll), BOOPSI.
    IGScrollClass = MakeClass(NULL, (ClassID) MODELCLASS, NULL,
                              sizeof(struct CLASS_DATA(IGScroll)), 0);

    if(!IGScrollClass)
    {
        return h_init_fail(tr(S_FMCC), "", __LINE__);
    }

    IGScrollClass->cl_Dispatcher.h_Entry = (HOOKFUNC) DISPATCH_GATE(IGScroll);

    // Create our GUI class.
    IGClass = (struct MUI_CustomClass *) MUI_CreateCustomClass
    (
        NULL, MUIC_Window, NULL,
        sizeof (struct CLASS_DATA(IG)),
        (APTR) DISPATCH_GATE (IG)
    );

    // Bail out on error.
    if(!IGClass)
    {
        return h_init_fail(tr(S_FMCC), "", __LINE__);
    }

    // The ARexx commands, refer to h_rexx.
    for(int i = 0; i < R_LAST; i++)
    {
        h_rexx_hook[i].h_Entry = H_REXX;
        h_rexx_hook[i].h_Data = (APTR) (IPTR) i;
    }

    // Create application using our newly created class. The base name names
    // the ARexx port and the settings file in ENV:MUI/; without one MUI uses
    // UNNAMED, as for any other application without a name (issue #94).
    App = (Object *) MUI_NewObject(
        MUIC_Application,
        MUIA_Application_Base, "INSTALLERLG",
        MUIA_Application_Title, "InstallerLG",
        MUIA_Application_Version, version + 1,
        MUIA_Application_Description, "App installation utility",
        MUIA_Application_HelpFile, "InstallerLG.guide",
        MUIA_Application_Commands, h_rexx_cmd,
        MUIA_Application_Window, Win = (Object *) NewObject(
            IGClass->mcc_Class, NULL,
            MUIA_IG_UseCustomScreen, scr ? TRUE : FALSE,
            TAG_END),
        TAG_END
    );

    // Bail out on error.
    if(!App)
    {
        return h_init_fail(tr(S_MAPP), "", __LINE__);
    }

    // The script, for the ARexx port.
    ((struct IGData *) INST_DATA(IGClass->mcc_Class, Win))->Script = contxt;

    // Internal initialization.
    if(!DoMethod(Win, MUIM_IG_Init))
    {
        // Bail out on error.
        gui_exit();
        return h_init_fail(tr(S_FINT), "", __LINE__);
    }

    // Open the window to finish setup, as wide as 44.10's.
    set(Win, MUIA_Window_Open, TRUE);
    h_main_widen(Win);
    DoMethod(Win, MUIM_Show);

    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_exit
// Description: Close GUI and free GUI resources.
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void gui_exit(void)
{
    // Must check for NULL. Class creation might have failed.
    if(IGClass)
    {
        // Save screen if we're using a custom one.
        struct Screen *scr = (struct Screen *)
        DoMethod(Win, MUIM_IG_GetCustomScreen);

        // Close media, then the window.
        DoMethod(Win, MUIM_IG_CloseAllMedia);
        set(Win, MUIA_Window_Open, FALSE);

        // Destroy application.
        MUI_DisposeObject(_app(Win));

        // Destroy custom class.
        MUI_DeleteCustomClass(IGClass);

        // Have we used a custom screen?
        if(scr)
        {
            // It's no longer needed.
            CloseScreen(scr);
        }
    }

    // The class of the space keeping the width, once the window is gone.
    if(IGKeepClass)
    {
        MUI_DeleteCustomClass(IGKeepClass);
    }

    // The (confirm) file list's class, once the window is gone.
    if(IGTickClass)
    {
        MUI_DeleteCustomClass(IGTickClass);
    }

    // The tall text's box's class, once the window is gone.
    if(IGTallClass)
    {
        MUI_DeleteCustomClass(IGTallClass);
    }

    // The scrollers' class, once the media windows are gone.
    if(IGScrollClass)
    {
        FreeClass(IGScrollClass);
    }
# ifdef __amigaos4__
    if(IMUIMaster)
    {
        DropInterface((struct Interface *) IMUIMaster);
    }
# endif /* __amigaos4__ */

# if defined(__amigaos3__) || defined(__amigaos4__)
    if(MUIMasterBase)
    {
        CloseLibrary((struct Library *) MUIMasterBase);
    }
# endif /* __amigaos3__ || __amigaos4__ */
}

//------------------------------------------------------------------------------
// Name:        gui_message
// Description: Show message.
// Input:       const char *msg: Message shown to the user.
//              bool bck: Enable back mode.
// Return:      inp_t: G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_message(const char *msg, bool bck)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Message, msg, bck);
}

//------------------------------------------------------------------------------
// Name:        gui_finish
// Description: Show final message.
// Input:       const char *msg: Message shown to the user.
// Return:      inp_t: G_TRUE / G_ABORT / G_EXIT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_finish(const char *msg)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Finish, msg);
}

//------------------------------------------------------------------------------
// Name:        gui_working
// Description: Show busy message.
// Input:       const char *msg:    Message shown to the user.
// Return:      inp_t: G_TRUE / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_working(const char *msg)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Working, msg);
}

//------------------------------------------------------------------------------
// Name:        gui_abort
// Description: Show message and abort.
// Input:       const char *msg: Message shown to the user.
// Return:      -
//------------------------------------------------------------------------------
void gui_abort(const char *msg)
{
    DoMethod(Win, MUIM_IG_Abort, msg);
}

//------------------------------------------------------------------------------
// Name:        gui_choice
// Description: Get user selection of a single string out of a list of strings.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char **nms:   List of strings.
//              int32_t cnt:        The number of choices, hidden ones
//                                  included, for the layout.
//              int32_t def:        Default choice (0-index)
//              bool bck:           Enable back mode.
//              int32_t *ret:       The choice (0-index).
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_choice(const char *msg, const char *hlp, const char **nms,
                 int32_t cnt, int32_t def, bool bck, int32_t *ret)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Radio, msg, hlp, nms, cnt, def, bck,
                            ret);
}

//------------------------------------------------------------------------------
// Name:        gui_options
// Description: Get user selection of any number / combination of strings
//              from a list.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char **nms:   List of strings from which to choose.
//              int32_t def:        Default bitmap.
//              bool bck:           Enable back mode.
//              int32_t *ret:       A bitmap representing the selection.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_options(const char *msg, const char *hlp, const char **nms,
                  int32_t def, bool bck, int32_t *ret)
{
    return (inp_t) DoMethod(Win, MUIM_IG_CheckBoxes, msg, hlp, nms, def, bck,
        ret);
}

//------------------------------------------------------------------------------
// Name:        gui_bool
// Description: Get boolean value from user, e.g 'Yes' / 'No'.
// Input:       const char *msg: Message shown to the user.
//              const char *hlp: Help text.
//              const char *yes: True string.
//              const char *nay: False string.
//              bool bck: Enable back mode.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_bool(const char *msg, const char *hlp, const char *yes,
               const char *nay, bool bck)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Bool, msg, hlp, yes, nay, bck);
}

//------------------------------------------------------------------------------
// Name:        gui_string
// Description: Get string value from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              const char *def:    Default string value.
//              bool  bck:          Enable back mode.
//              const char **ret:   String value from user.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_string(const char *msg, const char *hlp, const char *def,
                 bool bck, const char **ret)
{
    return (inp_t) DoMethod(Win, MUIM_IG_String, msg, hlp, def, bck, ret);
}

//------------------------------------------------------------------------------
// Name:        gui_number
// Description: Get numerical value from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              int32_t min:        Minimum value.
//              int32_t max:        Maximum value.
//              int32_t def:        Default value.
//              bool bck:           Enable back mode.
//              int32_t *ret:       Return value.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_number(const char *msg, const char *hlp, int32_t min, int32_t max,
                 int32_t def, bool bck, int32_t *ret)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Number, msg, hlp, min, max, def, bck,
        ret);
}

//------------------------------------------------------------------------------
// Name:        gui_welcome
// Description: Show welcome message and prompt for user level / installer
//              mode. Note that the 'lvl', 'lgf', and 'prt' parameters act
//              as both input and output.
// Input:       const char *msg:    Welcome message.
//              int32_t *lvl:       User level return and input value.
//              int32_t *lgf:       Log settings return and input value.
//              int32_t *prt:       Pretend mode return and input value.
//              int32_t min:        Minimum user level.
//              bool npr:           Disable pretend mode.
//              bool nlg:           Disable logging.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_welcome(const char *msg, int32_t *lvl, int32_t *lgf, int32_t *prt,
                  int32_t min, bool npr, bool nlg)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Welcome, msg, lvl, lgf, prt, min, npr,
        nlg);
}

//------------------------------------------------------------------------------
// Name:        gui_askdir
// Description: Get directory name from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool pth:           Allow non-existing default.
//              bool dsk:           Show drive list first.
//              bool asn:           Assigns can satisfy the request as well.
//              const char *def:    Default value.
//              bool  bck:          Enable back mode.
//              const char **ret:   File / dir string value.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_askdir(const char *msg, const char *hlp, bool pth, bool dsk, bool asn,
                 const char *def, bool bck, const char **ret)
{
    return (inp_t) DoMethod(Win, MUIM_IG_AskFile, msg, hlp, pth, dsk, asn, def,
        TRUE, bck, ret);
}

//------------------------------------------------------------------------------
// Name:        gui_askfile
// Description: Get filename from user.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool pth:           Allow non-existing default.
//              bool dsk:           Show drive list first.
//              const char *def:    Default value.
//              bool  bck:          Enable back mode.
//              const char **ret:   File / dir string value.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_askfile(const char *msg, const char *hlp, bool pth, bool dsk,
                  const char *def, bool bck, const char **ret)
{
    return (inp_t) DoMethod(Win, MUIM_IG_AskFile, msg, hlp, pth, dsk, FALSE,
        def, FALSE, bck, ret);
}

//------------------------------------------------------------------------------
// Name:        gui_copyfiles_start
// Description: Show file copy confirmation requester with a populated file
//              list.
// Input:       const char *msg:    Message to be shown.
//              const char *hlp:    Help text.
//              pnode_p lst:        List of files / directories.
//              bool cnf:           Confirmation.
//              bool bck:           Enable back mode.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_copyfiles_start(const char *msg, const char *hlp, pnode_p lst,
                          bool cnf, bool bck)
{
    return (inp_t) DoMethod(Win, MUIM_IG_CopyFilesStart, msg, hlp, lst, cnf,
        bck);
}

//------------------------------------------------------------------------------
// Name:        gui_copyfiles_setcur
// Description: Update progress gauge and show current filename.
// Input:       const char *cur: Filename.
//              bool nga: Hide gauge.
//              bool bck: Enable back mode.
// Return:      inp_t: G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_copyfiles_setcur(const char *cur, bool nga, bool bck)
{
    return (inp_t) DoMethod(Win, MUIM_IG_CopyFilesSetCur, cur, nga, bck);
}

//------------------------------------------------------------------------------
// Name:        gui_copyfiles_end
// Description: End file copy. Must be invoked after gui_copyfiles_start().
// Input:       -
// Return:      -
//------------------------------------------------------------------------------
void gui_copyfiles_end(void)
{
    DoMethod(Win, MUIM_IG_CopyFilesEnd);
}

//------------------------------------------------------------------------------
// Name:        gui_complete
// Description: Show progress gauge.
// Input:       int32_t com: Progress in percent.
// Return:      -
//------------------------------------------------------------------------------
void gui_complete(int32_t com)
{
    DoMethod(Win, MUIM_IG_Complete, com);
}

//------------------------------------------------------------------------------
// Name:        gui_confirm
// Description: Get user confirmation.
// Input:       const char *msg:    Message shown to the user.
//              const char *hlp:    Help text.
//              bool bck:           Enable back mode.
// Return:      inp_t:              G_TRUE / G_FALSE / G_ABORT / G_ERR.
//------------------------------------------------------------------------------
inp_t gui_confirm(const char *msg, const char *hlp, bool bck)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Confirm, msg, hlp, bck);
}

//------------------------------------------------------------------------------
// Name:        gui_error
// Description: Show error message.
// Input:       int32_t line: Line number, 0 when the error is not in the
//                            script (the GUI failing to start, #219).
//              const char *type: Error description.
//              const char *info: Extra info, e.g. filename.
// Return:      -
//------------------------------------------------------------------------------
void gui_error(int32_t line, const char *type, const char *info)
{
    // The message is an argument of the format, not the format: it holds the
    // script's own strings, such as file names, and a '%' in them made
    // EasyRequest() read arguments that weren't there. The requester is done
    // when EasyRequest() returns, so all of it can be on the stack.
    char err[BUFSIZ];
    struct EasyStruct es = { .es_StructSize = sizeof(struct EasyStruct),
                             .es_Title = (UBYTE *) tr(S_ERRS),
                             .es_TextFormat = (UBYTE *) "%s",
                             .es_GadgetFormat = (UBYTE *) tr(S_OKEY) };

    if(line > 0)
    {
        snprintf(err, sizeof(err), tr(S_LERR), line, type, info);
    }
    else
    {
        // No script line to name.
        snprintf(err, sizeof(err), "%s%s%s", type,
                 info && *info ? ":\n" : "", info ? info : "");
    }

    // We don't have any way of knowing whether this really works.
    EasyRequest(NULL, &es, NULL, err);
}

//------------------------------------------------------------------------------
// Name:        gui_effect
// Description: Show custom screen gradient, unless it's the same (effect) as
//              the last one: drawing a gradient takes long on a slow machine,
//              and a picture that (backdrop) has shown since stays. IGEffect
//              itself draws the gradient again around a picture (IGBackdrop).
// Input:       int32_t eff:    Type and position.
//              int32_t cl1:    Color 1.
//              int32_t cl2:    Color 2.
// Return:      -
//------------------------------------------------------------------------------
void gui_effect(int32_t eff, int32_t cl1, int32_t cl2)
{
    struct IGData *my = INST_DATA(IGClass->mcc_Class, Win);

    if(my->FxAsked && eff == my->FxAskEff && cl1 == my->FxAskCl1 &&
       cl2 == my->FxAskCl2)
    {
        return;
    }

    my->FxAsked = true;
    my->FxAskEff = eff;
    my->FxAskCl1 = cl1;
    my->FxAskCl2 = cl2;
    DoMethod(Win, MUIM_IG_Effect, eff, cl1, cl2);
}

//------------------------------------------------------------------------------
// Name:        gui_rexx_port
// Description: The name of InstallerLG's own ARexx port: MUI's base name and
//              the number it added, INSTALLERLG.1, or .2 for a second one
//              running. The port of that name that is ours.
// Input:       -
// Return:      const char *:   The name, or NULL if there is no such port.
//------------------------------------------------------------------------------
const char *gui_rexx_port(void)
{
    struct IGData *my = Win ? INST_DATA(IGClass->mcc_Class, Win) : NULL;

    if(!my)
    {
        return NULL;
    }

    for(int i = 1; !my->Port[0] && i < 10; i++)
    {
        char name[sizeof(my->Port)];
        (void) snprintf(name, sizeof(name), "INSTALLERLG.%d", i);

        Forbid();
        const struct MsgPort *mp = FindPort((CONST_STRPTR) name);
        bool ours = mp && mp->mp_SigTask == (void *) FindTask(NULL);
        Permit();

        if(ours)
        {
            (void) snprintf(my->Port, sizeof(my->Port), "%s", name);
        }
    }

    return my->Port[0] ? my->Port : NULL;
}

//------------------------------------------------------------------------------
// Name:        h_rexx_input
// Description: gui_rexx_wait helper: MUI's input loop until the signal comes.
// Input:       uint32_t sig:   The signal mask.
// Return:      inp_t:          G_TRUE once the signal came, G_EXIT if the user
//                              ended the installation first.
//------------------------------------------------------------------------------
static inp_t h_rexx_input(uint32_t sig)
{
    IPTR mui = 0;

    // NewInput takes the signals that came and gives back those to wait for,
    // none when it wants to be called again at once.
    for(;;)
    {
        if(IGInput(Win, &mui) == (IPTR) MUIV_Application_ReturnID_Quit)
        {
            return G_EXIT;
        }

        // The signal may have come while MUI was busy. It stays set for the
        // caller, whose WaitPort() or GetMsg() finds the message anyway.
        ULONG got = SetSignal(0, 0);

        if(got & sig)
        {
            return G_TRUE;
        }

        if(got & SIGBREAKF_CTRL_C)
        {
            (void) SetSignal(0, SIGBREAKF_CTRL_C);
            return G_EXIT;
        }

        if(mui)
        {
            mui = Wait(mui | sig | SIGBREAKF_CTRL_C);

            if(mui & sig)
            {
                return G_TRUE;
            }

            if(mui & SIGBREAKF_CTRL_C)
            {
                return G_EXIT;
            }
        }
    }
}

//------------------------------------------------------------------------------
// Name:        gui_rexx_wait
// Description: Wait for a signal while MUI answers the window and the ARexx
//              port, refer to ui_rexx_wait(). The buttons of the page stay as
//              they were: the last answer disabled them (IGWait), so no click
//              waits to be taken. The close gadget asks first, as on a page
//              (IGInput).
// Input:       uint32_t sig:   The signal mask.
// Return:      inp_t:          G_TRUE once the signal came, G_EXIT if the user
//                              ended the installation (the close gadget, or
//                              Ctrl-C) before it did.
//------------------------------------------------------------------------------
inp_t gui_rexx_wait(uint32_t sig)
{
    // Without a window there is nothing to answer: wait for the signal alone.
    if(!Win)
    {
        return (Wait(sig | SIGBREAKF_CTRL_C) & sig) ? G_TRUE : G_EXIT;
    }

    // The window sleeps from an answer to the next page (IGWait), and a
    // sleeping window takes no input, its close gadget included: closing it
    // while (rexxport) waited did nothing (the test machine on 3.9,
    // 2026-12-31). So it's awake while we wait, the buttons of the page that
    // was answered still ghosted, and asleep again after, for IGWait to drop
    // what was clicked on the page.
    struct IGData *my = INST_DATA(IGClass->mcc_Class, Win);
    bool slept = my->Asleep;

    if(slept)
    {
        set(Win, MUIA_Window_Sleep, FALSE);
        my->Asleep = false;
    }

    inp_t grc = h_rexx_input(sig);

    if(slept && !my->Asleep)
    {
        set(Win, MUIA_Window_Sleep, TRUE);
        my->Asleep = true;
    }

    return grc;
}

//------------------------------------------------------------------------------
// Name:        gui_backdrop
// Description: Show a picture on the installer's screen, behind its window.
// Input:       const char *pic:    The picture.
//              int32_t mod:        G_BD_* mode.
// Return:      inp_t:              G_TRUE if shown, G_FALSE otherwise.
//------------------------------------------------------------------------------
inp_t gui_backdrop(const char *pic, int32_t mod)
{
    return (inp_t) DoMethod(Win, MUIM_IG_Backdrop, (IPTR) pic, (IPTR) mod);
}

//------------------------------------------------------------------------------
// Name:        gui_closemedia
// Description: Close a (showmedia).
// Input:       int32_t mid:    Media ID.
// Return:      G_TRUE
//------------------------------------------------------------------------------
inp_t gui_closemedia(int32_t mid)
{
    DoMethod(Win, MUIM_IG_CloseMedia, mid);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_setmedia
// Description: Perform a (setmedia) action.
// Input:       int32_t mid:        Media ID.
//              int32_t act:        Action, STM_*.
//              const char* par:    The string parameter (command), or NULL.
//              const int32_t *val: The number parameter (locate), or NULL.
// Return:      G_TRUE
//------------------------------------------------------------------------------
inp_t gui_setmedia(int32_t mid, int32_t act, const char *par,
                   const int32_t *val)
{
    DoMethod(Win, MUIM_IG_SetMedia, mid, act,
             par ? (IPTR) par : val ? (IPTR) *val : 0);
    return G_TRUE;
}

//------------------------------------------------------------------------------
// Name:        gui_showmedia
// Description: Show a media file.
// Input:       int32_t *mid:   Out: the media ID.
//              const char *mda:The file.
//              int32_t act:    G_* flags.
// Return:      G_TRUE on success, G_FALSE / G_ERR if it could not be shown.
//------------------------------------------------------------------------------
inp_t gui_showmedia(int32_t *mid, const char* mda, int32_t act)
{
    return (inp_t) DoMethod(Win, MUIM_IG_ShowMedia, mid, mda, act);
}

//------------------------------------------------------------------------------
// Name:        gui_query_screen
// Description: FIXME
// Input:       FIXME
// Return:      FIXME
//------------------------------------------------------------------------------
void gui_query_screen(int32_t *width, int32_t *height, int32_t *depth,
                      int32_t *colors)
{
    DoMethod(Win, MUIM_IG_GetScreenProp, width, height, depth, colors);
}

//------------------------------------------------------------------------------
// Name:        gui_query_window
// Description: FIXME
// Input:       FIXME
// Return:      FIXME
//------------------------------------------------------------------------------
void gui_query_window(int32_t *width, int32_t *height, int32_t *upper,
                      int32_t *lower, int32_t *left, int32_t *right)
{
    DoMethod(Win, MUIM_IG_GetWindowProp, width, height, upper, lower, left,
             right);
}

#endif /* defined(AMIGA) && !defined(LG_TEST) */
