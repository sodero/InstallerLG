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
    ABORT = 286,                   /* ABORT  */
    EXIT = 287,                    /* EXIT  */
    ONERROR = 288,                 /* ONERROR  */
    TRAP = 289,                    /* TRAP  */
    REBOOT = 290,                  /* REBOOT  */
    COPYFILES = 291,               /* COPYFILES  */
    COPYLIB = 292,                 /* COPYLIB  */
    DELETE = 293,                  /* DELETE  */
    EXISTS = 294,                  /* EXISTS  */
    EXPANDPATH = 295,              /* EXPANDPATH  */
    FILEONLY = 296,                /* FILEONLY  */
    FOREACH = 297,                 /* FOREACH  */
    MAKEASSIGN = 298,              /* MAKEASSIGN  */
    MAKEDIR = 299,                 /* MAKEDIR  */
    PROTECT = 300,                 /* PROTECT  */
    STARTUP = 301,                 /* STARTUP  */
    TEXTFILE = 302,                /* TEXTFILE  */
    TOOLTYPE = 303,                /* TOOLTYPE  */
    TRANSCRIPT = 304,              /* TRANSCRIPT  */
    RENAME = 305,                  /* RENAME  */
    COMPLETE = 306,                /* COMPLETE  */
    DEBUG = 307,                   /* DEBUG  */
    MESSAGE = 308,                 /* MESSAGE  */
    USER = 309,                    /* USER  */
    WELCOME = 310,                 /* WELCOME  */
    WORKING = 311,                 /* WORKING  */
    AND = 312,                     /* AND  */
    BITAND = 313,                  /* BITAND  */
    BITNOT = 314,                  /* BITNOT  */
    BITOR = 315,                   /* BITOR  */
    BITXOR = 316,                  /* BITXOR  */
    NOT = 317,                     /* NOT  */
    IN = 318,                      /* IN  */
    OR = 319,                      /* OR  */
    SHIFTLEFT = 320,               /* SHIFTLEFT  */
    SHIFTRIGHT = 321,              /* SHIFTRIGHT  */
    XOR = 322,                     /* XOR  */
    BACKDROP = 323,                /* BACKDROP  */
    CLOSEMEDIA = 324,              /* CLOSEMEDIA  */
    EFFECT = 325,                  /* EFFECT  */
    SETMEDIA = 326,                /* SETMEDIA  */
    SHOWMEDIA = 327,               /* SHOWMEDIA  */
    DATABASE = 328,                /* DATABASE  */
    EARLIER = 329,                 /* EARLIER  */
    GETASSIGN = 330,               /* GETASSIGN  */
    GETDEVICE = 331,               /* GETDEVICE  */
    GETDISKSPACE = 332,            /* GETDISKSPACE  */
    GETENV = 333,                  /* GETENV  */
    GETSIZE = 334,                 /* GETSIZE  */
    GETSUM = 335,                  /* GETSUM  */
    GETVERSION = 336,              /* GETVERSION  */
    ICONINFO = 337,                /* ICONINFO  */
    QUERYDISPLAY = 338,            /* QUERYDISPLAY  */
    CUS = 339,                     /* CUS  */
    DCL = 340,                     /* DCL  */
    ASKBOOL = 341,                 /* ASKBOOL  */
    ASKCHOICE = 342,               /* ASKCHOICE  */
    ASKDIR = 343,                  /* ASKDIR  */
    ASKDISK = 344,                 /* ASKDISK  */
    ASKFILE = 345,                 /* ASKFILE  */
    ASKNUMBER = 346,               /* ASKNUMBER  */
    ASKOPTIONS = 347,              /* ASKOPTIONS  */
    ASKSTRING = 348,               /* ASKSTRING  */
    CAT = 349,                     /* CAT  */
    FMT = 350,                     /* FMT  */
    PATHONLY = 351,                /* PATHONLY  */
    PATMATCH = 352,                /* PATMATCH  */
    STRLEN = 353,                  /* STRLEN  */
    SUBSTR = 354,                  /* SUBSTR  */
    TACKON = 355,                  /* TACKON  */
    SET = 356,                     /* SET  */
    SYMBOLSET = 357,               /* SYMBOLSET  */
    SYMBOLVAL = 358,               /* SYMBOLVAL  */
    OPENWBOBJECT = 359,            /* OPENWBOBJECT  */
    SHOWWBOBJECT = 360,            /* SHOWWBOBJECT  */
    CLOSEWBOBJECT = 361,           /* CLOSEWBOBJECT  */
    ALL = 362,                     /* ALL  */
    APPEND = 363,                  /* APPEND  */
    ASSIGNS = 364,                 /* ASSIGNS  */
    BACK = 365,                    /* BACK  */
    CHOICES = 366,                 /* CHOICES  */
    COMMAND = 367,                 /* COMMAND  */
    COMPRESSION = 368,             /* COMPRESSION  */
    CONFIRM = 369,                 /* CONFIRM  */
    DEFAULT = 370,                 /* DEFAULT  */
    DELOPTS = 371,                 /* DELOPTS  */
    DEST = 372,                    /* DEST  */
    DISK = 373,                    /* DISK  */
    FILES = 374,                   /* FILES  */
    FONTS = 375,                   /* FONTS  */
    GETDEFAULTTOOL = 376,          /* GETDEFAULTTOOL  */
    GETPOSITION = 377,             /* GETPOSITION  */
    GETSTACK = 378,                /* GETSTACK  */
    GETTOOLTYPE = 379,             /* GETTOOLTYPE  */
    HELP = 380,                    /* HELP  */
    INFOS = 381,                   /* INFOS  */
    UNTERM = 382,                  /* "unterminated string"  */
    BSLASH = 383,                  /* "backslash outside a string"  */
    INCLUDE = 384,                 /* INCLUDE  */
    NEWNAME = 385,                 /* NEWNAME  */
    NEWPATH = 386,                 /* NEWPATH  */
    NOGAUGE = 387,                 /* NOGAUGE  */
    NOPOSITION = 388,              /* NOPOSITION  */
    NOREQ = 389,                   /* NOREQ  */
    OPTIONAL = 390,                /* OPTIONAL  */
    OVERRIDE = 391,                /* OVERRIDE  */
    PATTERN = 392,                 /* PATTERN  */
    PROMPT = 393,                  /* PROMPT  */
    QUIET = 394,                   /* QUIET  */
    RANGE = 395,                   /* RANGE  */
    RESIDENT = 396,                /* RESIDENT  */
    SAFE = 397,                    /* SAFE  */
    SETDEFAULTTOOL = 398,          /* SETDEFAULTTOOL  */
    SETPOSITION = 399,             /* SETPOSITION  */
    SETSTACK = 400,                /* SETSTACK  */
    SETTOOLTYPE = 401,             /* SETTOOLTYPE  */
    SOURCE = 402,                  /* SOURCE  */
    SWAPCOLORS = 403,              /* SWAPCOLORS  */
    UNIX = 404                     /* UNIX  */
  };
  typedef enum yytokentype yytoken_kind_t;
#endif

/* Value type.  */



int yyparse (yyscan_t scanner);

#endif /* !YY_YY_PARSER_H_INCLUDED  */
