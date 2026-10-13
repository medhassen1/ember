#ifndef EMBER_UTIL_H
#define EMBER_UTIL_H

#include <stdarg.h>
#include <stddef.h>

/* ---- allocation ----------------------------------------------------- */

/* All memory goes through these wrappers. They abort on failure and keep a
 * count of live allocations so tests can assert nothing leaks. */
void *xmalloc(size_t n);
void *xcalloc(size_t count, size_t size);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
char *xstrndup(const char *s, size_t n);
void xfree(void *p);
long xalloc_live(void);

/* ---- growable string ------------------------------------------------ */

typedef struct {
    char *data; /* always NUL-terminated once str_init has run */
    size_t len;
    size_t cap;
} Str;

void str_init(Str *s);
void str_free(Str *s);
void str_clear(Str *s);
void str_putc(Str *s, char c);
void str_putn(Str *s, const char *p, size_t n);
void str_puts(Str *s, const char *p);
void str_printf(Str *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* Hand the buffer to the caller (who must xfree it) and reset to empty. */
char *str_take(Str *s);

/* ---- pointer vector ------------------------------------------------- */

typedef struct {
    void **items;
    size_t len;
    size_t cap;
} Vec;

void vec_init(Vec *v);
void vec_push(Vec *v, void *item);
void *vec_pop(Vec *v);
void vec_remove(Vec *v, size_t index);
/* Free the item array only. */
void vec_free(Vec *v);
/* Free every item with xfree, then the array. */
void vec_free_all(Vec *v);
/* NULL-terminated copy of the items, to be xfree'd by the caller. */
char **vec_to_argv(const Vec *v);

#endif
