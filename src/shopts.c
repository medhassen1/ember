/* Shell options and the `set` builtin. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "builtins.h"

typedef struct {
    char flag; /* single-letter form, 0 if there is none */
    const char *name;
    size_t offset;
} OptDef;

static const OptDef OPTS[] = {
    {'a', "allexport", offsetof(Shell, opt_allexport)},
    {'C', "noclobber", offsetof(Shell, opt_noclobber)},
    {'e', "errexit", offsetof(Shell, opt_errexit)},
    {'f', "noglob", offsetof(Shell, noglob)},
    {'n', "noexec", offsetof(Shell, opt_noexec)},
    {0, "pipefail", offsetof(Shell, opt_pipefail)},
    {'u', "nounset", offsetof(Shell, opt_nounset)},
    {'x', "xtrace", offsetof(Shell, opt_xtrace)},
};
#define NOPTS (sizeof OPTS / sizeof OPTS[0])

static int *slot(Shell *sh, const OptDef *o) {
    return (int *)((char *)sh + o->offset);
}

static const OptDef *find_flag(char flag) {
    for (size_t i = 0; i < NOPTS; i++) {
        if (OPTS[i].flag == flag) return &OPTS[i];
    }
    return NULL;
}

static const OptDef *find_name(const char *name) {
    for (size_t i = 0; i < NOPTS; i++) {
        if (strcmp(OPTS[i].name, name) == 0) return &OPTS[i];
    }
    return NULL;
}

void shell_option_flags(const Shell *sh, char *buf, size_t size) {
    size_t n = 0;
    for (size_t i = 0; i < NOPTS && n + 1 < size; i++) {
        if (OPTS[i].flag && *(const int *)((const char *)sh + OPTS[i].offset)) buf[n++] = OPTS[i].flag;
    }
    if (sh->interactive && n + 1 < size) buf[n++] = 'i';
    buf[n] = '\0';
}

static void print_options(Shell *sh, int as_commands) {
    for (size_t i = 0; i < NOPTS; i++) {
        int on = *slot(sh, &OPTS[i]);
        if (as_commands) printf("set %co %s\n", on ? '-' : '+', OPTS[i].name);
        else printf("%-10s %s\n", OPTS[i].name, on ? "on" : "off");
    }
}

int cmd_set(Shell *sh, int argc, char **argv) {
    if (argc == 1) {
        for (size_t i = 0; i < shell_var_count(sh); i++) {
            const Var *v = shell_var_at(sh, i);
            if (!v->isset) continue;
            printf("%s=", v->name);
            print_quoted(v->value);
            putchar('\n');
        }
        return 0;
    }
    int i = 1;
    while (i < argc) {
        const char *a = argv[i];
        if (strcmp(a, "--") == 0) {
            i++;
            shell_set_params(sh, argv + i, (size_t)(argc - i));
            return 0;
        }
        if (strcmp(a, "-") == 0) { /* `set -` turns off -x and -v */
            sh->opt_xtrace = 0;
            i++;
            break;
        }
        if ((a[0] != '-' && a[0] != '+') || a[1] == '\0') break;
        int on = a[0] == '-';
        for (const char *c = a + 1; *c; c++) {
            if (*c == 'o') {
                if (i + 1 >= argc || argv[i + 1][0] == '-' || argv[i + 1][0] == '+') {
                    print_options(sh, !on);
                    continue;
                }
                const OptDef *o = find_name(argv[++i]);
                if (!o) {
                    fprintf(stderr, "ember: set: %s: invalid option name\n", argv[i]);
                    return 2;
                }
                *slot(sh, o) = on;
            } else {
                const OptDef *o = find_flag(*c);
                if (!o) {
                    fprintf(stderr, "ember: set: %c%c: invalid option\n", a[0], *c);
                    return 2;
                }
                *slot(sh, o) = on;
            }
        }
        i++;
    }
    if (i < argc) shell_set_params(sh, argv + i, (size_t)(argc - i));
    return 0;
}
