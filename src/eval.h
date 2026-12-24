#ifndef KRYON_EVAL_H
#define KRYON_EVAL_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "ast.h"

typedef enum {
    VAL_INT,
    VAL_FLOAT,
    VAL_BOOL,
    VAL_STRING
} ValueType;

typedef struct {
    ValueType type;
    union {
        int64_t i;
        double f;
        bool b;
        struct {
            const char *data; /* owned by the Env, not NUL-terminated */
            size_t length;
        } s;
    } as;
} Value;

typedef struct {
    char message[128];
    int line; /* 1-based */
    int col;  /* 1-based */
} RuntimeError;

/* Size of the buffer that value_format() needs. */
#define VALUE_FORMAT_MAX 48

/* Writes the text of a value into `buf` (3, 3.5, 7.0, true, text). Long strings are cut to `cap`. */
void value_format(Value value, char *buf, size_t cap);

/* ---- variables ---- */

/* An Env holds the variables of a running program. Names point into the
 * source text, so the source must stay alive while the Env is used. */
typedef struct Env Env;

Env *env_new(void);
void env_free(Env *env);

/* ---- running code ---- */

/* Evaluates an expression. On error returns false and fills in `err`. */
bool eval_expr(Env *env, const Expr *expr, Value *out, RuntimeError *err);

/* Runs one statement. An expression statement prints its value to `out`
 * (pass NULL to skip printing). */
bool exec_stmt(Env *env, const Stmt *stmt, FILE *out, RuntimeError *err);

/* Runs a whole program in a fresh Env. Stops at the first runtime error. */
bool run_program(const Program *program, FILE *out, RuntimeError *err);

#endif
