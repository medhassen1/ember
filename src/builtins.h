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

/* NULL if `name` is not a builtin. */
const Builtin *builtin_find(const char *name);
const Builtin *builtin_table(size_t *count);

/* Run a builtin and flush stdio so redirections can be undone safely. */
int builtin_run(const Builtin *b, Shell *sh, int argc, char **argv);

#endif
