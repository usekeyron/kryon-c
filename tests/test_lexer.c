#include "lexer.h"

#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void fail(const char *test, const char *what, Token got) {
    failures++;
    fprintf(stderr, "FAIL [%s]: %s, got %s \"%.*s\" at %d:%d\n", test, what,
            token_name(got.type), (int)got.length, got.start, got.line,
            got.col);
}

/* Next token must have this type and exact text. */
static void expect(const char *test, Lexer *lx, TokenType type,
                   const char *text) {
    Token t = lexer_next(lx);
    checks++;
    if (t.type != type || t.length != strlen(text) ||
        strncmp(t.start, text, t.length) != 0) {
        char what[128];
        snprintf(what, sizeof what, "expected %s \"%s\"", token_name(type),
                 text);
        fail(test, what, t);
    }
}

/* Next token must have this type and position. */
static void expect_pos(const char *test, Lexer *lx, TokenType type, int line,
                       int col) {
    Token t = lexer_next(lx);
    checks++;
    if (t.type != type || t.line != line || t.col != col) {
        char what[128];
        snprintf(what, sizeof what, "expected %s at %d:%d", token_name(type),
                 line, col);
        fail(test, what, t);
    }
}

static void test_keywords_and_identifiers(void) {
    const char *name = "keywords_and_identifiers";
    Lexer lx;
    lexer_init(&lx, "fn let mut struct if else while for return foo _bar x1 "
                    "format letter");
    expect(name, &lx, TOK_FN, "fn");
    expect(name, &lx, TOK_LET, "let");
    expect(name, &lx, TOK_MUT, "mut");
    expect(name, &lx, TOK_STRUCT, "struct");
    expect(name, &lx, TOK_IF, "if");
    expect(name, &lx, TOK_ELSE, "else");
    expect(name, &lx, TOK_WHILE, "while");
    expect(name, &lx, TOK_FOR, "for");
    expect(name, &lx, TOK_RETURN, "return");
    expect(name, &lx, TOK_IDENT, "foo");
    expect(name, &lx, TOK_IDENT, "_bar");
    expect(name, &lx, TOK_IDENT, "x1");
    /* names that only start with a keyword are plain identifiers */
    expect(name, &lx, TOK_IDENT, "format");
    expect(name, &lx, TOK_IDENT, "letter");
    expect(name, &lx, TOK_EOF, "");
}

static void test_numbers(void) {
    const char *name = "numbers";
    Lexer lx;
    lexer_init(&lx, "42 3.14 7. 5");
    expect(name, &lx, TOK_INT, "42");
    expect(name, &lx, TOK_FLOAT, "3.14");
    expect(name, &lx, TOK_INT, "7"); /* a dot needs a digit after it */
    expect(name, &lx, TOK_DOT, ".");
    expect(name, &lx, TOK_INT, "5");
    expect(name, &lx, TOK_EOF, "");
}

static void test_strings(void) {
    const char *name = "strings";
    Lexer lx;
    lexer_init(&lx, "\"hello\" \"a\\\"b\" \"oops");
    expect(name, &lx, TOK_STRING, "\"hello\"");
    expect(name, &lx, TOK_STRING, "\"a\\\"b\""); /* escaped quote inside */
    expect(name, &lx, TOK_ERROR, "\"oops");      /* unterminated */
    expect(name, &lx, TOK_EOF, "");
}

static void test_operators(void) {
    const char *name = "operators";
    Lexer lx;
    lexer_init(&lx, "+ - * / % = == != < <= > >= ! && || ->");
    expect(name, &lx, TOK_PLUS, "+");
    expect(name, &lx, TOK_MINUS, "-");
    expect(name, &lx, TOK_STAR, "*");
    expect(name, &lx, TOK_SLASH, "/");
    expect(name, &lx, TOK_PERCENT, "%");
    expect(name, &lx, TOK_ASSIGN, "=");
    expect(name, &lx, TOK_EQ, "==");
    expect(name, &lx, TOK_NE, "!=");
    expect(name, &lx, TOK_LT, "<");
    expect(name, &lx, TOK_LE, "<=");
    expect(name, &lx, TOK_GT, ">");
    expect(name, &lx, TOK_GE, ">=");
    expect(name, &lx, TOK_BANG, "!");
    expect(name, &lx, TOK_AND, "&&");
    expect(name, &lx, TOK_OR, "||");
    expect(name, &lx, TOK_ARROW, "->");
    expect(name, &lx, TOK_EOF, "");
}

static void test_punctuation(void) {
    const char *name = "punctuation";
    Lexer lx;
    lexer_init(&lx, "( ) { } [ ] , . : ;");
    expect(name, &lx, TOK_LPAREN, "(");
    expect(name, &lx, TOK_RPAREN, ")");
    expect(name, &lx, TOK_LBRACE, "{");
    expect(name, &lx, TOK_RBRACE, "}");
    expect(name, &lx, TOK_LBRACKET, "[");
    expect(name, &lx, TOK_RBRACKET, "]");
    expect(name, &lx, TOK_COMMA, ",");
    expect(name, &lx, TOK_DOT, ".");
    expect(name, &lx, TOK_COLON, ":");
    expect(name, &lx, TOK_SEMICOLON, ";");
    expect(name, &lx, TOK_EOF, "");
}

static void test_comments(void) {
    const char *name = "comments";
    Lexer lx;
    lexer_init(&lx, "let // a comment\nx // last line, no newline");
    expect(name, &lx, TOK_LET, "let");
    expect_pos(name, &lx, TOK_IDENT, 2, 1);
    expect(name, &lx, TOK_EOF, "");
}

static void test_positions(void) {
    const char *name = "positions";
    Lexer lx;
    lexer_init(&lx, "let x\n  = 1");
    expect_pos(name, &lx, TOK_LET, 1, 1);
    expect_pos(name, &lx, TOK_IDENT, 1, 5);
    expect_pos(name, &lx, TOK_ASSIGN, 2, 3);
    expect_pos(name, &lx, TOK_INT, 2, 5);
    expect_pos(name, &lx, TOK_EOF, 2, 6);
}

static void test_errors(void) {
    const char *name = "errors";
    Lexer lx;
    lexer_init(&lx, "let @ x & |");
    expect(name, &lx, TOK_LET, "let");
    expect(name, &lx, TOK_ERROR, "@");
    expect(name, &lx, TOK_IDENT, "x");
    expect(name, &lx, TOK_ERROR, "&"); /* a single & is not an operator */
    expect(name, &lx, TOK_ERROR, "|");
    expect(name, &lx, TOK_EOF, "");
}

static void test_function(void) {
    const char *name = "function";
    Lexer lx;
    lexer_init(&lx, "fn add(a: int, b: int) -> int {\n"
                    "    return a + b;\n"
                    "}\n");
    expect(name, &lx, TOK_FN, "fn");
    expect(name, &lx, TOK_IDENT, "add");
    expect(name, &lx, TOK_LPAREN, "(");
    expect(name, &lx, TOK_IDENT, "a");
    expect(name, &lx, TOK_COLON, ":");
    expect(name, &lx, TOK_IDENT, "int");
    expect(name, &lx, TOK_COMMA, ",");
    expect(name, &lx, TOK_IDENT, "b");
    expect(name, &lx, TOK_COLON, ":");
    expect(name, &lx, TOK_IDENT, "int");
    expect(name, &lx, TOK_RPAREN, ")");
    expect(name, &lx, TOK_ARROW, "->");
    expect(name, &lx, TOK_IDENT, "int");
    expect(name, &lx, TOK_LBRACE, "{");
    expect(name, &lx, TOK_RETURN, "return");
    expect(name, &lx, TOK_IDENT, "a");
    expect(name, &lx, TOK_PLUS, "+");
    expect(name, &lx, TOK_IDENT, "b");
    expect(name, &lx, TOK_SEMICOLON, ";");
    expect(name, &lx, TOK_RBRACE, "}");
    expect(name, &lx, TOK_EOF, "");
}

int main(void) {
    test_keywords_and_identifiers();
    test_numbers();
    test_strings();
    test_operators();
    test_punctuation();
    test_comments();
    test_positions();
    test_errors();
    test_function();

    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
