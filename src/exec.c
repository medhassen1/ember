#include "exec.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "builtins.h"
#include "expand.h"
#include "jobs.h"
#include "parser.h"
#include "token.h"

/* ---- PATH lookup ----------------------------------------------------- */

static int is_regular_executable(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode) && access(path, X_OK) == 0;
}

char *find_in_path(const Shell *sh, const char *name) {
    if (!*name) return NULL;
    if (strchr(name, '/')) return is_regular_executable(name) ? xstrdup(name) : NULL;
    const char *path = shell_get(sh, "PATH");
    if (!path) return NULL;
    const char *p = path;
    for (;;) {
        const char *end = strchr(p, ':');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        Str cand;
        str_init(&cand);
        if (len == 0) str_putc(&cand, '.');
        else str_putn(&cand, p, len);
        str_putc(&cand, '/');
        str_puts(&cand, name);
        if (is_regular_executable(cand.data)) {
            char *found = str_take(&cand);
            str_free(&cand);
            return found;
        }
        str_free(&cand);
        if (!end) break;
        p = end + 1;
    }
    return NULL;
}

/* ---- redirections ----------------------------------------------------- */

#define MAX_SAVED 16

typedef struct {
    struct {
        int fd;
        int saved; /* duplicate of the original, or -1 if fd was closed */
    } items[MAX_SAVED];
    int n;
} RedirState;

static void save_fd(RedirState *st, int fd) {
    if (!st) return;
    for (int i = 0; i < st->n; i++) {
        if (st->items[i].fd == fd) return;
    }
    if (st->n == MAX_SAVED) return;
    int copy = fcntl(fd, F_DUPFD_CLOEXEC, 10);
    st->items[st->n].fd = fd;
    st->items[st->n].saved = copy;
    st->n++;
}

static void restore_redirs(RedirState *st) {
    for (int i = st->n - 1; i >= 0; i--) {
        if (st->items[i].saved >= 0) {
            dup2(st->items[i].saved, st->items[i].fd);
            close(st->items[i].saved);
        } else {
            close(st->items[i].fd);
        }
    }
    st->n = 0;
}

static int parse_fd_word(const char *s) {
    if (!*s) return -1;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') return -1;
    }
    return atoi(s);
}

/* Give the here-document body a readable descriptor: a pipe for small bodies,
 * an unlinked temporary file for large ones (a pipe writer would block). */
static int heredoc_fd(const char *body, size_t len) {
    if (len < 4096) {
        int p[2];
        if (pipe(p) < 0) return -1;
        if (len && write(p[1], body, len) < 0) {
            close(p[0]);
            close(p[1]);
            return -1;
        }
        close(p[1]);
        return p[0];
    }
    const char *dir = getenv("TMPDIR");
    char path[512];
    snprintf(path, sizeof path, "%s/ember-heredoc-XXXXXX", dir && *dir ? dir : "/tmp");
    int fd = mkstemp(path);
    if (fd < 0) return -1;
    unlink(path);
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, body + off, len - off);
        if (n < 0) {
            close(fd);
            return -1;
        }
        off += (size_t)n;
    }
    lseek(fd, 0, SEEK_SET);
    return fd;
}

/* Redirect r->fd from a here-document or here-string. Returns 0 or -1. */
static int apply_here(Shell *sh, const Redir *r, RedirState *st) {
    char *body;
    if (r->kind == R_HERESTR) {
        char *w = expand_word_string(sh, r->target);
        Str s;
        str_init(&s);
        str_puts(&s, w);
        str_putc(&s, '\n');
        body = str_take(&s);
        str_free(&s);
        xfree(w);
    } else if (r->literal) {
        body = xstrdup(r->target);
    } else {
        body = expand_heredoc_body(sh, r->target);
    }
    if (sh->expand_error) {
        xfree(body);
        return -1;
    }
    save_fd(st, r->fd);
    int fd = heredoc_fd(body, strlen(body));
    xfree(body);
    if (fd < 0) {
        fprintf(stderr, "ember: here-document: %s\n", strerror(errno));
        return -1;
    }
    if (fd != r->fd) {
        dup2(fd, r->fd);
        close(fd);
    }
    return 0;
}

/* After an expansion: if it failed, clear the flag, end a non-interactive
 * shell when the failure was fatal, and return the status to report (0 if the
 * expansion succeeded). */
static int take_expand_error(Shell *sh) {
    int e = sh->expand_error;
    if (!e) return 0;
    sh->expand_error = 0;
    if (e >= 2 && !sh->interactive) {
        sh->exiting = 1;
        sh->exit_code = 2;
    }
    return e >= 2 ? 2 : 1;
}

/* Apply one command's redirections in order. `st` records originals so a
 * builtin run in the shell itself can undo them; NULL when in a child. */
static int apply_redirs(Shell *sh, const Command *cmd, RedirState *st) {
    for (size_t i = 0; i < cmd->nredirs; i++) {
        const Redir *r = &cmd->redirs[i];
        if (r->kind == R_HEREDOC || r->kind == R_HERESTR) {
            if (apply_here(sh, r, st) < 0) {
                take_expand_error(sh);
                return -1;
            }
            continue;
        }
        char *target = expand_word_string(sh, r->target);
        if (take_expand_error(sh)) {
            xfree(target);
            return -1;
        }
        int status = 0;
        save_fd(st, r->fd);
        if (r->kind == R_DUP_IN || r->kind == R_DUP_OUT) {
            if (strcmp(target, "-") == 0) {
                close(r->fd);
            } else {
                int src = parse_fd_word(target);
                if (src < 0 || fcntl(src, F_GETFD) < 0) {
                    fprintf(stderr, "ember: %s: Bad file descriptor\n", target);
                    status = -1;
                } else if (src != r->fd && dup2(src, r->fd) < 0) {
                    fprintf(stderr, "ember: %s: %s\n", target, strerror(errno));
                    status = -1;
                }
            }
        } else if (*target == '\0') {
            fprintf(stderr, "ember: %s: ambiguous redirect\n", r->target);
            status = -1;
        } else {
            int flags = r->kind == R_IN ? O_RDONLY
                      : r->kind == R_OUT ? (O_WRONLY | O_CREAT | O_TRUNC)
                                         : (O_WRONLY | O_CREAT | O_APPEND);
            int fd = open(target, flags, 0666);
            if (fd < 0) {
                fprintf(stderr, "ember: %s: %s\n", target, strerror(errno));
                status = -1;
            } else {
                if (fd != r->fd) {
                    dup2(fd, r->fd);
                    close(fd);
                }
            }
        }
        xfree(target);
        if (status < 0) return -1;
    }
    return 0;
}

/* ---- aliases ------------------------------------------------------------ */

static int has_quoting(const char *w) {
    return strpbrk(w, "'\"\\$") != NULL;
}

/* Replace words[0] by its alias definition (words only), repeatedly, never
 * expanding the same alias twice. */
static void apply_aliases(Shell *sh, Vec *words) {
    Vec seen; /* owned copies of alias names already expanded */
    vec_init(&seen);
    while (words->len > 0 && seen.len < 8) {
        const char *name = words->items[0];
        if (has_quoting(name)) break;
        const char *value = shell_alias_get(sh, name);
        if (!value) break;
        int repeated = 0;
        for (size_t i = 0; i < seen.len; i++) {
            if (strcmp(seen.items[i], name) == 0) repeated = 1;
        }
        if (repeated) break;
        TokenList toks;
        tokens_init(&toks);
        char *terr = tokenize(value, &toks);
        Vec fresh;
        vec_init(&fresh);
        if (!terr) {
            for (size_t i = 0; i < toks.len && toks.items[i].type == T_WORD; i++) {
                vec_push(&fresh, xstrdup(toks.items[i].text));
            }
        }
        xfree(terr);
        tokens_free(&toks);
        if (fresh.len == 0) {
            vec_free_all(&fresh);
            break;
        }
        vec_push(&seen, xstrdup(name));
        xfree(words->items[0]);
        for (size_t i = 1; i < words->len; i++) vec_push(&fresh, words->items[i]);
        vec_free(words);
        *words = fresh;
    }
    vec_free_all(&seen);
}

/* ---- job descriptions ---------------------------------------------------- */

static void list_text(const List *l, Str *out);

static void command_text(const Command *c, Str *out) {
    if (c->kind != C_SIMPLE) {
        str_puts(out, c->kind == C_SUBSHELL ? "( " : "{ ");
        list_text(c->body, out);
        str_puts(out, c->kind == C_SUBSHELL ? " )" : "; }");
        return;
    }
    int first = 1;
    for (size_t i = 0; i < c->assigns.len; i++, first = 0) {
        if (!first) str_putc(out, ' ');
        str_puts(out, c->assigns.items[i]);
    }
    for (size_t i = 0; i < c->words.len; i++, first = 0) {
        if (!first) str_putc(out, ' ');
        str_puts(out, c->words.items[i]);
    }
}

static void pipeline_text(const Pipeline *pl, Str *out) {
    if (pl->negate) str_puts(out, "! ");
    for (size_t i = 0; i < pl->n; i++) {
        if (i) str_puts(out, " | ");
        command_text(pl->cmds[i], out);
    }
}

static void list_text(const List *l, Str *out) {
    for (size_t i = 0; i < l->n; i++) {
        pipeline_text(l->items[i].pipeline, out);
        if (i + 1 < l->n || l->items[i].op == OP_BG) {
            ListOp op = l->items[i].op;
            str_puts(out, op == OP_AND ? " && " : op == OP_OR ? " || " : op == OP_BG ? " & " : "; ");
        }
    }
}

/* ---- running one command -------------------------------------------- */

static int status_from_wait(int st) {
    return wait_status_to_code(st);
}

static int wait_for(pid_t pid) {
    int st;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) return 1;
    }
    return status_from_wait(st);
}

/* Replace the process with `argv`; only returns on failure (126 or 127). */
static int exec_external(Shell *sh, char **argv) {
    char *path = find_in_path(sh, argv[0]);
    if (!path) {
        struct stat st;
        if (strchr(argv[0], '/') && stat(argv[0], &st) == 0) {
            fprintf(stderr, "ember: %s: %s\n", argv[0], S_ISDIR(st.st_mode) ? "Is a directory" : "Permission denied");
            return 126;
        }
        if (strchr(argv[0], '/')) fprintf(stderr, "ember: %s: No such file or directory\n", argv[0]);
        else fprintf(stderr, "ember: %s: command not found\n", argv[0]);
        return 127;
    }
    char **env = shell_build_env(sh);
    execve(path, argv, env);
    int e = errno;
    fprintf(stderr, "ember: %s: %s\n", argv[0], strerror(e));
    shell_free_env(env);
    xfree(path);
    return 126;
}

typedef struct {
    char *name;
    char *old;      /* previous value, NULL if it was unset */
    int was_exported;
} SavedVar;

/* Evaluate NAME=value assignments. When `temporary`, remember old values so
 * restore_assigns can undo them after the command. */
static size_t apply_assigns(Shell *sh, const Command *cmd, SavedVar **saved, int temporary) {
    size_t n = cmd->assigns.len;
    *saved = temporary ? xcalloc(n ? n : 1, sizeof(SavedVar)) : NULL;
    for (size_t i = 0; i < n; i++) {
        const char *raw = cmd->assigns.items[i];
        const char *eq = strchr(raw, '=');
        char *name = xstrndup(raw, (size_t)(eq - raw));
        char *value = expand_word_string(sh, eq + 1);
        if (sh->expand_error) {
            xfree(name);
            xfree(value);
            break;
        }
        if (temporary) {
            const char *old = shell_get(sh, name);
            (*saved)[i].name = xstrdup(name);
            (*saved)[i].old = old ? xstrdup(old) : NULL;
            (*saved)[i].was_exported = shell_is_exported(sh, name);
        }
        shell_set(sh, name, value);
        if (temporary) shell_export(sh, name);
        xfree(name);
        xfree(value);
    }
    return n;
}

static void restore_assigns(Shell *sh, SavedVar *saved, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (saved[i].old) {
            shell_set(sh, saved[i].name, saved[i].old);
            if (!saved[i].was_exported) {
                /* re-set without the export flag */
                char *val = xstrdup(saved[i].old);
                shell_unset(sh, saved[i].name);
                shell_set(sh, saved[i].name, val);
                xfree(val);
            }
        } else {
            shell_unset(sh, saved[i].name);
        }
        xfree(saved[i].name);
        xfree(saved[i].old);
    }
    xfree(saved);
}

/* In a child process: make `NAME=value` prefixes part of the environment, then exec. */
static int exec_with_assigns(Shell *sh, const Command *cmd, char **argv) {
    apply_assigns(sh, cmd, &(SavedVar *){NULL}, 0);
    for (size_t i = 0; i < cmd->assigns.len; i++) {
        const char *word = cmd->assigns.items[i];
        char *name = xstrndup(word, (size_t)(strchr(word, '=') - word));
        shell_export(sh, name);
        xfree(name);
    }
    return exec_external(sh, argv);
}

static int run_command(Shell *sh, const Command *cmd, int in_child);

/* ---- processes ------------------------------------------------------------- */

static void child_init(Shell *sh) {
    static const int sigs[] = {SIGINT, SIGQUIT, SIGTSTP, SIGTTIN, SIGTTOU, SIGCHLD, SIGPIPE};
    for (size_t i = 0; i < sizeof sigs / sizeof sigs[0]; i++) signal(sigs[i], SIG_DFL);
    /* The inherited job table stays visible (`jobs | wc -l` works); the child
     * can only ever wait for its own children, so it cannot disturb the parent. */
    sh->in_subshell = 1;
    sh->interactive = 0;
    sh->jc = 0;
}

/* Fork one process of a job. `pgid` is 0 for the first process, which becomes
 * the group leader when job control is on. Returns 0 in the child. */
static pid_t fork_proc(Shell *sh, pid_t pgid) {
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "ember: fork: %s\n", strerror(errno));
        return -1;
    }
    if (pid == 0) {
        if (sh->jc) setpgid(0, pgid);
        child_init(sh);
        return 0;
    }
    if (sh->jc) setpgid(pid, pgid ? pgid : pid);
    return pid;
}

static int child_code(const Shell *sh, int status) {
    return sh->exiting ? sh->exit_code : status;
}

/* Wait for a lone foreground process, using the job table under job control
 * so that Ctrl-Z can stop it. */
static int wait_single(Shell *sh, pid_t pid, const char *text) {
    if (!sh->jc) return wait_for(pid);
    Job *job = jobs_add(sh, pid, &pid, 1, text);
    return jobs_run_fg(sh, job);
}

static int run_subshell_body(Shell *sh, const Command *cmd) {
    if (apply_redirs(sh, cmd, NULL) < 0) return 1;
    int status = exec_list(sh, cmd->body);
    return child_code(sh, status);
}

/* Fork and run `cmd` (an external program when `argv` is set, otherwise a
 * subshell) in the foreground. */
static int run_forked_fg(Shell *sh, const Command *cmd, char **argv) {
    Str text;
    str_init(&text);
    command_text(cmd, &text);
    pid_t pid = fork_proc(sh, 0);
    if (pid < 0) {
        str_free(&text);
        return 1;
    }
    if (pid == 0) {
        int code = 1;
        if (!argv) code = run_subshell_body(sh, cmd);
        else if (apply_redirs(sh, cmd, NULL) == 0) code = exec_with_assigns(sh, cmd, argv);
        fflush(NULL);
        _exit(child_code(sh, code));
    }
    int status = wait_single(sh, pid, text.data);
    str_free(&text);
    return status;
}

/* Run one simple command. When `in_child` the process is already a forked
 * child (pipeline stage or background job) and external programs are exec'd
 * directly instead of forking again. */
static int run_simple(Shell *sh, const Command *cmd, int in_child) {
    Vec raw, argv_v;
    vec_init(&raw);
    vec_init(&argv_v);
    for (size_t i = 0; i < cmd->words.len; i++) vec_push(&raw, xstrdup(cmd->words.items[i]));
    apply_aliases(sh, &raw);
    expand_words(sh, &raw, &argv_v);
    vec_free_all(&raw);

    int status = take_expand_error(sh);
    if (status) {
        vec_free_all(&argv_v);
        return status;
    }
    if (argv_v.len == 0) {
        /* Assignment-only or redirection-only command. Its status is that of
         * the last command substitution it performed, if any. */
        RedirState st = {.n = 0};
        sh->subst_ran = 0;
        if (apply_redirs(sh, cmd, in_child ? NULL : &st) < 0) status = 1;
        if (!in_child) restore_redirs(&st);
        if (status == 0) {
            apply_assigns(sh, cmd, &(SavedVar *){NULL}, 0);
            status = take_expand_error(sh);
            if (!status && sh->subst_ran) status = sh->subst_status;
        }
        vec_free_all(&argv_v);
        return status;
    }

    char **argv = vec_to_argv(&argv_v);
    int argc = (int)argv_v.len;
    const Builtin *builtin = builtin_find(argv[0]);

    if (builtin) {
        SavedVar *saved;
        size_t nsaved = apply_assigns(sh, cmd, &saved, 1);
        RedirState st = {.n = 0};
        if (apply_redirs(sh, cmd, &st) < 0) status = 1;
        else status = builtin_run(builtin, sh, argc, argv);
        fflush(stdout);
        restore_redirs(&st);
        restore_assigns(sh, saved, nsaved);
    } else if (in_child) {
        if (apply_redirs(sh, cmd, NULL) < 0) {
            status = 1;
        } else {
            status = exec_with_assigns(sh, cmd, argv);
        }
    } else {
        status = run_forked_fg(sh, cmd, argv);
    }
    xfree(argv);
    vec_free_all(&argv_v);
    return status;
}


/* Compound command run inside the current process (or an already-forked child). */
static int run_group(Shell *sh, const Command *cmd, int in_child) {
    RedirState st = {.n = 0};
    if (apply_redirs(sh, cmd, in_child ? NULL : &st) < 0) {
        if (!in_child) restore_redirs(&st);
        return 1;
    }
    int status = exec_list(sh, cmd->body);
    fflush(stdout);
    if (!in_child) restore_redirs(&st);
    return status;
}

static int run_command(Shell *sh, const Command *cmd, int in_child) {
    switch (cmd->kind) {
    case C_SUBSHELL:
        return in_child ? run_subshell_body(sh, cmd) : run_forked_fg(sh, cmd, NULL);
    case C_GROUP:
        return run_group(sh, cmd, in_child);
    case C_SIMPLE:
        break;
    }
    return run_simple(sh, cmd, in_child);
}

/* ---- pipelines and lists ---------------------------------------------- */

/* Start every stage of `pl` as one job. Foreground jobs are waited for;
 * background jobs are registered and reported. */
static int launch_pipeline(Shell *sh, const Pipeline *pl, int background) {
    size_t n = pl->n;
    pid_t *pids = xcalloc(n, sizeof(pid_t));
    pid_t pgid = 0;
    int prev_read = -1;
    size_t started = 0;
    int null_stdin = background && !sh->interactive;
    for (size_t i = 0; i < n; i++) {
        int fds[2] = {-1, -1};
        if (i + 1 < n && pipe(fds) < 0) {
            fprintf(stderr, "ember: pipe: %s\n", strerror(errno));
            break;
        }
        pid_t pid = fork_proc(sh, pgid);
        if (pid < 0) {
            if (fds[0] >= 0) { close(fds[0]); close(fds[1]); }
            break;
        }
        if (pid == 0) {
            if (prev_read >= 0) {
                dup2(prev_read, 0);
                close(prev_read);
            } else if (null_stdin) {
                int null = open("/dev/null", O_RDONLY);
                if (null >= 0) { dup2(null, 0); close(null); }
            }
            if (fds[1] >= 0) { dup2(fds[1], 1); close(fds[1]); close(fds[0]); }
            int code = run_command(sh, pl->cmds[i], 1);
            fflush(NULL);
            _exit(child_code(sh, code));
        }
        if (pgid == 0) pgid = pid;
        pids[started++] = pid;
        if (prev_read >= 0) close(prev_read);
        if (fds[1] >= 0) close(fds[1]);
        prev_read = fds[0];
    }
    if (prev_read >= 0) close(prev_read);

    int status = 1;
    if (started == 0) {
        xfree(pids);
        return 1;
    }
    Str text;
    str_init(&text);
    pipeline_text(pl, &text);
    int track = sh->jc || background;
    if (track) {
        Job *job = jobs_add(sh, sh->jc ? pgid : pids[0], pids, started, text.data);
        if (background) {
            sh->last_bg_pid = pids[started - 1];
            if (sh->interactive) fprintf(stderr, "[%d] %ld\n", job->id, (long)job->pgid);
            status = 0;
        } else {
            status = jobs_run_fg(sh, job);
        }
    } else {
        for (size_t i = 0; i < started; i++) {
            int s = wait_for(pids[i]);
            if (i + 1 == started) status = s;
        }
    }
    str_free(&text);
    xfree(pids);
    return status;
}

static int run_pipeline_fg(Shell *sh, const Pipeline *pl) {
    int status = pl->n == 1 ? run_command(sh, pl->cmds[0], 0) : launch_pipeline(sh, pl, 0);
    if (pl->negate) status = status == 0 ? 1 : 0;
    return status;
}

static int run_pipeline_bg(Shell *sh, const Pipeline *pl) {
    return launch_pipeline(sh, pl, 1);
}

void exec_reap_background(Shell *sh) {
    jobs_notify(sh, sh->interactive ? stderr : NULL);
}

int exec_list(Shell *sh, const List *list) {
    int status = sh->last_status;
    ListOp prev = OP_SEQ;
    for (size_t i = 0; i < list->n && !sh->exiting; i++) {
        const ListItem *item = &list->items[i];
        int skip = (prev == OP_AND && status != 0) || (prev == OP_OR && status == 0);
        if (!skip) {
            status = item->op == OP_BG ? run_pipeline_bg(sh, item->pipeline)
                                       : run_pipeline_fg(sh, item->pipeline);
            sh->last_status = status;
        }
        prev = item->op;
    }
    return status;
}

/* ---- entry points ------------------------------------------------------- */

char *command_substitute(Shell *sh, const char *src) {
    int fds[2];
    if (pipe(fds) < 0) {
        fprintf(stderr, "ember: pipe: %s\n", strerror(errno));
        sh->last_status = 1;
        return xstrdup("");
    }
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "ember: fork: %s\n", strerror(errno));
        close(fds[0]);
        close(fds[1]);
        sh->last_status = 1;
        return xstrdup("");
    }
    if (pid == 0) {
        /* Same process group as the shell: the substitution belongs to the
         * command being run, not to a job of its own. */
        close(fds[0]);
        if (fds[1] != STDOUT_FILENO) {
            dup2(fds[1], STDOUT_FILENO);
            close(fds[1]);
        }
        child_init(sh);
        int status = exec_string(sh, src);
        fflush(NULL);
        _exit(child_code(sh, status) & 0xFF);
    }
    close(fds[1]);
    Str out;
    str_init(&out);
    char buf[4096];
    for (;;) {
        ssize_t n = read(fds[0], buf, sizeof buf);
        if (n > 0) {
            str_putn(&out, buf, (size_t)n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    close(fds[0]);
    sh->last_status = wait_for(pid);
    sh->subst_ran = 1;
    sh->subst_status = sh->last_status;
    while (out.len > 0 && out.data[out.len - 1] == '\n') out.data[--out.len] = '\0';
    char *result = str_take(&out);
    str_free(&out);
    return result;
}

int exec_string(Shell *sh, const char *src) {
    List list;
    list_init(&list);
    char *perr = parse_source(src, &list);
    if (perr) {
        fprintf(stderr, "ember: %s\n", perr);
        xfree(perr);
        list_free(&list);
        sh->last_status = 2;
        return 2;
    }
    int status = exec_list(sh, &list);
    list_free(&list);
    sh->last_status = status;
    return status;
}

int exec_file(Shell *sh, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "ember: %s: %s\n", path, strerror(errno));
        sh->last_status = 127;
        return 127;
    }
    Str text;
    str_init(&text);
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) str_putn(&text, buf, n);
    fclose(f);
    int status = exec_string(sh, text.data);
    str_free(&text);
    return status;
}

int source_needs_more(const char *src) {
    size_t len = strlen(src);
    while (len > 0 && src[len - 1] == '\n') len--;
    size_t slashes = 0;
    while (slashes < len && src[len - 1 - slashes] == '\\') slashes++;
    if (slashes % 2 == 1) return 1;
    List list;
    list_init(&list);
    char *perr = parse_source(src, &list);
    int more = perr && (strstr(perr, "unterminated") || strstr(perr, "unexpected end of input"));
    xfree(perr);
    list_free(&list);
    return more != 0;
}
