#ifndef KRYON_MEM_H
#define KRYON_MEM_H

#include <stdio.h>
#include <stdlib.h>

/* Allocation that stops the program with a message instead of returning NULL.  */

static inline void *kryon_malloc(size_t size) {
    void *p = malloc(size);
    if (p == NULL) {
        fputs("kryon: out of memory\n", stderr);
        exit(1);
    }
    return p;
}

static inline void *kryon_realloc(void *ptr, size_t size) {
    void *p = realloc(ptr, size);
    if (p == NULL) {
        fputs("kryon: out of memory\n", stderr);
        exit(1);
    }
    return p;
}

#endif
