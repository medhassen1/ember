#ifndef EMBER_HISTORY_H
#define EMBER_HISTORY_H

#include <stddef.h>

#define HISTORY_MAX 1000

/* Fixed-size ring of the most recent command lines. */
typedef struct {
    char *lines[HISTORY_MAX];
    size_t start;   /* index of the oldest entry */
    size_t count;
    unsigned long total; /* lines ever added; used for entry numbers */
} History;

void history_init(History *h);
void history_free(History *h);
/* Add a line; blank lines and immediate repeats are ignored. Returns 1 if stored. */
int history_add(History *h, const char *line);
size_t history_len(const History *h);
/* i = 0 is the oldest retained entry. NULL when out of range. */
const char *history_get(const History *h, size_t i);
/* Entry number as shown by the `history` builtin (1-based, never reused). */
unsigned long history_number(const History *h, size_t i);
void history_clear(History *h);

/* Reverse incremental search: the index of the newest entry strictly before
 * `before` whose text contains `query`, or (size_t)-1 if none. An empty query
 * matches nothing. Pass history_len() to start from the newest entry. */
size_t history_search_back(const History *h, const char *query, size_t before);

#endif
