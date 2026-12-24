#ifndef KRYON_PARSER_H
#define KRYON_PARSER_H

#include "ast.h"

typedef struct {
    char message[128];
    int line; /* 1-based */
    int col;  /* 1-based */
} ParseError;

/*
 * Grammar (Day 4)
 *
 *   program   := statement* EOF
 *   statement := "let" ["mut"] IDENT "=" expr ";"
 *              | expr ";"
 *   expr      := numbers, names, unary - and !, binary operators, ( expr )
 *
 * AST nodes point into `src`, so the source text must stat alive until the
 * AST is freed. On error the funcations return NULL and fill in `err`.
 * Parsing stops at the first error.
 */
Program *parse_program(const char *src, ParseError *err);

/* Parses one expression and requires the input to end after it.  */
Expr *parse_expression(const char *scr, ParseError *err);

#endif
