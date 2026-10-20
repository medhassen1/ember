/* command -v, umask, ulimit, readonly and exec's placeholder entry. */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include "builtins.h"
#include "exec.h"

/* ---- command -v / -V -------------------------------------------------------------- */

static int describe(Shell *sh, const char *name, int verbose) {
    const char *alias = shell_alias_get(sh, name);
    if (alias) {
        if (verbose) printf("%s is aliased to `%s'\n", name, alias);
        else printf("alias %s='%s'\n", name, alias);
        return 0;
    }
    if (shell_func_get(sh, name)) {
        if (verbose) printf("%s is a function\n", name);
        else puts(name);
        return 0;
    }
    if (builtin_find(name)) {
        if (verbose) printf("%s is a shell builtin\n", name);
        else puts(name);
        return 0;
    }
    char *path = find_in_path(sh, name);
    if (path) {
        if (verbose) printf("%s is %s\n", name, path);
        else puts(path);
        xfree(path);
        return 0;
    }
    if (verbose) fprintf(stderr, "ember: command: %s: not found\n", name);
    return 1;
}

/* Reached only for `command -v|-V name...` or a bare `command`; the executor
 * handles `command name args` itself. */
int cmd_command(Shell *sh, int argc, char **argv) {
    int verbose = 0, query = 0, i = 1;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "-v") == 0) query = 1;
        else if (strcmp(argv[i], "-V") == 0) query = verbose = 1;
        else if (strcmp(argv[i], "-p") == 0) continue;
        else if (strcmp(argv[i], "--") == 0) { i++; break; }
        else {
            fprintf(stderr, "ember: command: %s: invalid option\n", argv[i]);
            return 2;
        }
    }
    if (!query) return 0;
    int status = 0;
    for (; i < argc; i++) {
        if (describe(sh, argv[i], verbose) != 0) status = 1;
    }
    return status;
}

int cmd_exec_placeholder(Shell *sh, int argc, char **argv) {
    (void)sh;
    (void)argc;
    (void)argv;
    return 0; /* the executor intercepts exec before it reaches here */
}

/* ---- umask ---------------------------------------------------------------------------- */

static mode_t current_umask(void) {
    mode_t m = umask(0);
    umask(m);
    return m;
}

static void print_symbolic(mode_t mask) {
    char out[32];
    size_t n = 0;
    const char who[3] = {'u', 'g', 'o'};
    for (int k = 0; k < 3; k++) {
        unsigned allowed = (~mask >> (6 - 3 * k)) & 7;
        if (k) out[n++] = ',';
        out[n++] = who[k];
        out[n++] = '=';
        if (allowed & 4) out[n++] = 'r';
        if (allowed & 2) out[n++] = 'w';
        if (allowed & 1) out[n++] = 'x';
    }
    out[n] = '\0';
    puts(out);
}

/* Apply a symbolic mode like u=rwx,go=rx or a+w to the permission set `perm`. */
static int apply_symbolic(const char *spec, mode_t *perm) {
    while (*spec) {
        unsigned who = 0;
        while (strchr("ugoa", *spec) && *spec) {
            who |= *spec == 'u' ? 0700 : *spec == 'g' ? 0070 : *spec == 'o' ? 0007 : 0777;
            spec++;
        }
        if (!who) who = 0777;
        while (*spec == '=' || *spec == '+' || *spec == '-') {
            char op = *spec++;
            unsigned bits = 0;
            while (strchr("rwx", *spec) && *spec) {
                unsigned b = *spec == 'r' ? 4 : *spec == 'w' ? 2 : 1;
                bits |= ((who & 0700) ? b << 6 : 0) | ((who & 0070) ? b << 3 : 0) | ((who & 0007) ? b : 0);
                spec++;
            }
            if (op == '=') *perm = (*perm & ~who) | bits;
            else if (op == '+') *perm |= bits;
            else *perm &= ~bits;
        }
        if (*spec == ',') spec++;
        else if (*spec) return -1;
    }
    return 0;
}

int cmd_umask(Shell *sh, int argc, char **argv) {
    (void)sh;
    int symbolic = 0, i = 1;
    if (i < argc && strcmp(argv[i], "-S") == 0) {
        symbolic = 1;
        i++;
    }
    if (i >= argc) {
        mode_t m = current_umask();
        if (symbolic) print_symbolic(m);
        else printf("%04o\n", (unsigned)m);
        return 0;
    }
    const char *arg = argv[i];
    if (isdigit((unsigned char)arg[0])) {
        char *end;
        long v = strtol(arg, &end, 8);
        if (*end || v < 0 || v > 0777) {
            fprintf(stderr, "ember: umask: %s: invalid octal number\n", arg);
            return 1;
        }
        umask((mode_t)v);
        return 0;
    }
    mode_t perm = (~current_umask()) & 0777;
    if (apply_symbolic(arg, &perm) != 0) {
        fprintf(stderr, "ember: umask: %s: invalid symbolic mode\n", arg);
        return 1;
    }
    umask((~perm) & 0777);
    return 0;
}

/* ---- ulimit --------------------------------------------------------------------------- */

typedef struct {
    char flag;
    int resource;
    long scale; /* value shown = limit / scale */
    const char *label;
} Limit;

static const Limit LIMITS[] = {
    {'c', RLIMIT_CORE, 1024, "core file size (kB)"},
    {'d', RLIMIT_DATA, 1024, "data seg size (kB)"},
    {'f', RLIMIT_FSIZE, 1024, "file size (kB)"},
    {'l', RLIMIT_MEMLOCK, 1024, "max locked memory (kB)"},
    {'n', RLIMIT_NOFILE, 1, "open files"},
    {'s', RLIMIT_STACK, 1024, "stack size (kB)"},
    {'t', RLIMIT_CPU, 1, "cpu time (seconds)"},
    {'u', RLIMIT_NPROC, 1, "max user processes"},
    {'v', RLIMIT_AS, 1024, "virtual memory (kB)"},
};
#define NLIMITS (sizeof LIMITS / sizeof LIMITS[0])

static void show_limit(const Limit *l, int hard) {
    struct rlimit rl;
    if (getrlimit(l->resource, &rl) != 0) {
        puts("?");
        return;
    }
    rlim_t v = hard ? rl.rlim_max : rl.rlim_cur;
    if (v == RLIM_INFINITY) puts("unlimited");
    else printf("%llu\n", (unsigned long long)(v / (rlim_t)l->scale));
}

int cmd_ulimit(Shell *sh, int argc, char **argv) {
    (void)sh;
    int hard = 0, soft = 0, all = 0, i = 1;
    const Limit *which = NULL;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "--") == 0) { i++; break; }
        for (const char *c = argv[i] + 1; *c; c++) {
            if (*c == 'H') hard = 1;
            else if (*c == 'S') soft = 1;
            else if (*c == 'a') all = 1;
            else {
                const Limit *found = NULL;
                for (size_t k = 0; k < NLIMITS; k++) {
                    if (LIMITS[k].flag == *c) found = &LIMITS[k];
                }
                if (!found) {
                    fprintf(stderr, "ember: ulimit: -%c: invalid option\n", *c);
                    return 2;
                }
                which = found;
            }
        }
    }
    if (all) {
        for (size_t k = 0; k < NLIMITS; k++) {
            printf("-%c: %-24s ", LIMITS[k].flag, LIMITS[k].label);
            show_limit(&LIMITS[k], hard && !soft);
        }
        return 0;
    }
    if (!which) which = &LIMITS[2]; /* -f is the default */
    if (i >= argc) {
        show_limit(which, hard && !soft);
        return 0;
    }
    rlim_t value;
    if (strcmp(argv[i], "unlimited") == 0) {
        value = RLIM_INFINITY;
    } else {
        char *end;
        errno = 0;
        unsigned long long v = strtoull(argv[i], &end, 10);
        if (*argv[i] == '\0' || *end || errno) {
            fprintf(stderr, "ember: ulimit: %s: invalid number\n", argv[i]);
            return 1;
        }
        value = (rlim_t)(v * (unsigned long long)which->scale);
    }
    struct rlimit rl;
    if (getrlimit(which->resource, &rl) != 0) return 1;
    /* With neither -H nor -S both limits are set; with one, only that one. */
    int set_hard = hard || !soft;
    int set_soft = soft || !hard;
    if (set_hard) rl.rlim_max = value;
    if (set_soft) rl.rlim_cur = value;
    if (!set_soft && rl.rlim_cur > rl.rlim_max) rl.rlim_cur = rl.rlim_max;
    if (setrlimit(which->resource, &rl) != 0) {
        fprintf(stderr, "ember: ulimit: %s\n", strerror(errno));
        return 1;
    }
    return 0;
}
