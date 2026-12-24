#include "eval.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "mem.h"

/* ---- helpers ---- */

static bool rt_fail(RuntimeError *err, int line, int col, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(err->message, sizeof err->message, fmt, args);
    va_end(args);
    err->line = line;
    err->col = col;
    return false;
}

static Value make_int(int64_t i) {
    Value v;
    v.type = VAL_INT;
    v.as.i = i;
    return v;
}

static Value make_float(double f) {
    Value v;
    v.type = VAL_FLOAT;
    v.as.f = f;
    return v;
}

static Value make_bool(bool b) {
    Value v;
    v.type = VAL_BOOL;
    v.as.b = b;
    return v;
}

static const char *type_name(Value v) {
    switch (v.type) {
    case VAL_INT:   return "int";
    case VAL_FLOAT: return "float";
    case VAL_BOOL:  return "bool";
    case VAL_STRING: return "string";
    }
    return "?";
}

static bool is_number(Value v) {
    return v.type == VAL_INT || v.type == VAL_FLOAT;
}

static double to_double(Value v) {
    return v.type == VAL_INT ? (double)v.as.i : v.as.f;
}

void value_format(Value value, char *buf, size_t cap) {
    switch (value.type) {
    case VAL_INT:
        snprintf(buf, cap, "%lld", (long long)value.as.i);
        break;
    case VAL_STRING:
        snprintf(buf, cap, "%.*s", (int)value.as.s.length, value.as.s.data);
        break;
    case VAL_BOOL:
        snprintf(buf, cap, "%s", value.as.b ? "true" : "false");
        break;
    case VAL_FLOAT: {
        snprintf(buf, cap, "%.15g", value.as.f);
        /* A float always shows a dot, so 3.0 is not confused with the int 3. */
        size_t n = strlen(buf);
        if (strpbrk(buf, ".eni") == NULL && n + 3 <= cap) {
            memcpy(buf + n, ".0", 3);
        }
        break;
    }
    }
}

/* ---- variables ---- */

typedef struct {
    const char *name;
    size_t length;
    Value value;
    bool is_mut;
} Var;

struct Env {
    Var *vars;
    size_t count;
    size_t cap;
    /* Every string made while running; all are freed with the Env. */
    char **strings;
    size_t string_count;
    size_t string_cap;
};

Env *env_new(void) {
    Env *env = kryon_malloc(sizeof *env);
    env->vars = NULL;
    env->count = 0;
    env->cap = 0;
    env->strings = NULL;
    env->string_count = 0;
    env->string_cap = 0;
    return env;
}

void env_free(Env *env) {
    if (env == NULL) {
        return;
    }
    for (size_t i = 0; i < env->string_count; i++) {
        free(env->strings[i]);
    }
    free(env->strings);
    free(env->vars);
    free(env);
}

/* Searches from the newest variable, so a new `let x` hides an older one. */
static Var *env_find(Env *env, const char *name, size_t length) {
    for (size_t i = env->count; i > 0; i--) {
        Var *var = &env->vars[i - 1];
        if (var->length == length && memcmp(var->name, name, length) == 0) {
            return var;
        }
    }
    return NULL;
}

static void env_define(Env *env, const char *name, size_t length, Value value,
                       bool is_mut) {
    if (env->count == env->cap) {
        env->cap = env->cap == 0 ? 8 : env->cap * 2;
        env->vars = kryon_realloc(env->vars, env->cap * sizeof *env->vars);
    }
    Var *var = &env->vars[env->count++];
    var->name = name;
    var->length = length;
    var->value = value;
    var->is_mut = is_mut;
}

/* ---- strings ---- */

/* Returns room for `size` bytes that lives as long as the Env. */
static char *env_new_string(Env *env, size_t size) {
    if (env->string_count == env->string_cap) {
        env->string_cap = env->string_cap == 0 ? 8 : env->string_cap * 2;
        env->strings = kryon_realloc(env->strings,
                                     env->string_cap * sizeof *env->strings);
    }
    char *data = kryon_malloc(size == 0 ? 1 : size);
    env->strings[env->string_count++] = data;
    return data;
}

static Value make_string(const char *data, size_t length) {
    Value v;
    v.type = VAL_STRING;
    v.as.s.data = data;
    v.as.s.length = length;
    return v;
}

/* Removes the quotes and turns escapes into characters. The parser has
 * already rejected unknown escapes. */
static Value string_literal(Env *env, const Expr *e) {
    const char *src = e->as.text.start + 1;
    size_t n = e->as.text.length - 2;
    char *data = env_new_string(env, n);
    size_t length = 0;
    for (size_t i = 0; i < n; i++) {
        char c = src[i];
        if (c== '\\') {
            c = src[++i];
            if (c == 'n') {
                c = '\n';
            } else if (c == 't') {
                c = '\t';
            }
        }
        data[length++] = c;
    }
    return make_string(data, length);
}

static Value concat(Env *env, Value l, Value r) {
    size_t length = l.as.s.length + r.as.s.length;
    char *data = env_new_string(env, length);
    memcpy(data, l.as.s.data, l.as.s.length);
    memcpy(data + l.as.s.length, r.as.s.data, r.as.s.length);
    return make_string(data, length);
}

/* ---- literals ---- */

static bool int_literal(const Expr *e, Value *out, RuntimeError *err) {
    char buf[32];
    if (e->as.text.length >= sizeof buf) {
        return rt_fail(err, e->line, e->col, "integer literal is too large");
    }
    memcpy(buf, e->as.text.start, e->as.text.length);
    buf[e->as.text.length] = '\0';

    errno = 0;
    long long value = strtoll(buf, NULL, 10);
    if (errno == ERANGE) {
        return rt_fail(err, e->line, e->col, "integer literal is too large");
    }
    *out = make_int((int64_t)value);
    return true;
}

static bool float_literal(const Expr *e, Value *out, RuntimeError *err) {
    char buf[64];
    if (e->as.text.length >= sizeof buf) {
        return rt_fail(err, e->line, e->col, "float literal is too large");
    }
    memcpy(buf, e->as.text.start, e->as.text.length);
    buf[e->as.text.length] = '\0';

    errno = 0;
    double value = strtod(buf, NULL);
    if (errno == ERANGE) {
        return rt_fail(err, e->line, e->col, "float literal is too large");
    }
    *out = make_float(value);
    return true;
}

/* ---- arithmetic ---- */

static bool overflow(const Expr *e, RuntimeError *err) {
    return rt_fail(err, e->line, e->col, "integer overflow");
}

static bool mul_overflows(int64_t a, int64_t b) {
    if (a > 0) {
        if (b > 0) {
            return a > INT64_MAX / b;
        }
        return b < INT64_MIN / a;
    }
    if (b > 0) {
        return a < INT64_MIN / b;
    }
    return a != 0 && b < INT64_MAX / a;
}

static bool int_arith(const Expr *e, TokenType op, int64_t a, int64_t b,
                      Value *out, RuntimeError *err) {
    int64_t r = 0;
    switch (op) {
    case TOK_PLUS:
        if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) {
            return overflow(e, err);
        }
        r = a + b;
        break;
    case TOK_MINUS:
        if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b)) {
            return overflow(e, err);
        }
        r = a - b;
        break;
    case TOK_STAR:
        if (mul_overflows(a, b)) {
            return overflow(e, err);
        }
        r = a * b;
        break;
    case TOK_SLASH:
        if (b == 0) {
            return rt_fail(err, e->line, e->col, "division by zero");
        }
        if (a == INT64_MIN && b == -1) {
            return overflow(e, err);
        }
        r = a/ b; /* rounds toward zero */
        break;
    case TOK_PERCENT:
        if (b == 0) {
            return rt_fail(err, e->line, e->col, "modulo by zero");
        }
        r = (b == -1) ? 0 : a % b; /* the sign follows the left side */
        break;
    default:
        return rt_fail(err, e->line, e->col, "unknown operator");
    }
    *out = make_int(r);
    return true;
}

static bool float_arith(const Expr *e, TokenType op, double a, double b,
                        Value *out, RuntimeError *err) {
    double r = 0;
    switch (op) {
    case TOK_PLUS:
        r = a + b;
        break;
    case TOK_MINUS:
        r = a - b;
        break;
    case TOK_STAR:
        r = a * b;
        break;
    case TOK_SLASH:
        if (b == 0.0) {
            return rt_fail(err, e->line, e->col, "division by zero");
        }
        r = a / b;
        break;
    case TOK_PERCENT:
        return rt_fail(err, e->line, e->col, "operator '%%' needs integers");
    default:
        return rt_fail(err, e->line, e->col, "unknown operator");
    }
    *out = make_float(r);
    return true;
}

static bool compare_numbers(TokenType op, Value l, Value r) {
    if (l.type == VAL_INT && r.type == VAL_INT) {
        int64_t a = l.as.i;
        int64_t b = r.as.i;
        switch (op) {
        case TOK_LT: return a < b;
        case TOK_LE: return a <= b;
        case TOK_GT: return a > b;
        case TOK_GE: return a >= b;
        case TOK_EQ: return a == b;
        default:     return a != b;
        }
    }
    double a = to_double(l);
    double b = to_double(r);
    switch (op) {
    case TOK_LT: return a < b;
    case TOK_LE: return a <= b;
    case TOK_GT: return a > b;
    case TOK_GE: return a >= b;
    case TOK_EQ: return a == b;
    default:     return a != b;
    }
}

/* ---- expressions ---- */

static bool eval_unary(Env *env, const Expr *e, Value *out, RuntimeError *err) {
    Value v;
    if (!eval_expr(env, e->as.unary.operand, &v, err)) {
        return false;
    }

    if (e->as.unary.op == TOK_BANG) {
        if (v.type != VAL_BOOL) {
            return rt_fail(err, e->line, e->col,
                           "operator '!' needs a bool, got %s", type_name(v));
        }
        *out = make_bool(!v.as.b);
        return true;
    }

    if (v.type == VAL_INT) {
        if (v.as.i == INT64_MIN) {
            return overflow(e, err);
        }
        *out = make_int(-v.as.i);
        return true;
    }
    if (v.type == VAL_FLOAT) {
        *out = make_float(-v.as.f);
        return true;
    }
    return rt_fail(err, e->line, e->col, "operator '-' needs a number, got %s",
                   type_name(v));
}

static bool eval_logic(Env *env, const Expr *e, Value *out, RuntimeError *err) {
    TokenType op = e->as.binary.op;
    const Expr *left = e->as.binary.left;
    const Expr *right = e->as.binary.right;
    Value l, r;

    if (!eval_expr(env, left, &l, err)) {
        return false;
    }
    if (l.type != VAL_BOOL) {
        return rt_fail(err, left->line, left->col,
                       "operator '%s' needs bools, got %s", op_symbol(op),
                       type_name(l));
    }

    /* Short-circuit: the right side is skipped when the left decides. */
    if (op == TOK_AND ? !l.as.b : l.as.b) {
        *out = l;
        return true;
    }

    if (!eval_expr(env, right, &r, err)) {
        return false;
    }
    if (r.type != VAL_BOOL) {
        return rt_fail(err, right->line, right->col,
                       "operator '%s' needs bools, got %s", op_symbol(op),
                       type_name(r));
    }
    *out = r;
    return true;
}

static bool eval_binary(Env *env, const Expr *e, Value *out, RuntimeError *err) {
    TokenType op = e->as.binary.op;
    if (op == TOK_AND || op == TOK_OR) {
        return eval_logic(env, e, out, err);
    }

    Value l, r;
    if (!eval_expr(env, e->as.binary.left, &l, err) ||
        !eval_expr(env, e->as.binary.right, &r, err)) {
        return false;
    }

    if (op == TOK_PLUS && l.type == VAL_STRING && r.type == VAL_STRING) {
        *out = concat(env, l, r);
        return true;
    }

    switch (op) {
    case TOK_PLUS:
    case TOK_MINUS:
    case TOK_STAR:
    case TOK_SLASH:
    case TOK_PERCENT:
        if (!is_number(l) || !is_number(r)) {
            return rt_fail(err, e->line, e->col,
                           "operator '%s' needs numbers, got %s and %s",
                           op_symbol(op), type_name(l), type_name(r));
        }
        if (l.type == VAL_INT && r.type == VAL_INT) {
            return int_arith(e, op, l.as.i, r.as.i, out, err);
        }
        return float_arith(e, op, to_double(l), to_double(r), out, err);

    case TOK_EQ:
    case TOK_NE:
        if (is_number(l) && is_number(r)) {
            *out = make_bool(compare_numbers(op, l, r));
        } else if (l.type == VAL_BOOL && r.type == VAL_BOOL) {
            *out = make_bool(op == TOK_EQ ? l.as.b == r.as.b : l.as.b != r.as.b);
        } else if (l.type == VAL_STRING && r.type == VAL_STRING) {
            bool same = l.as.s.length == r.as.s.length &&
                        memcmp(l.as.s.data, r.as.s.data, l.as.s.length) == 0;
            *out = make_bool(op == TOK_EQ ? same : !same);
        } else {
            return rt_fail(err, e->line, e->col, "cannot compare %s with %s",
                           type_name(l), type_name(r));
        }
        return true;

    case TOK_LT:
    case TOK_LE:
    case TOK_GT:
    case TOK_GE:
        if (!is_number(l) || !is_number(r)) {
            return rt_fail(err, e->line, e->col,
                           "operator '%s' needs numbers, got %s and %s",
                           op_symbol(op), type_name(l), type_name(r));
        }
        *out = make_bool(compare_numbers(op, l, r));
        return true;

    default:
        return rt_fail(err, e->line, e->col, "unknown operator");
    }
}

bool eval_expr(Env *env, const Expr *expr, Value *out, RuntimeError *err) {
    switch (expr->kind) {
    case EXPR_INT:
        return int_literal(expr, out, err);
    case EXPR_FLOAT:
        return float_literal(expr, out, err);
    case EXPR_STRING:
        *out = string_literal(env, expr);
        return true;
    case EXPR_IDENT: {
        Var *var = env_find(env, expr->as.text.start, expr->as.text.length);
        if (var == NULL) {
            return rt_fail(err, expr->line, expr->col,
                           "undefined variable '%.*s'",
                           (int)expr->as.text.length, expr->as.text.start);
        }
        *out = var->value;
        return true;
    }
    case EXPR_UNARY:
        return eval_unary(env, expr, out, err);
    case EXPR_BINARY:
        return eval_binary(env, expr, out, err);
    }
    return rt_fail(err, expr->line, expr->col, "unknown expression");
}

/* ---- statements ---- */

bool exec_stmt(Env *env, const Stmt *stmt, FILE *out, RuntimeError *err) {
    Value v;
    if (!eval_expr(env, stmt->expr, &v, err)) {
        return false;
    }

    switch (stmt->kind) {
    case STMT_LET:
        env_define(env, stmt->name, stmt->name_length, v, stmt->is_mut);
        return true;

    case STMT_ASSIGN: {
        Var *var = env_find(env, stmt->name, stmt->name_length);
        if (var == NULL) {
            return rt_fail(err, stmt->line, stmt->col,
                           "undefined variable '%.*s'", (int)stmt->name_length,
                           stmt->name);
        }
        if (!var->is_mut) {
            return rt_fail(err, stmt->line, stmt->col,
                           "cannot assign to immutable variable '%.*s'",
                           (int)stmt->name_length, stmt->name);
        }
        var->value = v;
        return true;
    }

    case STMT_EXPR:
        if (out != NULL && v.type == VAL_STRING) {
            fwrite(v.as.s.data, 1, v.as.s.length, out);
            fputc('\n', out);
        } else if (out != NULL) {
            char buf[VALUE_FORMAT_MAX];
            value_format(v, buf, sizeof buf);
            fprintf(out, "%s\n", buf);
        }
        return true;
    }
    return true;
}

bool run_program(const Program *program, FILE *out, RuntimeError *err) {
    Env *env = env_new();
    bool ok = true;
    for (size_t i = 0; ok && i < program->count; i++) {
        ok = exec_stmt(env, program->items[i], out, err);
    }
    env_free(env);
    return ok;
}
