#ifndef EMBER_SCAN_H
#define EMBER_SCAN_H

#include <stddef.h>

/* Helpers that find where a nested construct ends inside raw shell text.
 * Each takes the index of the opening character and returns the index just
 * past the matching close, or 0 when the construct is unterminated. They
 * understand quoting, backslashes and nesting, so `$(echo ")")` is one unit. */

/* s[i] == '(' : the matching ')'. Used for $( ... ) and $(( ... )). */
size_t scan_paren_end(const char *s, size_t i);

/* s[i] == '{' : the matching '}' of a ${ ... } expansion. */
size_t scan_brace_end(const char *s, size_t i);

/* s[i] == '`' : the closing backtick. A backslash escapes the next character. */
size_t scan_backtick_end(const char *s, size_t i);

/* s[i] == '$' : the end of the `$(`, `$((` or `${` construct starting here,
 * or i + 1 when '$' does not open one. Returns 0 if unterminated. */
size_t scan_dollar_end(const char *s, size_t i);

#endif
