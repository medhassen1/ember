/* The `test` and `[` builtins, following the POSIX argument-count rules. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "builtins.h"

typedef struct {
    char **argv;
    int argc;
    int pos;
    int error; /* set to 2 on a usage error */
    const char *prog;
} TestCtx;

static int fail_usage(TestCtx *t, const char *msg, const char *arg) {
    if (!t->error) {
        if (arg) fprintf(stderr, "ember: %s: %s: %s\n", t->prog, arg, msg);
        else fprintf(stderr, "ember: %s: %s\n", t->prog, msg);
    }
    t->error = 2;
    return 0;
}

static int is_unary_op(const char *s) {
    return s[0] == '-' && s[1] && !s[2] && strchr("nzefdrwxsLhpSbcugktOG", s[1]) != NULL;
}

static int is_binary_op(const char *s) {
    static const char *const ops[] = {"=", "==", "!=", "<", ">", "-eq", "-ne", "-lt", "-le", "-gt", "-ge", "-nt", "-ot", "-ef"};
    for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++) {
        if (strcmp(ops[i], s) == 0) return 1;
    }
    return 0;
}

static int file_test(char op, const char *path) {
    struct stat st;
    switch (op) {
    case 'e': return stat(path, &st) == 0;
    case 'f': return stat(path, &st) == 0 && S_ISREG(st.st_mode);
    case 'd': return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
    case 'L':
    case 'h': return lstat(path, &st) == 0 && S_ISLNK(st.st_mode);
    case 'p': return stat(path, &st) == 0 && S_ISFIFO(st.st_mode);
    case 'S': return stat(path, &st) == 0 && S_ISSOCK(st.st_mode);
    case 'b': return stat(path, &st) == 0 && S_ISBLK(st.st_mode);
    case 'c': return stat(path, &st) == 0 && S_ISCHR(st.st_mode);
    case 's': return stat(path, &st) == 0 && st.st_size > 0;
    case 'r': return access(path, R_OK) == 0;
    case 'w': return access(path, W_OK) == 0;
    case 'x': return access(path, X_OK) == 0;
    case 'u': return stat(path, &st) == 0 && (st.st_mode & S_ISUID);
    case 'g': return stat(path, &st) == 0 && (st.st_mode & S_ISGID);
    case 'k': return stat(path, &st) == 0 && (st.st_mode & S_ISVTX);
    case 'O': return stat(path, &st) == 0 && st.st_uid == geteuid();
    case 'G': return stat(path, &st) == 0 && st.st_gid == getegid();
    }
    return 0;
}

static int unary(TestCtx *t, const char *op, const char *arg) {
    switch (op[1]) {
    case 'n': return *arg != '\0';
    case 'z': return *arg == '\0';
    case 't': {
        char *end;
        long fd = strtol(arg, &end, 10);
        if (*arg == '\0' || *end != '\0') return fail_usage(t, "integer expression expected", arg);
        return isatty((int)fd);
    }
    default: return file_test(op[1], arg);
    }
}

static int to_long(TestCtx *t, const char *s, long *out) {
    char *end;
    errno = 0;
    *out = strtol(s, &end, 10);
    if (*s == '\0' || *end != '\0' || errno == ERANGE) {
        fail_usage(t, "integer expression expected", s);
        return 0;
    }
    return 1;
}

static int newer(const char *a, const char *b, int older) {
    struct stat sa, sb;
    int ha = stat(a, &sa) == 0, hb = stat(b, &sb) == 0;
    if (!older) return (ha && !hb) || (ha && hb && (sa.st_mtim.tv_sec > sb.st_mtim.tv_sec ||
                                                    (sa.st_mtim.tv_sec == sb.st_mtim.tv_sec && sa.st_mtim.tv_nsec > sb.st_mtim.tv_nsec)));
    return (!ha && hb) || (ha && hb && (sa.st_mtim.tv_sec < sb.st_mtim.tv_sec ||
                                        (sa.st_mtim.tv_sec == sb.st_mtim.tv_sec && sa.st_mtim.tv_nsec < sb.st_mtim.tv_nsec)));
}

static int binary(TestCtx *t, const char *a, const char *op, const char *b) {
    if (strcmp(op, "=") == 0 || strcmp(op, "==") == 0) return strcmp(a, b) == 0;
    if (strcmp(op, "!=") == 0) return strcmp(a, b) != 0;
    if (strcmp(op, "<") == 0) return strcmp(a, b) < 0;
    if (strcmp(op, ">") == 0) return strcmp(a, b) > 0;
    if (strcmp(op, "-nt") == 0) return newer(a, b, 0);
    if (strcmp(op, "-ot") == 0) return newer(a, b, 1);
    if (strcmp(op, "-ef") == 0) {
        struct stat sa, sb;
        return stat(a, &sa) == 0 && stat(b, &sb) == 0 && sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
    }
    long x, y;
    if (!to_long(t, a, &x) || !to_long(t, b, &y)) return 0;
    if (strcmp(op, "-eq") == 0) return x == y;
    if (strcmp(op, "-ne") == 0) return x != y;
    if (strcmp(op, "-lt") == 0) return x < y;
    if (strcmp(op, "-le") == 0) return x <= y;
    if (strcmp(op, "-gt") == 0) return x > y;
    return x >= y; /* -ge */
}

static int parse_or(TestCtx *t);

/* primary := '(' or ')' | unary-op arg | arg binary-op arg | arg */
static int parse_primary(TestCtx *t) {
    if (t->pos >= t->argc) return fail_usage(t, "argument expected", NULL);
    const char *a = t->argv[t->pos];
    if (strcmp(a, "(") == 0) {
        t->pos++;
        int v = parse_or(t);
        if (t->pos >= t->argc || strcmp(t->argv[t->pos], ")") != 0) return fail_usage(t, "missing )", NULL);
        t->pos++;
        return v;
    }
    int left = t->argc - t->pos;
    if (left >= 3 && is_binary_op(t->argv[t->pos + 1]) &&
        !(strcmp(t->argv[t->pos + 1], "-a") == 0 || strcmp(t->argv[t->pos + 1], "-o") == 0)) {
        const char *op = t->argv[t->pos + 1];
        const char *b = t->argv[t->pos + 2];
        t->pos += 3;
        return binary(t, a, op, b);
    }
    if (left >= 2 && is_unary_op(a)) {
        const char *arg = t->argv[t->pos + 1];
        t->pos += 2;
        return unary(t, a, arg);
    }
    t->pos++;
    return *a != '\0';
}

static int parse_not(TestCtx *t) {
    if (t->pos < t->argc && strcmp(t->argv[t->pos], "!") == 0 && t->argc - t->pos > 1) {
        t->pos++;
        return !parse_not(t);
    }
    return parse_primary(t);
}

static int parse_and(TestCtx *t) {
    int v = parse_not(t);
    while (!t->error && t->pos < t->argc && strcmp(t->argv[t->pos], "-a") == 0) {
        t->pos++;
        int r = parse_not(t);
        v = v && r;
    }
    return v;
}

static int parse_or(TestCtx *t) {
    int v = parse_and(t);
    while (!t->error && t->pos < t->argc && strcmp(t->argv[t->pos], "-o") == 0) {
        t->pos++;
        int r = parse_and(t);
        v = v || r;
    }
    return v;
}

static int evaluate(TestCtx *t, char **argv, int argc);

/* The fixed-size rules from POSIX for up to four arguments. */
static int evaluate_small(TestCtx *t, char **argv, int argc) {
    switch (argc) {
    case 0: return 0;
    case 1: return *argv[0] != '\0';
    case 2:
        if (strcmp(argv[0], "!") == 0) return *argv[1] == '\0';
        if (is_unary_op(argv[0])) return unary(t, argv[0], argv[1]);
        return fail_usage(t, "unary operator expected", argv[0]);
    case 3:
        if (is_binary_op(argv[1])) return binary(t, argv[0], argv[1], argv[2]);
        if (strcmp(argv[0], "!") == 0) return !evaluate_small(t, argv + 1, 2);
        if (strcmp(argv[0], "(") == 0 && strcmp(argv[2], ")") == 0) return *argv[1] != '\0';
        break;
    case 4:
        if (strcmp(argv[0], "!") == 0) return !evaluate_small(t, argv + 1, 3);
        if (strcmp(argv[0], "(") == 0 && strcmp(argv[3], ")") == 0) return evaluate_small(t, argv + 1, 2);
        break;
    }
    return -1; /* fall through to the general parser */
}

static int evaluate(TestCtx *t, char **argv, int argc) {
    if (argc <= 4) {
        int v = evaluate_small(t, argv, argc);
        if (v >= 0 || t->error) return v < 0 ? 0 : v;
    }
    t->argv = argv;
    t->argc = argc;
    t->pos = 0;
    int v = parse_or(t);
    if (!t->error && t->pos < t->argc) fail_usage(t, "too many arguments", NULL);
    return v;
}

int cmd_test(Shell *sh, int argc, char **argv) {
    (void)sh;
    TestCtx t = {NULL, 0, 0, 0, argv[0]};
    int n = argc - 1;
    char **args = argv + 1;
    if (strcmp(argv[0], "[") == 0) {
        if (n < 1 || strcmp(args[n - 1], "]") != 0) {
            fprintf(stderr, "ember: [: missing ]\n");
            return 2;
        }
        n--;
    }
    int v = evaluate(&t, args, n);
    if (t.error) return 2;
    return v ? 0 : 1;
}
