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
