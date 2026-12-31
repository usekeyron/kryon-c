#ifndef KRYON_STR_H
#define KRYON_STR_H

#include <stddef.h>

/* A reference-counted strings. The bytes are not NUL-terminated. */
typedef struct {
    size_t refs;
    size_t length;
    char data[];
} KStr;

/* A new string with room for `length` bytes and one reference. */
KStr *kstr_new(size_t length);

KStr *kstr_retain(KStr *s);

/* Drops one reference and frees the string when none are left. */
void kstr_release(KStr *s);

/* How many strings are alive now. Used by the tests to find leaks. */
size_t kstr_live_count(void);

#endif 
