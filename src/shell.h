#ifndef EMBER_SHELL_H
#define EMBER_SHELL_H

#include <sys/types.h>

#include <termios.h>

#include "ast.h"
#include "history.h"
#include "jobs.h"
#include "util.h"

typedef struct {
    char *name;
    char *value;
    int exported;
    int isset;     /* 0 for `export NAME` of a variable that has no value yet */
    int readonly;  /* assignments and unset are refused */
} Var;

typedef struct {
    char *name;
    char *value;
} Alias;

/* A shell function: its name and the compound command run when it is called. */
typedef struct {
    char *name;
    Command *body; /* reference counted; shared with the AST that defined it */
} Func;

/* What `local` must undo when a function call ends. */
typedef struct {
    char *name;
    char *old;       /* previous value, valid when was_set */
    int was_set;
    int was_exported;
} LocalSave;

/* One active function call. */
typedef struct {
    LocalSave *saves;
    size_t n, cap;
} Frame;

struct Shell {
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
    JobTable jobs;
    int jc;              /* job control active (interactive with a terminal) */
    int tty;             /* controlling terminal descriptor when jc is on */
    pid_t shell_pgid;
    struct termios shell_tmodes; /* terminal settings to restore after jobs */
    pid_t last_bg_pid;   /* $! */
    int in_subshell;     /* running inside a forked ( ... ) */
    unsigned cmd_seq;    /* interactive commands entered so far */
    unsigned warn_seq;   /* cmd_seq when we last warned about stopped jobs */
    int expand_error;    /* set by an expansion that must abort the command: 1 = this command, 2 = also exit a script */
    int subst_ran;       /* a command substitution ran since this was last cleared */
    int subst_status;    /* status of the most recent command substitution */
    int noglob;          /* `set -f`: leave pathname patterns alone */
    int opt_errexit;     /* set -e */
    int opt_nounset;     /* set -u */
    int opt_xtrace;      /* set -x */
    int opt_allexport;   /* set -a */
    int opt_pipefail;    /* set -o pipefail */
    int opt_noexec;      /* set -n: parse but do not run (scripts only) */
    int opt_noclobber;   /* set -C: `>` refuses to overwrite a regular file */
    int errexit_ignore;  /* >0 while running a condition, where -e must not fire */
    Func *funcs;
    size_t nfuncs, cfuncs;
    Frame *frames;       /* active function calls, innermost last */
    size_t nframes, cframes;
    int loop_depth;      /* loops currently being executed */
    int brk;             /* pending `break N` levels still to unwind */
    int cont;            /* pending `continue N` levels still to unwind */
    int returning;       /* a `return` is unwinding to the function boundary */
    int return_status;
    int source_depth;    /* nested `.` / source invocations (where return is legal) */
    char *traps[65];     /* trap commands by signal number; [0] is EXIT. NULL = default, "" = ignore */
    int optind_sub;      /* getopts: position inside a grouped option like -abc */
};

/* `envp` seeds exported variables; may be NULL. */
void shell_init(Shell *sh, char **envp, const char *name);
void shell_free(Shell *sh);

/* ---- variables ---- */
const char *shell_get(const Shell *sh, const char *name);
void shell_set(Shell *sh, const char *name, const char *value);
void shell_export(Shell *sh, const char *name);
int shell_unset(Shell *sh, const char *name);
int shell_is_exported(const Shell *sh, const char *name);
int shell_is_readonly(const Shell *sh, const char *name);
/* Mark a variable read-only (creating it unset if needed). */
void shell_set_readonly(Shell *sh, const char *name);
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

/* ---- shell options (set -e and friends) ---- */
/* Fill `buf` with the single-letter flags that are on, as in `$-`. */
void shell_option_flags(const Shell *sh, char *buf, size_t size);

/* ---- functions ---- */
/* Define or replace a function; takes a new reference to `body`. */
void shell_func_set(Shell *sh, const char *name, Command *body);
const Func *shell_func_get(const Shell *sh, const char *name);
int shell_func_unset(Shell *sh, const char *name);

/* ---- function call frames and `local` ---- */
void shell_frame_push(Shell *sh);
/* Restore every variable the frame localised, then drop it. */
void shell_frame_pop(Shell *sh);
/* Make `name` local to the current function (a no-op if it already is). */
void shell_local_declare(Shell *sh, const char *name);

/* ---- positional parameters ---- */
void shell_set_params(Shell *sh, char *const *argv, size_t argc);

#endif
