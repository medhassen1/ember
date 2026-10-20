/* Builtins that steer control flow: break, continue, return, local, eval. */
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "builtins.h"
#include "exec.h"

/* Parse the optional positive count argument of break/continue/return. */
static int parse_count(const char *cmd, const char *arg, long *out) {
    char *end;
    errno = 0;
    long v = strtol(arg, &end, 10);
    if (*arg == '\0' || *end != '\0' || errno != 0 || v < 1) {
        fprintf(stderr, "ember: %s: %s: bad number\n", cmd, arg);
        return -1;
    }
    *out = v;
    return 0;
}

static int loop_control(Shell *sh, int argc, char **argv, int is_break) {
    long n = 1;
    if (argc > 2) {
        fprintf(stderr, "ember: %s: too many arguments\n", argv[0]);
        return 2;
    }
    if (argc == 2 && parse_count(argv[0], argv[1], &n) < 0) return 2;
    if (sh->loop_depth == 0) {
        fprintf(stderr, "ember: %s: only meaningful in a `for', `while', or `until' loop\n", argv[0]);
        return 0;
    }
    if (n > sh->loop_depth) n = sh->loop_depth;
    if (is_break) sh->brk = (int)n;
    else sh->cont = (int)n;
    return 0;
}

int cmd_break(Shell *sh, int argc, char **argv) {
    return loop_control(sh, argc, argv, 1);
}

int cmd_continue(Shell *sh, int argc, char **argv) {
    return loop_control(sh, argc, argv, 0);
}

int cmd_return(Shell *sh, int argc, char **argv) {
    if (sh->nframes == 0 && sh->source_depth == 0) {
        fprintf(stderr, "ember: return: can only `return' from a function or sourced script\n");
        return 2;
    }
    if (argc > 2) {
        fprintf(stderr, "ember: return: too many arguments\n");
        return 2;
    }
    int status = sh->last_status;
    if (argc == 2) {
        char *end;
        long v = strtol(argv[1], &end, 10);
        if (*argv[1] == '\0' || *end != '\0') {
            fprintf(stderr, "ember: return: %s: numeric argument required\n", argv[1]);
            return 2;
        }
        status = (int)(v & 0xFF);
    }
    sh->returning = 1;
    sh->return_status = status;
    return status;
}

int cmd_local(Shell *sh, int argc, char **argv) {
    if (sh->nframes == 0) {
        fprintf(stderr, "ember: local: can only be used in a function\n");
        return 1;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        const char *eq = strchr(argv[i], '=');
        char *name = eq ? xstrndup(argv[i], (size_t)(eq - argv[i])) : xstrdup(argv[i]);
        int valid = (name[0] == '_' || (name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= 'a' && name[0] <= 'z'));
        for (const char *c = name; valid && *c; c++) {
            valid = *c == '_' || (*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z');
        }
        if (!valid) {
            fprintf(stderr, "ember: local: `%s': not a valid identifier\n", argv[i]);
            status = 1;
        } else {
            shell_local_declare(sh, name);
            if (eq) shell_set(sh, name, eq + 1);
            else shell_unset(sh, name);
        }
        xfree(name);
    }
    return status;
}

int cmd_eval(Shell *sh, int argc, char **argv) {
    if (argc < 2) return 0;
    Str src;
    str_init(&src);
    for (int i = 1; i < argc; i++) {
        if (i > 1) str_putc(&src, ' ');
        str_puts(&src, argv[i]);
    }
    int status = exec_string(sh, src.data);
    str_free(&src);
    return status;
}
