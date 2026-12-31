#include "str.h"

#include "mem.h"

static size_t live = 0;

KStr *kstr_new(size_t length) {
    KStr *s = kryon_malloc(sizeof *s + length);
    s->refs = 1;
    s->length = length;
    live++;
    return s;
}

KStr *kstr_retain(KStr *s) {
    s->refs++;
    return s;
}

void kstr_release(KStr *s) {
    if (--s->refs == 0) {
        live--;
        free(s);
    }
}

size_t kstr_live_count(void) {
    return live;
}
