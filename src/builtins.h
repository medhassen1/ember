#ifndef EMBER_BUILTINS_H
#define EMBER_BUILTINS_H

#include "shell.h"

typedef int (*BuiltinFn)(Shell *sh, int argc, char **argv);

typedef struct {
    const char *name;
    BuiltinFn fn;
    const char *summary;
} Builtin;

/* Job-control builtins live in jobcmds.c. */
int cmd_jobs(Shell *sh, int argc, char **argv);
int cmd_fg(Shell *sh, int argc, char **argv);
int cmd_bg(Shell *sh, int argc, char **argv);
int cmd_wait(Shell *sh, int argc, char **argv);
int cmd_kill(Shell *sh, int argc, char **argv);
int cmd_disown(Shell *sh, int argc, char **argv);

/* Flow-control builtins live in flow.c. */
int cmd_break(Shell *sh, int argc, char **argv);
int cmd_continue(Shell *sh, int argc, char **argv);
int cmd_return(Shell *sh, int argc, char **argv);
int cmd_local(Shell *sh, int argc, char **argv);
int cmd_eval(Shell *sh, int argc, char **argv);
int cmd_command(Shell *sh, int argc, char **argv);          /* misc.c */
int cmd_exec_placeholder(Shell *sh, int argc, char **argv);
int cmd_umask(Shell *sh, int argc, char **argv);
int cmd_ulimit(Shell *sh, int argc, char **argv);
int cmd_printf(Shell *sh, int argc, char **argv);
int cmd_getopts(Shell *sh, int argc, char **argv);
int cmd_set(Shell *sh, int argc, char **argv); /* shopts.c */
void print_quoted(const char *s);        /* builtins.c */
int cmd_test(Shell *sh, int argc, char **argv); /* `test` and `[` (testcmd.c) */

/* True for POSIX special builtins, which functions may not shadow. */
int builtin_is_special(const char *name);

/* NULL if `name` is not a builtin. */
const Builtin *builtin_find(const char *name);
const Builtin *builtin_table(size_t *count);

/* Run a builtin and flush stdio so redirections can be undone safely. */
int builtin_run(const Builtin *b, Shell *sh, int argc, char **argv);

#endif
