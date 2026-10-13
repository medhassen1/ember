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

/* ---- Str ------------------------------------------------------------- */

void str_init(Str *s) {
    s->cap = 16;
    s->len = 0;
    s->data = xmalloc(s->cap);
    s->data[0] = '\0';
}

void str_free(Str *s) {
    xfree(s->data);
    s->data = NULL;
    s->len = s->cap = 0;
}

void str_clear(Str *s) {
    s->len = 0;
    s->data[0] = '\0';
}

static void str_reserve(Str *s, size_t extra) {
    size_t need = s->len + extra + 1;
    if (need <= s->cap) return;
    while (s->cap < need) s->cap *= 2;
    s->data = xrealloc(s->data, s->cap);
}

void str_putc(Str *s, char c) {
    str_reserve(s, 1);
    s->data[s->len++] = c;
    s->data[s->len] = '\0';
}

void str_putn(Str *s, const char *p, size_t n) {
    str_reserve(s, n);
    memcpy(s->data + s->len, p, n);
    s->len += n;
    s->data[s->len] = '\0';
}

void str_puts(Str *s, const char *p) {
    str_putn(s, p, strlen(p));
}

void str_printf(Str *s, const char *fmt, ...) {
    va_list ap, copy;
    va_start(ap, fmt);
    va_copy(copy, ap);
    int n = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (n > 0) {
        str_reserve(s, (size_t)n);
        vsnprintf(s->data + s->len, (size_t)n + 1, fmt, ap);
        s->len += (size_t)n;
    }
    va_end(ap);
}

char *str_take(Str *s) {
    char *out = s->data;
    s->cap = 16;
    s->len = 0;
    s->data = xmalloc(s->cap);
    s->data[0] = '\0';
    return out;
}

/* ---- Vec ------------------------------------------------------------- */

void vec_init(Vec *v) {
    v->items = NULL;
    v->len = v->cap = 0;
}

void vec_push(Vec *v, void *item) {
    if (v->len == v->cap) {
        v->cap = v->cap ? v->cap * 2 : 8;
        v->items = xrealloc(v->items, v->cap * sizeof(void *));
    }
    v->items[v->len++] = item;
}

void *vec_pop(Vec *v) {
    return v->len ? v->items[--v->len] : NULL;
}

void vec_remove(Vec *v, size_t index) {
    if (index >= v->len) return;
    memmove(v->items + index, v->items + index + 1, (v->len - index - 1) * sizeof(void *));
    v->len--;
}

void vec_free(Vec *v) {
    xfree(v->items);
    vec_init(v);
}

void vec_free_all(Vec *v) {
    for (size_t i = 0; i < v->len; i++) xfree(v->items[i]);
    vec_free(v);
}

char **vec_to_argv(const Vec *v) {
    char **argv = xmalloc((v->len + 1) * sizeof(char *));
    for (size_t i = 0; i < v->len; i++) argv[i] = v->items[i];
    argv[v->len] = NULL;
    return argv;
}
