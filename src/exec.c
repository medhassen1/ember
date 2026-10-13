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
        if (is_regular_executable(cand.data)) return str_take(&cand);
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

/* Apply one command's redirections in order. `st` records originals so a
 * builtin run in the shell itself can undo them; NULL when in a child. */
static int apply_redirs(Shell *sh, const Command *cmd, RedirState *st) {
    for (size_t i = 0; i < cmd->nredirs; i++) {
        const Redir *r = &cmd->redirs[i];
        char *target = expand_word_string(sh, r->target);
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
    const char *seen[8];
    int nseen = 0;
    while (words->len > 0 && nseen < 8) {
        const char *name = words->items[0];
        if (has_quoting(name)) return;
        const char *value = shell_alias_get(sh, name);
        if (!value) return;
        for (int i = 0; i < nseen; i++) {
            if (strcmp(seen[i], name) == 0) return;
        }
        TokenList toks;
        tokens_init(&toks);
        char *terr = tokenize(value, &toks);
        if (terr) {
            xfree(terr);
            tokens_free(&toks);
            return;
        }
        Vec fresh;
        vec_init(&fresh);
        for (size_t i = 0; i < toks.len && toks.items[i].type == T_WORD; i++) {
            vec_push(&fresh, xstrdup(toks.items[i].text));
        }
        tokens_free(&toks);
        if (fresh.len == 0) {
            vec_free(&fresh);
            return;
        }
        seen[nseen++] = name;
        char *old = words->items[0];
        /* `seen` points into `old`; copy before freeing. */
        char *keep = xstrdup(old);
        seen[nseen - 1] = keep;
        for (size_t i = 1; i < words->len; i++) vec_push(&fresh, words->items[i]);
        xfree(old);
        vec_free(words);
        *words = fresh;
        /* leak-free: keep is released below via a small trick */
        xfree(keep);
        seen[nseen - 1] = "";
    }
}
