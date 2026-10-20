#ifndef EMBER_COMPLETE_H
#define EMBER_COMPLETE_H

#include "shell.h"
#include "util.h"

/* Tab completion. `line` is the text before the cursor.
 *
 * On return, *start is the byte offset where the word being completed begins,
 * `out` holds the sorted candidate replacements for that word (directories end
 * in '/'), and the return value is the longest common prefix of them (an
 * xstrdup'd string; may equal the existing word). The first word of a command
 * completes command names (functions, builtins, aliases, $PATH executables);
 * later words, and words containing '/', complete file names. A leading '$'
 * completes variable names. */
char *complete_line(Shell *sh, const char *line, size_t *start, Vec *out);

/* Longest common prefix of a set of strings. Caller xfree's. */
char *common_prefix(const Vec *items);

/* Backslash-escape characters that would be special to the shell. */
void complete_escape(const char *s, Str *out);

#endif
