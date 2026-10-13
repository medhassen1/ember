#ifndef EMBER_EXPAND_H
#define EMBER_EXPAND_H

#include "shell.h"
#include "util.h"

/* Expand one raw word into zero or more fields: tilde, parameter expansion,
 * quote removal, and IFS splitting of unquoted expansion results.
 * Each pushed item is an xstrdup'd string owned by `out`. */
void expand_word_fields(Shell *sh, const char *raw, Vec *out);

/* Expand without field splitting; always returns exactly one string
 * (for assignments and redirection targets). Caller xfree's it. */
char *expand_word_string(Shell *sh, const char *raw);

/* Expand every raw word of a command into its final argv fields. */
void expand_words(Shell *sh, const Vec *raw_words, Vec *out);

/* Value of a parameter name such as "HOME", "?", "#", "0", "1". Never NULL.
 * The result is a fresh string the caller xfree's. */
char *expand_parameter(Shell *sh, const char *name);

#endif
