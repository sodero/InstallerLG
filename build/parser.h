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
    ABORT = 285,                   /* ABORT  */
    EXIT = 286,                    /* EXIT  */
    ONERROR = 287,                 /* ONERROR  */
    TRAP = 288,                    /* TRAP  */
    REBOOT = 289,                  /* REBOOT  */
    COPYFILES = 290,               /* COPYFILES  */
    COPYLIB = 291,                 /* COPYLIB  */
    DELETE = 292,                  /* DELETE  */
    EXISTS = 293,                  /* EXISTS  */
    EXPANDPATH = 294,              /* EXPANDPATH  */
    FILEONLY = 295,                /* FILEONLY  */
    FOREACH = 296,                 /* FOREACH  */
    MAKEASSIGN = 297,              /* MAKEASSIGN  */
    MAKEDIR = 298,                 /* MAKEDIR  */
    PROTECT = 299,                 /* PROTECT  */
    STARTUP = 300,                 /* STARTUP  */
    TEXTFILE = 301,                /* TEXTFILE  */
    TOOLTYPE = 302,                /* TOOLTYPE  */
    TRANSCRIPT = 303,              /* TRANSCRIPT  */
    RENAME = 304,                  /* RENAME  */
    COMPLETE = 305,                /* COMPLETE  */
    DEBUG = 306,                   /* DEBUG  */
    MESSAGE = 307,                 /* MESSAGE  */
    USER = 308,                    /* USER  */
    WELCOME = 309,                 /* WELCOME  */
    WORKING = 310,                 /* WORKING  */
    AND = 311,                     /* AND  */
    BITAND = 312,                  /* BITAND  */
    BITNOT = 313,                  /* BITNOT  */
    BITOR = 314,                   /* BITOR  */
    BITXOR = 315,                  /* BITXOR  */
    NOT = 316,                     /* NOT  */
    IN = 317,                      /* IN  */
    OR = 318,                      /* OR  */
    SHIFTLEFT = 319,               /* SHIFTLEFT  */
    SHIFTRIGHT = 320,              /* SHIFTRIGHT  */
    XOR = 321,                     /* XOR  */
    BACKDROP = 322,                /* BACKDROP  */
    CLOSEMEDIA = 323,              /* CLOSEMEDIA  */
    EFFECT = 324,                  /* EFFECT  */
    SETMEDIA = 325,                /* SETMEDIA  */
    SHOWMEDIA = 326,               /* SHOWMEDIA  */
    DATABASE = 327,                /* DATABASE  */
    EARLIER = 328,                 /* EARLIER  */
    GETASSIGN = 329,               /* GETASSIGN  */
    GETDEVICE = 330,               /* GETDEVICE  */
    GETDISKSPACE = 331,            /* GETDISKSPACE  */
    GETENV = 332,                  /* GETENV  */
    GETSIZE = 333,                 /* GETSIZE  */
    GETSUM = 334,                  /* GETSUM  */
    GETVERSION = 335,              /* GETVERSION  */
    ICONINFO = 336,                /* ICONINFO  */
    QUERYDISPLAY = 337,            /* QUERYDISPLAY  */
    CUS = 338,                     /* CUS  */
    DCL = 339,                     /* DCL  */
    ASKBOOL = 340,                 /* ASKBOOL  */
    ASKCHOICE = 341,               /* ASKCHOICE  */
    ASKDIR = 342,                  /* ASKDIR  */
    ASKDISK = 343,                 /* ASKDISK  */
    ASKFILE = 344,                 /* ASKFILE  */
    ASKNUMBER = 345,               /* ASKNUMBER  */
    ASKOPTIONS = 346,              /* ASKOPTIONS  */
    ASKSTRING = 347,               /* ASKSTRING  */
    CAT = 348,                     /* CAT  */
    FMT = 349,                     /* FMT  */
    PATHONLY = 350,                /* PATHONLY  */
    PATMATCH = 351,                /* PATMATCH  */
    STRLEN = 352,                  /* STRLEN  */
    SUBSTR = 353,                  /* SUBSTR  */
    TACKON = 354,                  /* TACKON  */
    SET = 355,                     /* SET  */
    SYMBOLSET = 356,               /* SYMBOLSET  */
    SYMBOLVAL = 357,               /* SYMBOLVAL  */
    OPENWBOBJECT = 358,            /* OPENWBOBJECT  */
    SHOWWBOBJECT = 359,            /* SHOWWBOBJECT  */
    CLOSEWBOBJECT = 360,           /* CLOSEWBOBJECT  */
    ALL = 361,                     /* ALL  */
    APPEND = 362,                  /* APPEND  */
    ASSIGNS = 363,                 /* ASSIGNS  */
    BACK = 364,                    /* BACK  */
    CHOICES = 365,                 /* CHOICES  */
    COMMAND = 366,                 /* COMMAND  */
    COMPRESSION = 367,             /* COMPRESSION  */
    CONFIRM = 368,                 /* CONFIRM  */
    DEFAULT = 369,                 /* DEFAULT  */
    DELOPTS = 370,                 /* DELOPTS  */
    DEST = 371,                    /* DEST  */
    DISK = 372,                    /* DISK  */
    FILES = 373,                   /* FILES  */
    FONTS = 374,                   /* FONTS  */
    GETDEFAULTTOOL = 375,          /* GETDEFAULTTOOL  */
    GETPOSITION = 376,             /* GETPOSITION  */
    GETSTACK = 377,                /* GETSTACK  */
    GETTOOLTYPE = 378,             /* GETTOOLTYPE  */
    HELP = 379,                    /* HELP  */
    INFOS = 380,                   /* INFOS  */
    UNTERM = 381,                  /* "unterminated string"  */
    BSLASH = 382,                  /* "backslash outside a string"  */
    INCLUDE = 383,                 /* INCLUDE  */
    NEWNAME = 384,                 /* NEWNAME  */
    NEWPATH = 385,                 /* NEWPATH  */
    NOGAUGE = 386,                 /* NOGAUGE  */
    NOPOSITION = 387,              /* NOPOSITION  */
    NOREQ = 388,                   /* NOREQ  */
    OPTIONAL = 389,                /* OPTIONAL  */
    OVERRIDE = 390,                /* OVERRIDE  */
    PATTERN = 391,                 /* PATTERN  */
    PROMPT = 392,                  /* PROMPT  */
    QUIET = 393,                   /* QUIET  */
    RANGE = 394,                   /* RANGE  */
    RESIDENT = 395,                /* RESIDENT  */
    SAFE = 396,                    /* SAFE  */
    SETDEFAULTTOOL = 397,          /* SETDEFAULTTOOL  */
    SETPOSITION = 398,             /* SETPOSITION  */
    SETSTACK = 399,                /* SETSTACK  */
    SETTOOLTYPE = 400,             /* SETTOOLTYPE  */
    SOURCE = 401,                  /* SOURCE  */
    SWAPCOLORS = 402,              /* SWAPCOLORS  */
    UNIX = 403                     /* UNIX  */
  };
  typedef enum yytokentype yytoken_kind_t;
#endif

/* Value type.  */



int yyparse (yyscan_t scanner);

#endif /* !YY_YY_PARSER_H_INCLUDED  */
