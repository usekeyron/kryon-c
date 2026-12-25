#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* for isatty and fileno with -std=c11 */
#endif

#include "repl.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

#include "eval.h"
#include "lexer.h"
#include "mem.h"
#include "parser.h"

/* Every entry is kept until the session ends, because variable names in the
 * Env point into the source text. */
typedef struct {
    char **items;
    size_t count;
    size_t cap;
} Sources;

static void sources_keep(Sources *s, char *text) {
    if (s->count == s->cap) {
        s->cap = s->cap == 0 ? 16 : s->cap * 2;
        s->items = kryon_realloc(s->items, s->cap * sizeof *s->items);
    }
    s->items[s->count++] = text;
}

static void sources_free(Sources *s) {
    for (size_t i = 0; i < s->count; i++) {
        free(s->items[i]);
    }
    free(s->items);
}

/* Appends one line of any length (with its '\n') to `*buf`.
 * Returns false when there is nothing left to read. */
static bool read_line(char **buf, size_t *len, size_t *cap) {
    bool got = false;
    int c;
    while ((c = fgetc(stdin)) != EOF) {
        got = true;
        if (*len + 2> *cap) {
            *cap *= 2;
            *buf = kryon_realloc(*buf, *cap);
        }
        (*buf)[(*len)++] = (char)c;
        if (c == '\n') {
            break;
        }
    }
    (*buf)[*len] = '\0';
    return got;
}

/* True wjile a ( { or [ is still open, so the entry continues.  */
static bool needs_more(const char *src) {
    Lexer lx;
    lexer_init(&lx, src);
    int depth = 0;
    for (;;) {
        Token t = lexer_next(&lx);
        switch (t.type) {
        case TOK_LPAREN:
        case TOK_LBRACE:
        case TOK_LBRACKET:
            depth++;
            break;
        case TOK_RPAREN:
        case TOK_RBRACE:
        case TOK_RBRACKET:
            depth--;
            break;
        case TOK_EOF:
            return depth > 0;
        default:
            break;
        }
    }
}

static bool is_blank(const char *s) {
    return s[strspn(s, " \t\r\n")] == '\0';
}

static bool is_quit(const char *s) {
    s += strspn(s, " \t");
    return strncmp(s, ":quit", 5) == 0 && is_blank(s + 5);
}

/* Parses an entry. The last ';' may be left out in the REPL. The returned
 * program points into a string that is stored in `sources`. */
static Program *parse_entry(char *text, Sources *sources, ParseError *err) {
    sources_keep(sources, text);
    Program *program = parse_program(text, err);
    if (program != NULL) {
        return program;
    }

    size_t n = strlen(text);
    char *closed = kryon_malloc(n + 3);
    memcpy(closed, text, n);
    memcpy(closed + n, "\n;", 3); /* a new line, in case of a comment */
    sources_keep(sources, closed);

    ParseError ignored; /* report the error of what was really typed */
    return parse_program(closed, &ignored);
}

static void run_entry(Env *env, const Program *program) {
    RuntimeError err;
    for (size_t i = 0; i < program->count; i++) {
        if (!exec_stmt(env, program->items[i], stdout, &err)) {
            fflush(stdout);
            fprintf(stderr, "repl:%d:%d: runtime error: %s\n", err.line,
                    err.col, err.message);
            return;
        }
    }
}

int repl_run(void) {
    bool interactive = isatty(fileno(stdin)) != 0;
    Env *env = env_new();
    Sources sources = {NULL, 0, 0};

    if (interactive) {
        puts("Kryon REPL. Type :quit or press Ctrl+D to leave.");
    }

    bool done = false;
    while (!done) {
        size_t len = 0;
        size_t cap = 128;
        char *text = kryon_malloc(cap);
        text[0] = '\0';

        do {
            if (interactive) {
                fputs(len == 0 ? "kryon> " : " ...> ", stdout);
                fflush(stdout);
            }
            if (!read_line(&text, &len, &cap)) {
                done = true; /* run what was typed, then leave */
                break;
            }
        } while (!is_quit(text) && needs_more(text));

        if (is_quit(text)) {
            free(text);
            break;
        }
        if (is_blank(text)) {
            free(text);
            continue;
        }

        ParseError perr;
        Program *program = parse_entry(text, &sources, &perr);
        if (program == NULL) {
            fprintf(stderr, "repl:%d:%d: error: %s\n", perr.line, perr.col,
                    perr.message);
        } else {
            run_entry(env, program);
            program_free(program);
        }
        fflush(stdout);
    }

    if (interactive && done) {
        putchar('\n');
    }
    env_free(env);
    sources_free(&sources);
    return 0;
}
