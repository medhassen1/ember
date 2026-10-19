#ifndef EMBER_BRACE_H
#define EMBER_BRACE_H

#include "util.h"

/* Brace expansion of one raw word: a{b,c}d -> abd acd, {1..3} -> 1 2 3,
 * {a..e..2} -> a c e. Quoted and escaped braces are left alone. Every
 * resulting word is pushed on `out` as an xstrdup'd string (a word with no
 * expandable braces is pushed unchanged). */
void brace_expand(const char *raw, Vec *out);

#endif
