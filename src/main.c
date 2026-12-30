#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "eval.h"
#include "lexer.h"
#include "mem.h"
#include "new.h"
#include "parser.h"
#include "repl.h"

#define KRYON_VERSION "0.1.0-alpha"

static void print_usage(FILE *out) {
    fputs("Usage: kryon <command> [arguments]\n"
          "\n"
          "Commands:\n"
          "  run <file>      run a .kry file\n"
          "  new <name>      create a new project\n"
          "  repl            start an interactive session\n"
          "  check <file>... check files for syntax errors without running them\n"
          "  tokens <file>   print the tokens of a .kry file (debug)\n"
          "  parse <file>    parse a .kry file and print its syntax tree (debug)\n"
          "\n"
          "Options:\n"
          "  -h, --help      show this help\n"
          "  -V, --version   show the version\n",
          out);
}

/* Reads a whole file into a new NUL-terminated string. Returns NULL on error. */
static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long size = ftell(f);
    if (size < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    char *text = kryon_malloc((size_t)size + 1);
    size_t read = fread(text, 1, (size_t)size, f);
    fclose(f);
    if (read != (size_t)size) {
        free(text);
        return NULL;
    }
    text[size] = '\0';
    return text;
}

/* Loads the file named by argv[2], or prints an error and returns NULL. */
static char *load_source(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "kryon: '%s' needs exactly one file\n\n", argv[1]);
        print_usage(stderr);
        return NULL;
    }
    char *src = read_file(argv[2]);
    if (src == NULL) {
        fprintf(stderr, "kryon: cannot read '%s'\n", argv[2]);
    }
    return src;
}

static int cmd_tokens(int argc, char **argv) {
    char *src = load_source(argc, argv);
    if (src == NULL) {
        return 1;
    }

    int status = 0;
    Lexer lx;
    lexer_init(&lx, src);
    for (;;) {
        Token t = lexer_next(&lx);
        printf("%d:%d %s \"%.*s\"\n", t.line, t.col, token_name(t.type),
               (int)t.length, t.start);
        if (t.type == TOK_ERROR) {
            status = 1;
        }
        if (t.type == TOK_EOF) {
            break;
        }
    }

    free(src);
    return status;
}

static int cmd_parse(int argc, char **argv) {
    char *src = load_source(argc, argv);
    if (src == NULL) {
        return 1;
    }

    ParseError err;
    Program *program = parse_program(src, &err);
    if (program == NULL) {
        fprintf(stderr, "%s:%d:%d: error: %s\n", argv[2], err.line, err.col,
                err.message);
        free(src);
        return 1;
    }

    char *text = program_to_string(program);
    fputs(text, stdout);

    free(text);
    program_free(program);
    free(src);
    return 0;
}

static int cmd_run(int argc, char **argv) {
    char *src = load_source(argc, argv);
    if (src == NULL) {
        return 1;
    }

    ParseError perr;
    Program *program = parse_program(src, &perr);
    if (program == NULL) {
        fprintf(stderr, "%s:%d:%d: error: %s\n", argv[2], perr.line, perr.col,
                perr.message);
        free(src);
        return 1;
    }

    int status = 0;
    RuntimeError rerr;
    if (!run_program(program, stdout, &rerr)) {
        fflush(stdout);
        fprintf(stderr, "%s:%d:%d: runtime error: %s\n", argv[2], rerr.line,
                rerr.col, rerr.message);
        status = 1;
    }

    program_free(program);
    free(src);
    return status;
}

/* Parses one file without running it. Returns true when it has no errors. */
static bool check_file(const char *path) {
    char *src = read_file(path);
    if (src == NULL) {
        fprintf(stderr, "kryon: cannot read '%s'\n", path);
        return false;
    }

    ParseError err;
    Program *program = parse_program(src, &err);
    bool ok = program != NULL;
    if (ok) {
        printf("%s: OK\n", path);
    } else {
        fprintf(stderr, "%s:%d:%d: error: %s\n", path, err.line, err.col,
                err.message);
    }

    program_free(program);
    free(src);
    return ok;
}

/* Checks every file, even after one fails. */
static int cmd_check(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "kryon: 'check' needs at least one file\n\n");
        print_usage(stderr);
        return 2;
    }

    int status = 0;
    for (int i = 2; i < argc; i++) {
        if (!check_file(argv[i])) {
            status = 1;
        }
    }
    return status;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(stderr);
        return 2;
    }

    const char *cmd = argv[1];
    if (strcmp(cmd, "-h") == 0 || strcmp(cmd, "--help") == 0) {
        print_usage(stdout);
        return 0;
    }
    if (strcmp(cmd, "-V") == 0 || strcmp(cmd, "--version") == 0) {
        printf("kryon %s\n", KRYON_VERSION);
        return 0;
    }
    if (strcmp(cmd, "run") == 0) {
        return cmd_run(argc, argv);
    }
    if (strcmp(cmd, "new") == 0) {
        if (argc != 3) {
            fprintf(stderr, "kryon: 'new' needs a project name\n");
            return 2;
        }
        return new_project(argv[2]);
    }
    if (strcmp(cmd, "repl") == 0) {
        if (argc != 2) {
            fprintf(stderr, "kryon: 'repl' takes no arguments\n");
            return 2;
        }
        return repl_run();
    }
    if (strcmp(cmd, "check") == 0) {
        return cmd_check(argc, argv);
    }
    if (strcmp(cmd, "tokens") == 0) {
        return cmd_tokens(argc, argv);
    }
    if (strcmp(cmd, "parse") == 0) {
        return cmd_parse(argc, argv);
    }

    fprintf(stderr, "kryon: unknown command '%s'\n\n", cmd);
    print_usage(stderr);
    return 2;
}
