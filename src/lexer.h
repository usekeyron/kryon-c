#ifndef KRYON_LEXER_H
#define KRYON_LEXER_H

#include <stddef.h>

typedef enum {
    TOK_EOF,
    TOK_ERROR,

    /* literals and names */
    TOK_IDENT,
    TOK_INT,
    TOK_FLOAT,
    TOK_STRING,

    /* keywords */
    TOK_FN,
    TOK_LET,
    TOK_MUT,
    TOK_STRUCT,
    TOK_IF,
    TOK_ELSE,
    TOK_WHILE,
    TOK_FOR,
    TOK_RETURN,

    /* punctuation */
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACE,
    TOK_RBRACE,
    TOK_LBRACKET,
    TOK_RBRACKET,
    TOK_COMMA,
    TOK_DOT,
    TOK_COLON,
    TOK_SEMICOLON,

    /* operators */
    TOK_PLUS,
    TOK_MINUS,
    TOK_STAR,
    TOK_SLASH,
    TOK_PERCENT,
    TOK_ASSIGN,
    TOK_EQ,
    TOK_NE,
    TOK_LT,
    TOK_LE,
    TOK_GT,
    TOK_GE,
    TOK_BANG,
    TOK_AND,
    TOK_OR,
    TOK_ARROW
} TokenType;

typedef struct {
    TokenType type;
    const char *start; /* points into the source text, not NUL-terminated */
    size_t length;
    int line;          /* 1-based */
    int col;           /* 1-based */
} Token;

typedef struct {
    const char *cur;
    int line;
    int col;
} Lexer;

/* The source string must stay alive while tokens are in use. */
void lexer_init(Lexer *lx, const char *src);

/* Returns the next token. After the end, it keeps returning TOK_EOF. */
Token lexer_next(Lexer *lx);

/* Human-readable name of a token type, for errors and tests. */
const char *token_name(TokenType type);

#endif

