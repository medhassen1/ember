#ifndef EMBER_EXPAND_H
#define EMBER_EXPAND_H

#include "shell.h"
#include "util.h"

/* Expand one raw word into zero or more fields: brace-free word expansion
 * (tilde, parameter, command and arithmetic substitution), IFS splitting of
 * unquoted results, pathname expansion and quote removal.
 * Each pushed item is an xstrdup'd string owned by `out`. */
void expand_word_fields(Shell *sh, const char *raw, Vec *out);

/* Expand without field splitting or globbing; always returns exactly one
 * string (assignments, redirection targets, case words). Caller xfree's it. */
char *expand_word_string(Shell *sh, const char *raw);

/* Expand every raw word of a command into its final argv fields, performing
 * brace expansion first. */
void expand_words(Shell *sh, const Vec *raw_words, Vec *out);

/* Expand a here-document body: parameter, command and arithmetic expansion
 * only; quotes are literal. Caller xfree's the result. */
char *expand_heredoc_body(Shell *sh, const char *body);

/* Expand a word into a shell pattern for `case` and ${v#pat}: quoted
 * characters are backslash-escaped so they match literally. Caller xfree's. */
char *expand_word_pattern(Shell *sh, const char *raw);

/* Value of a parameter name such as "HOME", "?", "#", "0", "1". Never NULL.
 * The result is a fresh string the caller xfree's. */
char *expand_parameter(Shell *sh, const char *name);

/* True if `name` is set (variables, positional parameters and specials). */
int parameter_is_set(Shell *sh, const char *name);

/* fnmatch(3)-based shell pattern match; returns 1 on a match. */
int pattern_match(const char *pattern, const char *text);

#endif
