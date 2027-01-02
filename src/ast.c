#include "ast.h"

#include <string.h>

#include "mem.h"

/* ---- memory ---- */

void expr_free(Expr *expr) {
    if (expr == NULL) {
        return;
    }
    switch (expr->kind) {
    case EXPR_UNARY:
        expr_free(expr->as.unary.operand);
        break;
    case EXPR_BINARY:
        expr_free(expr->as.binary.left);
        expr_free(expr->as.binary.right);
        break;
    default:
        break;
    }
    free(expr);
}

void stmt_free(Stmt *stmt) {
    if (stmt == NULL) {
        return;
    }
    expr_free(stmt->expr);
    program_free(stmt->body);
    stmt_free(stmt->other);
    free(stmt);
}

Program *program_new(void) {
    Program *program = kryon_malloc(sizeof *program);
    program->items = NULL;
    program->count = 0;
    program->cap = 0;
    return program;
}

void program_push(Program *program, Stmt *stmt) {
    if (program->count == program->cap) {
        program->cap = program->cap == 0 ? 8 : program->cap * 2;
        program->items =
            kryon_realloc(program->items, program->cap * sizeof *program->items);
    }
    program->items[program->count++] = stmt;
}

void program_free(Program *program) {
    if (program == NULL) {
        return;
    }
    for (size_t i = 0; i < program->count; i++) {
        stmt_free(program->items[i]);
    }
    free(program->items);
    free(program);
}

/* ---- a tiny growable string ---- */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_init(StrBuf *sb) {
    sb->cap = 64;
    sb->len = 0;
    sb->data = kryon_malloc(sb->cap);
    sb->data[0] = '\0';
}

static void sb_append(StrBuf *sb, const char *s, size_t n) {
    if (sb->len + n + 1 > sb->cap) {
        while (sb->len + n + 1 > sb->cap) {
            sb->cap *= 2;
        }
        sb->data = kryon_realloc(sb->data, sb->cap);
    }
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

static void sb_puts(StrBuf *sb, const char *s) {
    sb_append(sb, s, strlen(s));
}

/* ---- printing ---- */

const char *op_symbol(TokenType op) {
    switch (op) {
    case TOK_PLUS:    return "+";
    case TOK_MINUS:   return "-";
    case TOK_STAR:    return "*";
    case TOK_SLASH:   return "/";
    case TOK_PERCENT: return "%";
    case TOK_EQ:      return "==";
    case TOK_NE:      return "!=";
    case TOK_LT:      return "<";
    case TOK_LE:      return "<=";
    case TOK_GT:      return ">";
    case TOK_GE:      return ">=";
    case TOK_BANG:    return "!";
    case TOK_AND:     return "&&";
    case TOK_OR:      return "||";
    default:          return "?";
    }
}

static void write_expr(StrBuf *sb, const Expr *e) {
    switch (e->kind) {
    case EXPR_INT:
    case EXPR_FLOAT:
    case EXPR_STRING:
    case EXPR_IDENT:
        sb_append(sb, e->as.text.start, e->as.text.length);
        break;
    case EXPR_UNARY:
        sb_puts(sb, "(");
        sb_puts(sb, op_symbol(e->as.unary.op));
        sb_puts(sb, " ");
        write_expr(sb, e->as.unary.operand);
        sb_puts(sb, ")");
        break;
    case EXPR_BINARY:
        sb_puts(sb, "(");
        sb_puts(sb, op_symbol(e->as.binary.op));
        sb_puts(sb, " ");
        write_expr(sb, e->as.binary.left);
        sb_puts(sb, " ");
        write_expr(sb, e->as.binary.right);
        sb_puts(sb, ")");
        break;
    }
}

char *expr_to_string(const Expr *expr) {
    StrBuf sb;
    sb_init(&sb);
    write_expr(&sb, expr);
    return sb.data;
}

static void write_stmt(StrBuf *sb, const Stmt *s) {
    switch (s->kind) {
    case STMT_LET:
    case STMT_ASSIGN:
        sb_puts(sb, s->kind == STMT_ASSIGN ? "(= "
                    : s->is_mut            ? "(let mut "
                                           : "(let ");
        sb_append(sb, s->name, s->name_length);
        sb_puts(sb, " ");
        write_expr(sb, s->expr);
        sb_puts(sb, ")");
        break;
    case STMT_EXPR:
        write_expr(sb, s->expr);
        break;
    case STMT_BLOCK:
        sb_puts(sb, "(block");
        for (size_t i = 0; i < s->body->count; i++) {
            sb_puts(sb, " ");
            write_stmt(sb, s->body->items[i]);
        }
        sb_puts(sb, ")");
        break;
    case STMT_IF: {
        Stmt then = {.kind = STMT_BLOCK, .body = s->body};
        sb_puts(sb, "(if ");
        write_expr(sb, s->expr);
        sb_puts(sb, " ");
        write_stmt(sb, &then);
        if (s->other != NULL) {
            sb_puts(sb, " ");
            write_stmt(sb, s->other);
        }
        sb_puts(sb, ")");
        break;
    }
    }
}

char *program_to_string(const Program *program) {
    StrBuf sb;
    sb_init(&sb);
    for (size_t i = 0; i < program->count; i++) {
        write_stmt(&sb, program->items[i]);
        sb_puts(&sb, "\n");
    }
    return sb.data;
}
