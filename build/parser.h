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
    CLOSEMEDIA = 322,              /* CLOSEMEDIA  */
    EFFECT = 323,                  /* EFFECT  */
    SETMEDIA = 324,                /* SETMEDIA  */
    SHOWMEDIA = 325,               /* SHOWMEDIA  */
    DATABASE = 326,                /* DATABASE  */
    EARLIER = 327,                 /* EARLIER  */
    GETASSIGN = 328,               /* GETASSIGN  */
    GETDEVICE = 329,               /* GETDEVICE  */
    GETDISKSPACE = 330,            /* GETDISKSPACE  */
    GETENV = 331,                  /* GETENV  */
    GETSIZE = 332,                 /* GETSIZE  */
    GETSUM = 333,                  /* GETSUM  */
    GETVERSION = 334,              /* GETVERSION  */
    ICONINFO = 335,                /* ICONINFO  */
    QUERYDISPLAY = 336,            /* QUERYDISPLAY  */
    CUS = 337,                     /* CUS  */
    DCL = 338,                     /* DCL  */
    ASKBOOL = 339,                 /* ASKBOOL  */
    ASKCHOICE = 340,               /* ASKCHOICE  */
    ASKDIR = 341,                  /* ASKDIR  */
    ASKDISK = 342,                 /* ASKDISK  */
    ASKFILE = 343,                 /* ASKFILE  */
    ASKNUMBER = 344,               /* ASKNUMBER  */
    ASKOPTIONS = 345,              /* ASKOPTIONS  */
    ASKSTRING = 346,               /* ASKSTRING  */
    CAT = 347,                     /* CAT  */
    FMT = 348,                     /* FMT  */
    PATHONLY = 349,                /* PATHONLY  */
    PATMATCH = 350,                /* PATMATCH  */
    STRLEN = 351,                  /* STRLEN  */
    SUBSTR = 352,                  /* SUBSTR  */
    TACKON = 353,                  /* TACKON  */
    SET = 354,                     /* SET  */
    SYMBOLSET = 355,               /* SYMBOLSET  */
    SYMBOLVAL = 356,               /* SYMBOLVAL  */
    OPENWBOBJECT = 357,            /* OPENWBOBJECT  */
    SHOWWBOBJECT = 358,            /* SHOWWBOBJECT  */
    CLOSEWBOBJECT = 359,           /* CLOSEWBOBJECT  */
    ALL = 360,                     /* ALL  */
    APPEND = 361,                  /* APPEND  */
    ASSIGNS = 362,                 /* ASSIGNS  */
    BACK = 363,                    /* BACK  */
    CHOICES = 364,                 /* CHOICES  */
    COMMAND = 365,                 /* COMMAND  */
    COMPRESSION = 366,             /* COMPRESSION  */
    CONFIRM = 367,                 /* CONFIRM  */
    DEFAULT = 368,                 /* DEFAULT  */
    DELOPTS = 369,                 /* DELOPTS  */
    DEST = 370,                    /* DEST  */
    DISK = 371,                    /* DISK  */
    FILES = 372,                   /* FILES  */
    FONTS = 373,                   /* FONTS  */
    GETDEFAULTTOOL = 374,          /* GETDEFAULTTOOL  */
    GETPOSITION = 375,             /* GETPOSITION  */
    GETSTACK = 376,                /* GETSTACK  */
    GETTOOLTYPE = 377,             /* GETTOOLTYPE  */
    HELP = 378,                    /* HELP  */
    INFOS = 379,                   /* INFOS  */
    UNTERM = 380,                  /* "unterminated string"  */
    BSLASH = 381,                  /* "backslash outside a string"  */
    INCLUDE = 382,                 /* INCLUDE  */
    NEWNAME = 383,                 /* NEWNAME  */
    NEWPATH = 384,                 /* NEWPATH  */
    NOGAUGE = 385,                 /* NOGAUGE  */
    NOPOSITION = 386,              /* NOPOSITION  */
    NOREQ = 387,                   /* NOREQ  */
    OPTIONAL = 388,                /* OPTIONAL  */
    OVERRIDE = 389,                /* OVERRIDE  */
    PATTERN = 390,                 /* PATTERN  */
    PROMPT = 391,                  /* PROMPT  */
    QUIET = 392,                   /* QUIET  */
    RANGE = 393,                   /* RANGE  */
    RESIDENT = 394,                /* RESIDENT  */
    SAFE = 395,                    /* SAFE  */
    SETDEFAULTTOOL = 396,          /* SETDEFAULTTOOL  */
    SETPOSITION = 397,             /* SETPOSITION  */
    SETSTACK = 398,                /* SETSTACK  */
    SETTOOLTYPE = 399,             /* SETTOOLTYPE  */
    SOURCE = 400,                  /* SOURCE  */
    SWAPCOLORS = 401,              /* SWAPCOLORS  */
    UNIX = 402                     /* UNIX  */
  };
  typedef enum yytokentype yytoken_kind_t;
#endif

/* Value type.  */



int yyparse (yyscan_t scanner);

#endif /* !YY_YY_PARSER_H_INCLUDED  */
