#ifndef EMBER_PROMPT_H
#define EMBER_PROMPT_H

#include "shell.h"

/* Expand backslash escapes in a prompt format:
 *   \u user  \h host  \H full host  \w cwd (~ for home)  \W cwd basename
 *   \$ '#' for root else '$'  \? last status  \j job count  \! history number
 *   \t \T \A \@ clock  \d date  \s shell name  \v version  \n \r \a \e \\
 *   \[ \] ignored (non-printing markers)  \NNN octal byte
 * Returns an xmalloc'd string. */
char *prompt_expand(Shell *sh, const char *format);

/* The prompt to show for a new command: $PS1 expanded, or the built-in
 * "ember[status]:cwd$ " when PS1 is unset. */
char *prompt_primary(Shell *sh);

/* The continuation prompt: $PS2 expanded, default "> ". */
char *prompt_secondary(Shell *sh);

#endif
