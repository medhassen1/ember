#ifndef EMBER_ARITH_H
#define EMBER_ARITH_H

#include "shell.h"

/* Evaluate a shell arithmetic expression (the inside of $(( ... ))).
 * Supports decimal, octal (0NN) and hex (0xNN) constants, shell variables,
 * parentheses, unary + - ! ~, the C binary operators with C precedence,
 * ?:, and assignment operators (= += -= *= /= %= <<= >>= &= ^= |=).
 * Returns 0 and stores the value in *out on success. On failure returns -1
 * and stores a malloc'd message in *err (the caller xfree's it). */
int arith_eval(Shell *sh, const char *expr, long *out, char **err);

#endif
