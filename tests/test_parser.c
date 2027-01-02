#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "parser.h"

static int checks = 0;
static int failures = 0;

/* An expression must parse and print as `expected`. */
static void check_expr(const char *src, const char *expected) {
    ParseError err;
    Expr *e = parse_expression(src, &err);
    checks++;
    if (e == NULL) {
        failures++;
        fprintf(stderr, "FAIL: \"%s\" did not parse (%d:%d %s)\n", src,
                err.line, err.col, err.message);
        return;
    }
    char *got = expr_to_string(e);
    if (strcmp(got, expected) != 0) {
        failures++;
        fprintf(stderr, "FAIL: \"%s\"\n  expected %s\n  got      %s\n", src,
                expected, got);
    }
    free(got);
    expr_free(e);
}

/* A program must parse and print as `expected` (one statement per line). */
static void check_program(const char *src, const char *expected) {
    ParseError err;
    Program *program = parse_program(src, &err);
    checks++;
    if (program == NULL) {
        failures++;
        fprintf(stderr, "FAIL: program did not parse (%d:%d %s)\n", err.line,
                err.col, err.message);
        return;
    }
    char *got = program_to_string(program);
    if (strcmp(got, expected) != 0) {
        failures++;
        fprintf(stderr, "FAIL: program\n  expected %s\n  got      %s\n",
                expected, got);
    }
    free(got);
    program_free(program);
}

/* A program must fail with this message part at this position. */
static void check_error(const char *src, const char *message_part, int line,
                        int col) {
    ParseError err;
    Program *program = parse_program(src, &err);
    checks++;
    if (program != NULL) {
        failures++;
        fprintf(stderr, "FAIL: \"%s\" should not parse\n", src);
        program_free(program);
        return;
    }
    if (strstr(err.message, message_part) == NULL || err.line != line ||
        err.col != col) {
        failures++;
        fprintf(stderr,
                "FAIL: \"%s\"\n  expected \"%s\" at %d:%d\n  got      \"%s\" at "
                "%d:%d\n",
                src, message_part, line, col, err.message, err.line, err.col);
    }
}

static void test_precedence(void) {
    check_expr("x", "x");
    check_expr("1 + 2 * 3", "(+ 1 (* 2 3))");
    check_expr("1 * 2 + 3", "(+ (* 1 2) 3)");
    check_expr("10 % 3 + 1.5", "(+ (% 10 3) 1.5)");
    check_expr("a == b + 1", "(== a (+ b 1))");
    check_expr("1 < 2 == 3 > 4", "(== (< 1 2) (> 3 4))");
    check_expr("a || b && c", "(|| a (&& b c))");
}

static void test_associativity(void) {
    check_expr("1 - 2 - 3", "(- (- 1 2) 3)");
    check_expr("8 / 4 / 2", "(/ (/ 8 4) 2)");
}

static void test_grouping_and_unary(void) {
    check_expr("(1 + 2) * 3", "(* (+ 1 2) 3)");
    check_expr("((1))", "1");
    check_expr("-x * 2", "(* (- x) 2)");
    check_expr("--5", "(- (- 5))");
    check_expr("!a && b || c", "(|| (&& (! a) b) c)");
    check_expr("1 - -2", "(- 1 (- 2))");
}

static void test_statements(void) {
    check_program("", "");
    check_program("let x = 5;", "(let x 5)\n");
    check_program("let mut total = 1 + 2;\ntotal * 2;",
                  "(let mut total (+ 1 2))\n(* total 2)\n");
    check_program("// only a comment\nlet y = (1 + 2) * 3; y;",
                  "(let y (* (+ 1 2) 3))\ny\n");
    check_program("let mut x = 1; x = x + 1;",
                  "(let mut x 1)\n(= x (+ x 1))\n");
}

static void test_if(void) {
    check_program("if x { y; }", "(if x (block y))\n");
    check_program("if a < 1 { } else { b = 2; }",
                  "(if (< a 1) (block) (block (= b 2)))\n");
    check_program("if a { } else if b { 1; } else { 2; } 3;",
                  "(if a (block) (if b (block 1) (block 2)))\n3\n");
    check_error("if x y;", "expected '{'", 1, 6);
    check_error("if x { y;", "expected '}'", 1, 10);
    check_error("if x { } else y;", "expected '{'", 1, 15);
    check_error("else { }", "expected expression", 1, 1);
}

static void test_errors(void) {
    check_error("let = 5;", "expected variable name", 1, 5);
    check_error("let x 5;", "expected '='", 1, 7);
    check_error("1 + ;", "expected expression", 1, 5);
    check_error("(1 + 2", "expected ')'", 1, 7);
    check_error("1 + 2", "expected ';'", 1, 6);
    check_error("let x = @;", "unexpected character", 1, 9);
    check_error("let x = 1;\n  2 +\n", "expected expression", 3, 1);
    check_error("\"a\\q\";", "unknown escape", 1, 1);
    check_error("1 = 2;", "invalid assignment target", 1, 1);
    check_error("x = ;", "expected expression", 1, 5);
    check_error("x = 1", "expected ';' after assignment", 1, 6);
}

static void test_expression_must_end(void) {
    ParseError err;
    Expr *e = parse_expression("1 2", &err);
    checks++;
    if (e != NULL || strstr(err.message, "unexpected token") == NULL ||
        err.line != 1 || err.col != 3) {
        failures++;
        fprintf(stderr, "FAIL: \"1 2\" should fail at 1:3, got \"%s\" at %d:%d\n",
                e == NULL ? err.message : "(parsed)", err.line, err.col);
    }
    expr_free(e);
}

static void test_deep_nesting(void) {
    size_t depth = 5000;
    char *src = malloc(depth + 2);
    if (src == NULL) {
        return;
    }
    memset(src, '(', depth);
    src[depth] = '1';
    src[depth + 1] = '\0';

    ParseError err;
    Expr *e = parse_expression(src, &err);
    checks++;
    if (e != NULL || strstr(err.message, "nested too deeply") == NULL) {
        failures++;
        fprintf(stderr, "FAIL: deep nesting should give an error, not crash\n");
    }
    expr_free(e);
    free(src);
}

int main(void) {
    test_precedence();
    test_associativity();
    test_grouping_and_unary();
    test_statements();
    test_errors();
    test_if();
    test_expression_must_end();
    test_deep_nesting();

    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
