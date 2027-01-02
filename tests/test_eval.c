#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eval.h"
#include "parser.h"

static int checks = 0;
static int failures = 0;

/* Runs all statements but the last, then evaluates the last expression. */
static bool eval_source(const char *src, char *out, size_t cap,
                        RuntimeError *err) {
    ParseError perr;
    Program *program = parse_program(src, &perr);
    if (program == NULL || program->count == 0) {
        snprintf(err->message, sizeof err->message, "PARSE ERROR: %.100s",
                 program == NULL ? perr.message : "empty program");
        err->line = perr.line;
        err->col = perr.col;
        program_free(program);
        return false;
    }

    Env *env = env_new();
    bool ok = true;
    for (size_t i = 0; ok && i + 1 < program->count; i++) {
        ok = exec_stmt(env, program->items[i], NULL, err);
    }
    if (ok) {
        Value v;
        ok = eval_expr(env, program->items[program->count - 1]->expr, &v, err);
        if (ok) {
            value_format(v, out, cap);
            value_release(v);
        }
    }
    env_free(env);
    program_free(program);
    return ok;
}

/* The last expression must evaluate to a value that prints as `expected`. */
static void check_value(const char *src, const char *expected) {
    char buf[128];
    RuntimeError err;
    checks++;
    if (!eval_source(src, buf, sizeof buf, &err)) {
        failures++;
        fprintf(stderr, "FAIL: \"%s\" failed (%d:%d %s)\n", src, err.line,
                err.col, err.message);
        return;
    }
    if (strcmp(buf, expected) != 0) {
        failures++;
        fprintf(stderr, "FAIL: \"%s\"\n  expected %s\n  got      %s\n", src,
                expected, buf);
    }
}

/* The program must stop with this message part at this position. */
static void check_error(const char *src, const char *message_part, int line,
                        int col) {
    ParseError perr;
    RuntimeError err;
    Program *program = parse_program(src, &perr);
    checks++;
    if (program == NULL) {
        failures++;
        fprintf(stderr, "FAIL: \"%s\" did not parse (%s)\n", src, perr.message);
        return;
    }
    bool ok = run_program(program, NULL, &err);
    program_free(program);
    if (ok) {
        failures++;
        fprintf(stderr, "FAIL: \"%s\" should fail\n", src);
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

static void test_arithmetic(void) {
    check_value("1 + 2 * 3;", "7");
    check_value("(1 + 2) * 3;", "9");
    check_value("7 - 10;", "-3");
    check_value("-(-4);", "4");
    check_value("10 / 3;", "3");
    check_value("10 % 3;", "1");
    check_value("-7 / 2;", "-3");   /* rounds toward zero */
    check_value("-7 % 3;", "-1");   /* the sign follows the left side */
    check_value("9223372036854775807;", "9223372036854775807");
}

static void test_floats(void) {
    check_value("2 * 3.5;", "7.0");
    check_value("1 / 2.0;", "0.5");
    check_value("0.1 + 0.2;", "0.3");
    check_value("1.5 + 1.5;", "3.0");
    check_value("-2.5;", "-2.5");
}

static void test_comparisons(void) {
    check_value("1 < 2;", "true");
    check_value("2 <= 1;", "false");
    check_value("3 > 2;", "true");
    check_value("2 >= 2;", "true");
    check_value("1 == 1.0;", "true");
    check_value("3 != 3;", "false");
    check_value("1 < 2 == 3 > 2;", "true");
    check_value("(1 < 2) == (2 > 3);", "false");
    check_value("!(1 < 2);", "false");
}

static void test_logic(void) {
    check_value("1 < 2 && 2 < 3;", "true");
    check_value("1 > 2 || 2 > 1;", "true");
    check_value("1 > 2 && 2 > 1;", "false");
    /* the right side is skipped, so its division by zero never happens */
    check_value("1 > 2 && 1 / 0 == 1;", "false");
    check_value("1 < 2 || 1 / 0 == 1;", "true");
}

static void test_variables(void) {
    check_value("let x = 5; x * 2;", "10");
    check_value("let x = 1; let y = x + 1; y * 10;", "20");
    check_value("let mut x = 1; x = x + 1; x = x * 10; x;", "20");
    check_value("let x = 1; let x = x + 1; x;", "2"); /* shadowing */
}

static void test_strings(void) {
    check_value("\"hi\";", "hi");
    check_value("\"\";", "");
    check_value("\"foo\" + \"bar\";", "foobar");
    check_value("let a = \"x\"; a + a + a;", "xxx");
    check_value("\"a\\tb\\n\";", "a\tb\n");
    check_value("\"say \\\"hi\\\"\";", "say \"hi\"");
    check_value("\"a\" == \"a\";", "true");
    check_value("\"a\" != \"b\";", "true");
    check_value("\"a\" == \"ab\";", "false");
    check_error("\"a\" + 1;", "got string and int", 1, 5);
    check_error("\"a\" - \"b\";", "operator '-' needs numbers", 1, 5);
    check_error("\"a\" < \"b\";", "operator '<' needs numbers", 1, 5);
    check_error("\"a\" == 1;", "cannot compare string with int", 1, 5);
}

/* Rewriting a string many times must not keep the old copies alive. */
static void test_string_memory(void) {
    ParseError perr;
    RuntimeError err;
    Program *setup = parse_program("let mut s = \"\"; let t = \"x\";", &perr);
    Program *step = parse_program("s = s + t; s == t;", &perr);
    Env *env = env_new();
    bool ok = setup != NULL && step != NULL;
    for (size_t i = 0; ok && i < setup->count; i++) {
        ok = exec_stmt(env, setup->items[i], NULL, &err);
    }
    size_t before = kstr_live_count();
    for (int n = 0; ok && n < 5000; n++) {
        ok = exec_stmt(env, step->items[0], NULL, &err) &&
             exec_stmt(env, step->items[1], NULL, &err);
    }
    checks++;
    if (!ok || before != 2 || kstr_live_count() != before) {
        failures++;
        fprintf(stderr, "FAIL: strings pile up: %zu alive\n", kstr_live_count());
    }
    env_free(env);
    program_free(setup);
    program_free(step);
}

static void test_if(void) {
    check_value("let mut x = 0; if 1 < 2 { x = 1; } x;", "1");
    check_value("let mut x = 0; if 1 > 2 { x = 1; } else { x = 2; } x;", "2");
    check_value("let mut x = 0; if 1 > 2 { } else if 2 > 1 { x = 3; } "
                "else { x = 4; } x;", "3");
    check_value("let mut x = 5; if 1 > 2 { x = 1; } x;", "5");
    check_value("let x = \"a\"; if 1 < 2 { let x = \"b\"; x; } x;", "a");
    check_error("if 1 { }", "condition must be a bool, got int", 1, 4);
    check_error("if \"s\" { }", "condition must be a bool, got string", 1, 4);
    check_error("if 1 < 2 { let y = \"s\"; } y;", "undefined variable 'y'", 1,
                27);
    check_error("if 1 < 2 { let s = \"s\"; 1 / 0; }", "division by zero", 1, 27);
}

static void test_runtime_errors(void) {
    check_error("1 / 0;", "division by zero", 1, 3);
    check_error("5 % 0;", "modulo by zero", 1, 3);
    check_error("1.5 / 0.0;", "division by zero", 1, 5);
    check_error("x;", "undefined variable 'x'", 1, 1);
    check_error("y = 1;", "undefined variable 'y'", 1, 1);
    check_error("let x = 1; x = 2;", "cannot assign to immutable variable 'x'",
                1, 12);
    check_error("1 + (1 < 2);", "operator '+' needs numbers", 1, 3);
    check_error("1 < (2 < 3);", "operator '<' needs numbers", 1, 3);
    check_error("1 == (2 < 3);", "cannot compare", 1, 3);
    check_error("!5;", "operator '!' needs a bool", 1, 1);
    check_error("-(1 < 2);", "operator '-' needs a number", 1, 1);
    check_error("1 && 2;", "operator '&&' needs bools", 1, 1);
    check_error("5.5 % 2;", "operator '%' needs integers", 1, 5);
}

static void test_overflow(void) {
    check_error("9223372036854775807 + 1;", "integer overflow", 1, 21);
    check_error("9223372036854775807 * 2;", "integer overflow", 1, 21);
    check_error("-9223372036854775807 - 2;", "integer overflow", 1, 22);
    check_error("9223372036854775808;", "integer literal is too large", 1, 1);
}

int main(void) {
    test_arithmetic();
    test_floats();
    test_comparisons();
    test_logic();
    test_variables();
    test_strings();
    test_string_memory();
    test_if();
    test_runtime_errors();
    test_overflow();

    /* after every test, including the failing programs, nothing is left */
    checks++;
    if (kstr_live_count() != 0) {
        failures++;
        fprintf(stderr, "FAIL: %zu strings leaked\n", kstr_live_count());
    }

    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
