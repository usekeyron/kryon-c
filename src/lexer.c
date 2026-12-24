#include "lexer.h"

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

static const struct {
    const char *name;
    TokenType type;
} keywords[] = {
    {"fn", TOK_FN},         {"let", TOK_LET},     {"mut", TOK_MUT},
    {"struct", TOK_STRUCT}, {"if", TOK_IF},       {"else", TOK_ELSE},
    {"while", TOK_WHILE},   {"for", TOK_FOR},     {"return", TOK_RETURN},
};

void lexer_init(Lexer *lx, const char *src) {
    lx->cur = src;
    lx->line = 1;
    lx->col = 1;
}

static char peek(const Lexer *lx) {
    return *lx->cur;
}

static char peek_next(const Lexer *lx) {
    return lx->cur[0] == '\0' ? '\0' : lx->cur[1];
}

/* Must not be called at the end of the input. */
static char advance(Lexer *lx) {
    char c = *lx->cur++;
    if (c == '\n') {
        lx->line++;
        lx->col = 1;
    } else {
        lx->col++;
    }
    return c;
}

static bool match(Lexer *lx, char expected) {
    if (peek(lx) != expected) {
        return false;
    }
    advance(lx);
    return true;
}

static bool is_alpha(char c) {
    return isalpha((unsigned char)c) || c == '_';
}

static bool is_digit(char c) {
    return isdigit((unsigned char)c);
}

static bool is_alnum(char c) {
    return is_alpha(c) || is_digit(c);
}

static Token make_token(TokenType type, const char *start, const Lexer *lx,
                        int line, int col) {
    Token t;
    t.type = type;
    t.start = start;
    t.length = (size_t)(lx->cur - start);
    t.line = line;
    t.col = col;
    return t;
}

/* Skips whitespace and `//` line comments. */
static void skip_trivia(Lexer *lx) {
    for (;;) {
        char c = peek(lx);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance(lx);
        } else if (c == '/' && peek_next(lx) == '/') {
            while (peek(lx) != '\n' && peek(lx) != '\0') {
                advance(lx);
            }
        } else {
            return;
        }
    }
}

static TokenType ident_type(const char *start, size_t length) {
    size_t count = sizeof keywords / sizeof keywords[0];
    for (size_t i = 0; i < count; i++) {
        if (strlen(keywords[i].name) == length &&
            strncmp(start, keywords[i].name, length) == 0) {
            return keywords[i].type;
        }
    }
    return TOK_IDENT;
}

static Token number(Lexer *lx, const char *start, int line, int col) {
    while (is_digit(peek(lx))) {
        advance(lx);
    }
    TokenType type = TOK_INT;
    /* A dot is part of the number only when a digit follows it. */
    if (peek(lx) == '.' && is_digit(peek_next(lx))) {
        advance(lx);
        while (is_digit(peek(lx))) {
            advance(lx);
        }
        type = TOK_FLOAT;
    }
    return make_token(type, start, lx, line, col);
}

static Token string(Lexer *lx, const char *start, int line, int col) {
    while (peek(lx) != '"' && peek(lx) != '\0') {
        if (peek(lx) == '\\' && peek_next(lx) != '\0') {
            advance(lx); /* skip the backslash; the next char is skipped below */
        }
        advance(lx);
    }
    if (peek(lx) == '\0') {
        return make_token(TOK_ERROR, start, lx, line, col); /* unterminated */
    }
    advance(lx); /* closing quote */
    return make_token(TOK_STRING, start, lx, line, col);
}

Token lexer_next(Lexer *lx) {
    skip_trivia(lx);

    const char *start = lx->cur;
    int line = lx->line;
    int col = lx->col;

    if (peek(lx) == '\0') {
        return make_token(TOK_EOF, start, lx, line, col);
    }

    char c = advance(lx);

    if (is_alpha(c)) {
        while (is_alnum(peek(lx))) {
            advance(lx);
        }
        return make_token(ident_type(start, (size_t)(lx->cur - start)), start,
                          lx, line, col);
    }
    if (is_digit(c)) {
        return number(lx, start, line, col);
    }

#define TOKEN(t) make_token((t), start, lx, line, col)
    switch (c) {
    case '"': return string(lx, start, line, col);
    case '(': return TOKEN(TOK_LPAREN);
    case ')': return TOKEN(TOK_RPAREN);
    case '{': return TOKEN(TOK_LBRACE);
    case '}': return TOKEN(TOK_RBRACE);
    case '[': return TOKEN(TOK_LBRACKET);
    case ']': return TOKEN(TOK_RBRACKET);
    case ',': return TOKEN(TOK_COMMA);
    case '.': return TOKEN(TOK_DOT);
    case ':': return TOKEN(TOK_COLON);
    case ';': return TOKEN(TOK_SEMICOLON);
    case '+': return TOKEN(TOK_PLUS);
    case '*': return TOKEN(TOK_STAR);
    case '/': return TOKEN(TOK_SLASH);
    case '%': return TOKEN(TOK_PERCENT);
    case '-': return TOKEN(match(lx, '>') ? TOK_ARROW : TOK_MINUS);
    case '=': return TOKEN(match(lx, '=') ? TOK_EQ : TOK_ASSIGN);
    case '!': return TOKEN(match(lx, '=') ? TOK_NE : TOK_BANG);
    case '<': return TOKEN(match(lx, '=') ? TOK_LE : TOK_LT);
    case '>': return TOKEN(match(lx, '=') ? TOK_GE : TOK_GT);
    case '&': return TOKEN(match(lx, '&') ? TOK_AND : TOK_ERROR);
    case '|': return TOKEN(match(lx, '|') ? TOK_OR : TOK_ERROR);
    default:  return TOKEN(TOK_ERROR);
    }
#undef TOKEN
}

const char *token_name(TokenType type) {
    static const char *const names[] = {
        [TOK_EOF] = "EOF",         [TOK_ERROR] = "ERROR",
        [TOK_IDENT] = "IDENT",     [TOK_INT] = "INT",
        [TOK_FLOAT] = "FLOAT",     [TOK_STRING] = "STRING",
        [TOK_FN] = "FN",           [TOK_LET] = "LET",
        [TOK_MUT] = "MUT",         [TOK_STRUCT] = "STRUCT",
        [TOK_IF] = "IF",           [TOK_ELSE] = "ELSE",
        [TOK_WHILE] = "WHILE",     [TOK_FOR] = "FOR",
        [TOK_RETURN] = "RETURN",   [TOK_LPAREN] = "LPAREN",
        [TOK_RPAREN] = "RPAREN",   [TOK_LBRACE] = "LBRACE",
        [TOK_RBRACE] = "RBRACE",   [TOK_LBRACKET] = "LBRACKET",
        [TOK_RBRACKET] = "RBRACKET", [TOK_COMMA] = "COMMA",
        [TOK_DOT] = "DOT",         [TOK_COLON] = "COLON",
        [TOK_SEMICOLON] = "SEMICOLON", [TOK_PLUS] = "PLUS",
        [TOK_MINUS] = "MINUS",     [TOK_STAR] = "STAR",
        [TOK_SLASH] = "SLASH",     [TOK_PERCENT] = "PERCENT",
        [TOK_ASSIGN] = "ASSIGN",   [TOK_EQ] = "EQ",
        [TOK_NE] = "NE",           [TOK_LT] = "LT",
        [TOK_LE] = "LE",           [TOK_GT] = "GT",
        [TOK_GE] = "GE",           [TOK_BANG] = "BANG",
        [TOK_AND] = "AND",         [TOK_OR] = "OR",
        [TOK_ARROW] = "ARROW",
    };
    return names[type];
}
