#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_live = 0;

static void *check(void *p) {
    if (!p) {
        fputs("ember: out of memory\n", stderr);
        abort();
    }
    return p;
}

void *xmalloc(size_t n) {
    g_live++;
    return check(malloc(n ? n : 1));
}

void *xcalloc(size_t count, size_t size) {
    g_live++;
    return check(calloc(count ? count : 1, size ? size : 1));
}

void *xrealloc(void *p, size_t n) {
    if (!p) g_live++;
    return check(realloc(p, n ? n : 1));
}

char *xstrndup(const char *s, size_t n) {
    char *out = xmalloc(n + 1);
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

char *xstrdup(const char *s) {
    return xstrndup(s, strlen(s));
}

void xfree(void *p) {
    if (!p) return;
    g_live--;
    free(p);
}

long xalloc_live(void) {
    return g_live;
}
