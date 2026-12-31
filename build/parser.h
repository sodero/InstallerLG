/* A Bison parser, made by GNU Bison 3.7.5.  */

/* Bison interface for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

#ifndef YY_YY_PARSER_H_INCLUDED
# define YY_YY_PARSER_H_INCLUDED
/* Debug traces.  */
#ifndef YYDEBUG
# define YYDEBUG 0
#endif
#if YYDEBUG
extern int yydebug;
#endif

/* Token kinds.  */
#ifndef YYTOKENTYPE
# define YYTOKENTYPE
  enum yytokentype
  {
    YYEMPTY = -2,
    YYEOF = 0,                     /* "end of file"  */
    YYerror = 256,                 /* error  */
    YYUNDEF = 257,                 /* "invalid token"  */
    SYM = 258,                     /* SYM  */
    STR = 259,                     /* STR  */
    OOM = 260,                     /* OOM  */
    INT = 261,                     /* INT  */
    HEX = 262,                     /* HEX  */
    BIN = 263,                     /* BIN  */
    EQ = 264,                      /* EQ  */
    GT = 265,                      /* GT  */
    GTE = 266,                     /* GTE  */
    LT = 267,                      /* LT  */
    LTE = 268,                     /* LTE  */
    NEQ = 269,                     /* NEQ  */
    IF = 270,                      /* IF  */
    SELECT = 271,                  /* SELECT  */
    UNTIL = 272,                   /* UNTIL  */
    WHILE = 273,                   /* WHILE  */
    TRACE = 274,                   /* TRACE  */
    RETRACE = 275,                 /* RETRACE  */
    ASTRAW = 276,                  /* ASTRAW  */
    ASBRAW = 277,                  /* ASBRAW  */
    ASBEVAL = 278,                 /* ASBEVAL  */
    EVAL = 279,                    /* EVAL  */
    OPTIONS = 280,                 /* OPTIONS  */
    EXECUTE = 281,                 /* EXECUTE  */
    REXX = 282,                    /* REXX  */
    RUN = 283,                     /* RUN  */
    SENDREXX = 284,                /* SENDREXX  */
    REXXEVAL = 285,                /* REXXEVAL  */
    REXXPORT = 286,                /* REXXPORT  */
    ABORT = 287,                   /* ABORT  */
    EXIT = 288,                    /* EXIT  */
    ONERROR = 289,                 /* ONERROR  */
    TRAP = 290,                    /* TRAP  */
    REBOOT = 291,                  /* REBOOT  */
    COPYFILES = 292,               /* COPYFILES  */
    COPYLIB = 293,                 /* COPYLIB  */
    DELETE = 294,                  /* DELETE  */
    EXISTS = 295,                  /* EXISTS  */
    EXPANDPATH = 296,              /* EXPANDPATH  */
    FILEONLY = 297,                /* FILEONLY  */
    FOREACH = 298,                 /* FOREACH  */
    MAKEASSIGN = 299,              /* MAKEASSIGN  */
    MAKEDIR = 300,                 /* MAKEDIR  */
    PROTECT = 301,                 /* PROTECT  */
    STARTUP = 302,                 /* STARTUP  */
    TEXTFILE = 303,                /* TEXTFILE  */
    TOOLTYPE = 304,                /* TOOLTYPE  */
    TRANSCRIPT = 305,              /* TRANSCRIPT  */
    RENAME = 306,                  /* RENAME  */
    COMPLETE = 307,                /* COMPLETE  */
    DEBUG = 308,                   /* DEBUG  */
    MESSAGE = 309,                 /* MESSAGE  */
    USER = 310,                    /* USER  */
    WELCOME = 311,                 /* WELCOME  */
    WORKING = 312,                 /* WORKING  */
    AND = 313,                     /* AND  */
    BITAND = 314,                  /* BITAND  */
    BITNOT = 315,                  /* BITNOT  */
    BITOR = 316,                   /* BITOR  */
    BITXOR = 317,                  /* BITXOR  */
    NOT = 318,                     /* NOT  */
    IN = 319,                      /* IN  */
    OR = 320,                      /* OR  */
    SHIFTLEFT = 321,               /* SHIFTLEFT  */
    SHIFTRIGHT = 322,              /* SHIFTRIGHT  */
    XOR = 323,                     /* XOR  */
    BACKDROP = 324,                /* BACKDROP  */
    CLOSEMEDIA = 325,              /* CLOSEMEDIA  */
    EFFECT = 326,                  /* EFFECT  */
    SETMEDIA = 327,                /* SETMEDIA  */
    SHOWMEDIA = 328,               /* SHOWMEDIA  */
    DATABASE = 329,                /* DATABASE  */
    EARLIER = 330,                 /* EARLIER  */
    GETASSIGN = 331,               /* GETASSIGN  */
    GETDEVICE = 332,               /* GETDEVICE  */
    GETDISKSPACE = 333,            /* GETDISKSPACE  */
    GETENV = 334,                  /* GETENV  */
    GETSIZE = 335,                 /* GETSIZE  */
    GETSUM = 336,                  /* GETSUM  */
    GETVERSION = 337,              /* GETVERSION  */
    ICONINFO = 338,                /* ICONINFO  */
    QUERYDISPLAY = 339,            /* QUERYDISPLAY  */
    CUS = 340,                     /* CUS  */
    DCL = 341,                     /* DCL  */
    ASKBOOL = 342,                 /* ASKBOOL  */
    ASKCHOICE = 343,               /* ASKCHOICE  */
    ASKDIR = 344,                  /* ASKDIR  */
    ASKDISK = 345,                 /* ASKDISK  */
    ASKFILE = 346,                 /* ASKFILE  */
    ASKNUMBER = 347,               /* ASKNUMBER  */
    ASKOPTIONS = 348,              /* ASKOPTIONS  */
    ASKSTRING = 349,               /* ASKSTRING  */
    CAT = 350,                     /* CAT  */
    FMT = 351,                     /* FMT  */
    PATHONLY = 352,                /* PATHONLY  */
    PATMATCH = 353,                /* PATMATCH  */
    STRLEN = 354,                  /* STRLEN  */
    SUBSTR = 355,                  /* SUBSTR  */
    TACKON = 356,                  /* TACKON  */
    SET = 357,                     /* SET  */
    SYMBOLSET = 358,               /* SYMBOLSET  */
    SYMBOLVAL = 359,               /* SYMBOLVAL  */
    OPENWBOBJECT = 360,            /* OPENWBOBJECT  */
    SHOWWBOBJECT = 361,            /* SHOWWBOBJECT  */
    CLOSEWBOBJECT = 362,           /* CLOSEWBOBJECT  */
    ALL = 363,                     /* ALL  */
    APPEND = 364,                  /* APPEND  */
    ASSIGNS = 365,                 /* ASSIGNS  */
    BACK = 366,                    /* BACK  */
    CHOICES = 367,                 /* CHOICES  */
    COMMAND = 368,                 /* COMMAND  */
    COMPRESSION = 369,             /* COMPRESSION  */
    CONFIRM = 370,                 /* CONFIRM  */
    DEFAULT = 371,                 /* DEFAULT  */
    DELOPTS = 372,                 /* DELOPTS  */
    DEST = 373,                    /* DEST  */
    DISK = 374,                    /* DISK  */
    FILES = 375,                   /* FILES  */
    FONTS = 376,                   /* FONTS  */
    GETDEFAULTTOOL = 377,          /* GETDEFAULTTOOL  */
    GETPOSITION = 378,             /* GETPOSITION  */
    GETSTACK = 379,                /* GETSTACK  */
    GETTOOLTYPE = 380,             /* GETTOOLTYPE  */
    HELP = 381,                    /* HELP  */
    INFOS = 382,                   /* INFOS  */
    UNTERM = 383,                  /* "unterminated string"  */
    BSLASH = 384,                  /* "backslash outside a string"  */
    INCLUDE = 385,                 /* INCLUDE  */
    NEWNAME = 386,                 /* NEWNAME  */
    NEWPATH = 387,                 /* NEWPATH  */
    NOGAUGE = 388,                 /* NOGAUGE  */
    NOPOSITION = 389,              /* NOPOSITION  */
    NOREQ = 390,                   /* NOREQ  */
    OPTIONAL = 391,                /* OPTIONAL  */
    OVERRIDE = 392,                /* OVERRIDE  */
    PATTERN = 393,                 /* PATTERN  */
    PROMPT = 394,                  /* PROMPT  */
    QUIET = 395,                   /* QUIET  */
    RANGE = 396,                   /* RANGE  */
    RESIDENT = 397,                /* RESIDENT  */
    SAFE = 398,                    /* SAFE  */
    SETDEFAULTTOOL = 399,          /* SETDEFAULTTOOL  */
    SETPOSITION = 400,             /* SETPOSITION  */
    SETSTACK = 401,                /* SETSTACK  */
    SETTOOLTYPE = 402,             /* SETTOOLTYPE  */
    SOURCE = 403,                  /* SOURCE  */
    SWAPCOLORS = 404,              /* SWAPCOLORS  */
    UNIX = 405                     /* UNIX  */
  };
  typedef enum yytokentype yytoken_kind_t;
#endif

/* Value type.  */



int yyparse (yyscan_t scanner);

#endif /* !YY_YY_PARSER_H_INCLUDED  */
