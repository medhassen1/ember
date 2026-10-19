#ifndef EMBER_EXEC_H
#define EMBER_EXEC_H

#include "ast.h"
#include "shell.h"

/* Run a parsed list; returns the status of the last pipeline executed. */
int exec_list(Shell *sh, const List *list);

/* Parse and run source text. Syntax errors are reported on stderr and give
 * status 2. Updates sh->last_status. */
int exec_string(Shell *sh, const char *src);

/* Run a script file. Status 127 if it cannot be read. */
int exec_file(Shell *sh, const char *path);

/* Locate an executable in $PATH (or accept a name containing '/').
 * Returns an xstrdup'd path or NULL. */
char *find_in_path(const Shell *sh, const char *name);

/* True if `src` is syntactically incomplete (open quote, trailing operator),
 * meaning an interactive reader should prompt for another line. */
int source_needs_more(const char *src);

/* Collect finished background children and, in an interactive shell, report
 * jobs that finished or stopped since the last call. */
void exec_reap_background(Shell *sh);

/* Run `src` in a forked subshell with its stdout captured. Trailing newlines
 * are stripped; sets sh->last_status to the command's status. The caller
 * xfree's the result. */
char *command_substitute(Shell *sh, const char *src);

#endif
