#ifndef KRYON_AST_H
#define KRYON_AST_H

#include <stdbool.h>
#include <stddef.h>

#include "lexer.h"

/* ---- expressions ---- */

typedef enum {
    EXPR_INT,
    EXPR_FLOAT,
    EXPR_STRING,
    EXPR_IDENT,
    EXPR_UNARY,
    EXPR_BINARY
} ExprKind;

typedef struct Expr Expr;

struct Expr {
    ExprKind kind;
    int line;
    int col;
    union {
        /* EXPR_INT, EXPR_FLOAT, EXPR_IDENT: points into the source text  */
      struct {
          const char *start;
          size_t length;
      } text;
      struct {
          TokenType op; /* TOK_MINUS or TOK_BANG */
          Expr *operand;
      } unary;
      struct {
        TokenType op;
        Expr *left;
        Expr *right;
      } binary;
    } as;
};

/* ---- statements ---- */

typedef enum {
    STMT_LET,     /* let [mut] name = expr; */
    STMT_ASSIGN,  /* name = expr; */
    STMT_EXPR,    /* expr; */
    STMT_IF,      /* if expr { body } else other */
    STMT_BLOCK    /* { body }, only after `else` */
} StmtKind;

struct Program;

typedef struct Stmt  {
    StmtKind kind;
    int line;
    int col;
    bool is_mut;            /* STMT_LET only  */
    const char *name;       /* STMT_LET and STMT_ASSIGN, points into the source text  */
    size_t name_length;     /* STMT_LET and STMT_ASSIGN */
    Expr *expr;             /* the initializer, the new value, or the expression, or the condition */
    struct Program *body;   /* STMT_IF and STMT_BLOCK: statements in braces */
    struct Stmt *other;     /* STMT_IF: the `else` part (block or if), or NULL */
} Stmt;

typedef struct Program  {
    Stmt **items;
    size_t count;
    size_t cap;
} Program;

/* ---- memory ---- */

Program *program_new(void);
void program_push(Program *program, Stmt *stmt);
void program_free(Program *program);
void stmt_free(Stmt *stmt);
void expr_free(Expr *expr);

/* ---- printing (s-expressions, used by `kryon parse` and the tests) ---- */

/* The source text of an operator token, like "+" or "&&". */
const char *op_symbol(TokenType op);

/* Returns a new string; the caller frees it. No trailing newline.  */
char *expr_to_string(const Expr *expr);

/* Returns a new string; the caller frees it. One statement per line.  */
char *program_to_string(const Program *program);

#endif
