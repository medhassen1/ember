#ifndef EMBER_SHELL_H
#define EMBER_SHELL_H

#include <sys/types.h>

#include "history.h"
#include "util.h"

typedef struct {
    char *name;
    char *value;
    int exported;
} Var;

typedef struct {
    char *name;
    char *value;
} Alias;

typedef struct {
    Var *vars;
    size_t nvars, cvars;
    Alias *aliases;
    size_t naliases, caliases;
    History history;
    Vec params;          /* positional parameters $1.. */
    char *name;          /* $0 */
    pid_t pid;           /* $$ */
    int last_status;     /* $? */
    int interactive;
    int exiting;         /* set by `exit`; unwinds the run loop */
    int exit_code;
} Shell;

/* `envp` seeds exported variables; may be NULL. */
void shell_init(Shell *sh, char **envp, const char *name);
void shell_free(Shell *sh);

/* ---- variables ---- */
const char *shell_get(const Shell *sh, const char *name);
void shell_set(Shell *sh, const char *name, const char *value);
void shell_export(Shell *sh, const char *name);
int shell_unset(Shell *sh, const char *name);
int shell_is_exported(const Shell *sh, const char *name);
/* Fresh NULL-terminated "NAME=value" array for execve; free with shell_free_env. */
char **shell_build_env(const Shell *sh);
void shell_free_env(char **env);
/* Sorted by name, for `env`, `export` and `set`. */
size_t shell_var_count(const Shell *sh);
const Var *shell_var_at(const Shell *sh, size_t sorted_index);

/* ---- aliases ---- */
const char *shell_alias_get(const Shell *sh, const char *name);
void shell_alias_set(Shell *sh, const char *name, const char *value);
int shell_alias_unset(Shell *sh, const char *name);

/* ---- positional parameters ---- */
void shell_set_params(Shell *sh, char *const *argv, size_t argc);

#endif
