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
    ESYM = 258,                    /* "SYM"  */
    LSYM = 259,                    /* LSYM  */
    ELOC = 260,                    /* ELOC  */
    LLOC = 261,                    /* LLOC  */
    STR = 262,                     /* STR  */
    OOM = 263,                     /* OOM  */
    INT = 264,                     /* INT  */
    HEX = 265,                     /* HEX  */
    BIN = 266,                     /* BIN  */
    EQ = 267,                      /* EQ  */
    GT = 268,                      /* GT  */
    GTE = 269,                     /* GTE  */
    LT = 270,                      /* LT  */
    LTE = 271,                     /* LTE  */
    NEQ = 272,                     /* NEQ  */
    IF = 273,                      /* IF  */
    SELECT = 274,                  /* SELECT  */
    UNTIL = 275,                   /* UNTIL  */
    WHILE = 276,                   /* WHILE  */
    TRACE = 277,                   /* TRACE  */
    RETRACE = 278,                 /* RETRACE  */
    ASTRAW = 279,                  /* ASTRAW  */
    ASBRAW = 280,                  /* ASBRAW  */
    ASBEVAL = 281,                 /* ASBEVAL  */
    EVAL = 282,                    /* EVAL  */
    OPTIONS = 283,                 /* OPTIONS  */
    EXECUTE = 284,                 /* EXECUTE  */
    REXX = 285,                    /* REXX  */
    RUN = 286,                     /* RUN  */
    SENDREXX = 287,                /* SENDREXX  */
    ABORT = 288,                   /* ABORT  */
    EXIT = 289,                    /* EXIT  */
    ONERROR = 290,                 /* ONERROR  */
    TRAP = 291,                    /* TRAP  */
    REBOOT = 292,                  /* REBOOT  */
    COPYFILES = 293,               /* COPYFILES  */
    COPYLIB = 294,                 /* COPYLIB  */
    DELETE = 295,                  /* DELETE  */
    EXISTS = 296,                  /* EXISTS  */
    EXPANDPATH = 297,              /* EXPANDPATH  */
    FILEONLY = 298,                /* FILEONLY  */
    FOREACH = 299,                 /* FOREACH  */
    MAKEASSIGN = 300,              /* MAKEASSIGN  */
    MAKEDIR = 301,                 /* MAKEDIR  */
    PROTECT = 302,                 /* PROTECT  */
    STARTUP = 303,                 /* STARTUP  */
    TEXTFILE = 304,                /* TEXTFILE  */
    TOOLTYPE = 305,                /* TOOLTYPE  */
    TRANSCRIPT = 306,              /* TRANSCRIPT  */
    RENAME = 307,                  /* RENAME  */
    COMPLETE = 308,                /* COMPLETE  */
    DEBUG = 309,                   /* DEBUG  */
    MESSAGE = 310,                 /* MESSAGE  */
    USER = 311,                    /* USER  */
    WELCOME = 312,                 /* WELCOME  */
    WORKING = 313,                 /* WORKING  */
    AND = 314,                     /* AND  */
    BITAND = 315,                  /* BITAND  */
    BITNOT = 316,                  /* BITNOT  */
    BITOR = 317,                   /* BITOR  */
    BITXOR = 318,                  /* BITXOR  */
    NOT = 319,                     /* NOT  */
    IN = 320,                      /* IN  */
    OR = 321,                      /* OR  */
    SHIFTLEFT = 322,               /* SHIFTLEFT  */
    SHIFTRIGHT = 323,              /* SHIFTRIGHT  */
    XOR = 324,                     /* XOR  */
    BACKDROP = 325,                /* BACKDROP  */
    CLOSEMEDIA = 326,              /* CLOSEMEDIA  */
    EFFECT = 327,                  /* EFFECT  */
    SETMEDIA = 328,                /* SETMEDIA  */
    SHOWMEDIA = 329,               /* SHOWMEDIA  */
    DATABASE = 330,                /* DATABASE  */
    EARLIER = 331,                 /* EARLIER  */
    GETASSIGN = 332,               /* GETASSIGN  */
    GETDEVICE = 333,               /* GETDEVICE  */
    GETDISKSPACE = 334,            /* GETDISKSPACE  */
    GETENV = 335,                  /* GETENV  */
    GETSIZE = 336,                 /* GETSIZE  */
    GETSUM = 337,                  /* GETSUM  */
    GETVERSION = 338,              /* GETVERSION  */
    ICONINFO = 339,                /* ICONINFO  */
    QUERYDISPLAY = 340,            /* QUERYDISPLAY  */
    CUS = 341,                     /* CUS  */
    DCL = 342,                     /* DCL  */
    ASKBOOL = 343,                 /* ASKBOOL  */
    ASKCHOICE = 344,               /* ASKCHOICE  */
    ASKDIR = 345,                  /* ASKDIR  */
    ASKDISK = 346,                 /* ASKDISK  */
    ASKFILE = 347,                 /* ASKFILE  */
    ASKNUMBER = 348,               /* ASKNUMBER  */
    ASKOPTIONS = 349,              /* ASKOPTIONS  */
    ASKSTRING = 350,               /* ASKSTRING  */
    CAT = 351,                     /* CAT  */
    FMT = 352,                     /* FMT  */
    PATHONLY = 353,                /* PATHONLY  */
    PATMATCH = 354,                /* PATMATCH  */
    STRLEN = 355,                  /* STRLEN  */
    SUBSTR = 356,                  /* SUBSTR  */
    TACKON = 357,                  /* TACKON  */
    SET = 358,                     /* SET  */
    SYMBOLSET = 359,               /* SYMBOLSET  */
    SYMBOLVAL = 360,               /* SYMBOLVAL  */
    OPENWBOBJECT = 361,            /* OPENWBOBJECT  */
    SHOWWBOBJECT = 362,            /* SHOWWBOBJECT  */
    CLOSEWBOBJECT = 363,           /* CLOSEWBOBJECT  */
    ALL = 364,                     /* ALL  */
    APPEND = 365,                  /* APPEND  */
    ASSIGNS = 366,                 /* ASSIGNS  */
    BACK = 367,                    /* BACK  */
    CHOICES = 368,                 /* CHOICES  */
    COMMAND = 369,                 /* COMMAND  */
    COMPRESSION = 370,             /* COMPRESSION  */
    CONFIRM = 371,                 /* CONFIRM  */
    DEFAULT = 372,                 /* DEFAULT  */
    DELOPTS = 373,                 /* DELOPTS  */
    DEST = 374,                    /* DEST  */
    DISK = 375,                    /* DISK  */
    FILES = 376,                   /* FILES  */
    FONTS = 377,                   /* FONTS  */
    GETDEFAULTTOOL = 378,          /* GETDEFAULTTOOL  */
    GETPOSITION = 379,             /* GETPOSITION  */
    GETSTACK = 380,                /* GETSTACK  */
    GETTOOLTYPE = 381,             /* GETTOOLTYPE  */
    HELP = 382,                    /* HELP  */
    INFOS = 383,                   /* INFOS  */
    UNTERM = 384,                  /* "unterminated string"  */
    BSLASH = 385,                  /* "backslash outside a string"  */
    INCLUDE = 386,                 /* INCLUDE  */
    NEWNAME = 387,                 /* NEWNAME  */
    NEWPATH = 388,                 /* NEWPATH  */
    NOGAUGE = 389,                 /* NOGAUGE  */
    NOPOSITION = 390,              /* NOPOSITION  */
    NOREQ = 391,                   /* NOREQ  */
    OPTIONAL = 392,                /* OPTIONAL  */
    OVERRIDE = 393,                /* OVERRIDE  */
    PATTERN = 394,                 /* PATTERN  */
    PROMPT = 395,                  /* PROMPT  */
    QUIET = 396,                   /* QUIET  */
    RANGE = 397,                   /* RANGE  */
    RESIDENT = 398,                /* RESIDENT  */
    SAFE = 399,                    /* SAFE  */
    SETDEFAULTTOOL = 400,          /* SETDEFAULTTOOL  */
    SETPOSITION = 401,             /* SETPOSITION  */
    SETSTACK = 402,                /* SETSTACK  */
    SETTOOLTYPE = 403,             /* SETTOOLTYPE  */
    SOURCE = 404,                  /* SOURCE  */
    SWAPCOLORS = 405,              /* SWAPCOLORS  */
    UNIX = 406                     /* UNIX  */
  };
  typedef enum yytokentype yytoken_kind_t;
#endif

/* Value type.  */



int yyparse (yyscan_t scanner);

#endif /* !YY_YY_PARSER_H_INCLUDED  */
