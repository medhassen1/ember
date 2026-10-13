#include "history.h"

#include <string.h>

#include "util.h"

void history_init(History *h) {
    memset(h, 0, sizeof *h);
}

void history_clear(History *h) {
    for (size_t i = 0; i < h->count; i++) {
        xfree(h->lines[(h->start + i) % HISTORY_MAX]);
        h->lines[(h->start + i) % HISTORY_MAX] = NULL;
    }
    h->start = 0;
    h->count = 0;
}

void history_free(History *h) {
    history_clear(h);
}

size_t history_len(const History *h) {
    return h->count;
}

const char *history_get(const History *h, size_t i) {
    if (i >= h->count) return NULL;
    return h->lines[(h->start + i) % HISTORY_MAX];
}

unsigned long history_number(const History *h, size_t i) {
    return h->total - h->count + i + 1;
}

static int is_blank_line(const char *s) {
    for (; *s; s++) {
        if (*s != ' ' && *s != '\t' && *s != '\n') return 0;
    }
    return 1;
}
