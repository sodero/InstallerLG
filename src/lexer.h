//------------------------------------------------------------------------------
// lexer.h:
//
// InstallerLG tokenizer
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#ifndef LEXER_H_
#define LEXER_H_

#define LINE yyget_lineno(scanner)
#ifndef YY_TYPEDEF_YY_SCANNER_T
#define YY_TYPEDEF_YY_SCANNER_T
typedef void* yyscan_t;
#endif

typedef union
{
    int n;
    char *s;
    entry_p e;
} YYSTYPE;

int yyget_lineno(yyscan_t yyscanner);
void *yyget_extra(yyscan_t yyscanner);
int yylex(YYSTYPE * yylval_param ,yyscan_t yyscanner);
int yyerror(yyscan_t scanner, const char *err);
int yystray(yyscan_t scanner, entry_p nest);
int yytop(yyscan_t scanner, entry_p top);
void yywarn(yyscan_t scanner, entry_p arg, const char *err);

#endif
