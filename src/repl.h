#ifndef KRYON_REPL_H
#define KRYON_REPL_H

/* Reads Kryon code from stdin until `:quit` or end of input, running each
 * entry in the same Env. Prompts are shown only in a terminal. Returns the
 * process exit code. */
int repl_run(void);

#endif
