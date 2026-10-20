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

int history_add(History *h, const char *line) {
    if (is_blank_line(line)) return 0;
    if (h->count > 0) {
        const char *last = history_get(h, h->count - 1);
        if (strcmp(last, line) == 0) return 0;
    }
    size_t slot;
    if (h->count == HISTORY_MAX) {
        slot = h->start;
        xfree(h->lines[slot]);
        h->start = (h->start + 1) % HISTORY_MAX;
    } else {
        slot = (h->start + h->count) % HISTORY_MAX;
        h->count++;
    }
    h->lines[slot] = xstrdup(line);
    h->total++;
    return 1;
}

size_t history_search_back(const History *h, const char *query, size_t before) {
    if (!query || !*query) return (size_t)-1;
    if (before > h->count) before = h->count;
    for (size_t i = before; i-- > 0;) {
        if (strstr(history_get(h, i), query)) return i;
    }
    return (size_t)-1;
}
