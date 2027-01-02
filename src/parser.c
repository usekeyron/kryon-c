#include "parser.h"

#include <stdio.h>
#include <string.h>

#include "mem.h"

#define MAX_DEPTH 256 /* stops runaway recursion on input like "((((((..." */
#define BP_UNARY 7    /* binds tighter than every binary operator */

typedef struct {
    Lexer lexer;
    Token cur;
    ParseError *err;
    bool failed;
    int depth;
} Parser;

static void advance(Parser *p) {
    p->cur = lexer_next(&p->lexer);
}

static void init_parser(Parser *p, const char *src, ParseError *err) {
    err->message[0] = '\0';
    err->line = 0;
    err->col = 0;
    p->err = err;
    p->failed = false;
    p->depth = 0;
    lexer_init(&p->lexer, src);
    advance(p);
}

/* Records the first error only. */
static void fail(Parser *p, Token at, const char *message) {
    if (p->failed) {
        return;
    }
    p->failed = true;
    snprintf(p->err->message, sizeof p->err->message, "%s", message);
    p->err->line = at.line;
    p->err->col = at.col;
}

static bool expect(Parser *p, TokenType type, const char *message) {
    if (p->cur.type == type) {
        advance(p);
        return true;
    }
    fail(p, p->cur, message);
    return false;
}

static Expr *new_expr(ExprKind kind, Token at) {
    Expr *e = kryon_malloc(sizeof *e);
    memset(e, 0, sizeof *e);
    e->kind = kind;
    e->line = at.line;
    e->col = at.col;
    return e;
}

static Stmt *new_stmt(StmtKind kind, Token at) {
    Stmt *s = kryon_malloc(sizeof *s);
    memset(s, 0, sizeof *s);
    s->kind = kind;
    s->line = at.line;
    s->col = at.col;
    return s;
}

/* Binding power of a binary operator, or 0 if the token is not one. */
static int infix_bp(TokenType type) {
    switch (type) {
    case TOK_OR:      return 1;
    case TOK_AND:     return 2;
    case TOK_EQ:
    case TOK_NE:      return 3;
    case TOK_LT:
    case TOK_LE:
    case TOK_GT:
    case TOK_GE:      return 4;
    case TOK_PLUS:
    case TOK_MINUS:   return 5;
    case TOK_STAR:
    case TOK_SLASH:
    case TOK_PERCENT: return 6;
    default:          return 0;
    }
}

static Expr *parse_expr(Parser *p, int min_bp);

/* Only \n, \t, \" and \\ are known. `t` includes both quotes. */
static bool escapes_ok(Token t) {
    for (size_t i = 1; i + 1 < t.length; i++) {
        if (t.start[i] == '\\') {
            char c = t.start[++i];
            if (c != 'n' && c != 't' && c != '"' && c != '\\') {
                return false;
            }
        }
    }
    return true;
}

/* A number, a name, ( expr ), or a unary operator. */
static Expr *parse_prefix(Parser *p) {
    Token t = p->cur;

    switch (t.type) {
    case TOK_INT:
    case TOK_FLOAT:
    case TOK_IDENT: {
        advance(p);
        ExprKind kind = t.type == TOK_INT     ? EXPR_INT
                        : t.type == TOK_FLOAT ? EXPR_FLOAT
                                              : EXPR_IDENT;
        Expr *e = new_expr(kind, t);
        e->as.text.start = t.start;
        e->as.text.length = t.length;
        return e;
    }
    case TOK_STRING: {
        if (!escapes_ok(t)) {
            fail(p, t, "unknown escape in string");
            return NULL;
        }
        advance(p);
        Expr *e = new_expr(EXPR_STRING, t);
        e->as.text.start = t.start; /* raw text, quotes included */
        e->as.text.length = t.length;
        return e;
    }
    case TOK_LPAREN: {
        advance(p);
        Expr *inner = parse_expr(p, 0);
        if (inner == NULL) {
            return NULL;
        }
        if (!expect(p, TOK_RPAREN, "expected ')' after expression")) {
            expr_free(inner);
            return NULL;
        }
        return inner;
    }
    case TOK_MINUS:
    case TOK_BANG: {
        advance(p);
        Expr *operand = parse_expr(p, BP_UNARY);
        if (operand == NULL) {
            return NULL;
        }
        Expr *e = new_expr(EXPR_UNARY, t);
        e->as.unary.op = t.type;
        e->as.unary.operand = operand;
        return e;
    }
    case TOK_ERROR:
        fail(p, t, "unexpected character or unterminated string");
        return NULL;
    default:
        fail(p, t, "expected expression");
        return NULL;
    }
}

static Expr *parse_expr_inner(Parser *p, int min_bp) {
    Expr *left = parse_prefix(p);
    if (left == NULL) {
        return NULL;
    }

    for (;;) {
        Token op = p->cur;
        int bp = infix_bp(op.type);
        if (bp == 0 || bp < min_bp) {
            break;
        }
        advance(p);

        /* bp + 1 makes operators of the same level group to the left */
        Expr *right = parse_expr(p, bp + 1);
        if (right == NULL) {
            expr_free(left);
            return NULL;
        }

        Expr *e = new_expr(EXPR_BINARY, op);
        e->as.binary.op = op.type;
        e->as.binary.left = left;
        e->as.binary.right = right;
        left = e;
    }
    return left;
}

static Expr *parse_expr(Parser *p, int min_bp) {
    if (p->depth >= MAX_DEPTH) {
        fail(p, p->cur, "expression is nested too deeply");
        return NULL;
    }
    p->depth++;
    Expr *e = parse_expr_inner(p, min_bp);
    p->depth--;
    return e;
}

static Stmt *parse_statement(Parser *p);

/* `{ statement* }` */
static Program *parse_block(Parser *p) {
    if (!expect(p, TOK_LBRACE, "expected '{'")) {
        return NULL;
    }
    Program *body = program_new();
    while (p->cur.type != TOK_RBRACE && p->cur.type != TOK_EOF) {
        Stmt *s = parse_statement(p);
        if (s == NULL) {
            program_free(body);
            return NULL;
        }
        program_push(body, s);
    }
    if (!expect(p, TOK_RBRACE, "expected '}' at end of block")) {
        program_free(body);
        return NULL;
    }
    return body;
}

/* `if expr block [else (if | block)]`. Blocks and `else if` chains count
 * towards MAX_DEPTH, like nested expressions. */
static Stmt *parse_if(Parser *p) {
    Token start = p->cur;
    if (p->depth >= MAX_DEPTH) {
        fail(p, start, "statement is nested too deeply");
        return NULL;
    }
    advance(p); /* if */

    Stmt *s = new_stmt(STMT_IF, start);
    p->depth++;
    s->expr = parse_expr(p, 0);
    if (s->expr != NULL) {
        s->body = parse_block(p);
    }
    if (s->body != NULL && p->cur.type == TOK_ELSE) {
        advance(p);
        if (p->cur.type == TOK_IF) {
            s->other = parse_if(p);
        } else {
            Stmt *block = new_stmt(STMT_BLOCK, p->cur);
            block->body = parse_block(p);
            if (block->body == NULL) {
                stmt_free(block);
            } else {
                s->other = block;
            }
        }
    }
    p->depth--;

    if (p->failed) {
        stmt_free(s);
        return NULL;
    }
    return s;
}

static Stmt *parse_statement(Parser *p) {
    Token start = p->cur;

    if (start.type == TOK_IF) {
        return parse_if(p);
    }

    if (start.type == TOK_LET) {
        advance(p);

        bool is_mut = false;
        if (p->cur.type == TOK_MUT) {
            is_mut = true;
            advance(p);
        }

        Token name = p->cur;
        if (!expect(p, TOK_IDENT, "expected variable name after 'let'")) {
            return NULL;
        }
        if (!expect(p, TOK_ASSIGN, "expected '=' after variable name")) {
            return NULL;
        }

        Expr *value = parse_expr(p, 0);
        if (value == NULL) {
            return NULL;
        }
        if (!expect(p, TOK_SEMICOLON, "expected ';' after let statement")) {
            expr_free(value);
            return NULL;
        }

        Stmt *s = new_stmt(STMT_LET, start);
        s->is_mut = is_mut;
        s->name = name.start;
        s->name_length = name.length;
        s->expr = value;
        return s;
    }

    Expr *e = parse_expr(p, 0);
    if (e == NULL) {
        return NULL;
    }

    /* `name = expr;` is an assignment: the left side is parsed as an
     * expression first, then checked to be a plain name. */
    if (p->cur.type == TOK_ASSIGN) {
        if (e->kind != EXPR_IDENT) {
            fail(p, start, "invalid assignment target");
            expr_free(e);
            return NULL;
        }
        advance(p);
        Expr *value = parse_expr(p, 0);
        if (value == NULL) {
            expr_free(e);
            return NULL;
        }
        if (!expect(p, TOK_SEMICOLON, "expected ';' after assignment")) {
            expr_free(e);
            expr_free(value);
            return NULL;
        }
        Stmt *s = new_stmt(STMT_ASSIGN, start);
        s->name = e->as.text.start;
        s->name_length = e->as.text.length;
        s->expr = value;
        expr_free(e);
        return s;
    }

    if (!expect(p, TOK_SEMICOLON, "expected ';' after expression")) {
        expr_free(e);
        return NULL;
    }
    Stmt *s = new_stmt(STMT_EXPR, start);
    s->expr = e;
    return s;
}

Program *parse_program(const char *src, ParseError *err) {
    Parser p;
    init_parser(&p, src, err);

    Program *program = program_new();
    while (p.cur.type != TOK_EOF) {
        Stmt *s = parse_statement(&p);
        if (s == NULL) {
            program_free(program);
            return NULL;
        }
        program_push(program, s);
    }
    return program;
}

Expr *parse_expression(const char *src, ParseError *err) {
    Parser p;
    init_parser(&p, src, err);

    Expr *e = parse_expr(&p, 0);
    if (e == NULL) {
        return NULL;
    }
    if (p.cur.type != TOK_EOF) {
        fail(&p, p.cur, "unexpected token after expression");
        expr_free(e);
        return NULL;
    }
    return e;
}
