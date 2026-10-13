#include "builtins.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "exec.h"
#include "parser.h"

static int err(const char *cmd, const char *msg) {
    fprintf(stderr, "ember: %s: %s\n", cmd, msg);
    return 1;
}

static int bi_true(Shell *sh, int argc, char **argv) {
    (void)sh; (void)argc; (void)argv;
    return 0;
}

static int bi_false(Shell *sh, int argc, char **argv) {
    (void)sh; (void)argc; (void)argv;
    return 1;
}

static int bi_pwd(Shell *sh, int argc, char **argv) {
    (void)argc; (void)argv;
    char buf[PATH_MAX];
    if (getcwd(buf, sizeof buf)) {
        puts(buf);
        return 0;
    }
    const char *pwd = shell_get(sh, "PWD");
    if (pwd) {
        puts(pwd);
        return 0;
    }
    return err("pwd", strerror(errno));
}

static int bi_echo(Shell *sh, int argc, char **argv) {
    (void)sh;
    int i = 1, newline = 1, escapes = 0;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        const char *f = argv[i] + 1;
        int ok = 1;
        for (; *f; f++) {
            if (*f != 'n' && *f != 'e' && *f != 'E') ok = 0;
        }
        if (!ok) break;
        for (f = argv[i] + 1; *f; f++) {
            if (*f == 'n') newline = 0;
            else if (*f == 'e') escapes = 1;
            else escapes = 0;
        }
    }
    for (; i < argc; i++) {
        const char *s = argv[i];
        if (!escapes) {
            fputs(s, stdout);
        } else {
            for (; *s; s++) {
                if (*s != '\\' || !s[1]) { putchar(*s); continue; }
                s++;
                switch (*s) {
                case 'n': putchar('\n'); break;
                case 't': putchar('\t'); break;
                case '\\': putchar('\\'); break;
                case 'c': return 0; /* stop output, no newline */
                default: putchar('\\'); putchar(*s);
                }
            }
        }
        if (i + 1 < argc) putchar(' ');
    }
    if (newline) putchar('\n');
    return 0;
}

static int bi_cd(Shell *sh, int argc, char **argv) {
    const char *target;
    int print = 0;
    if (argc > 2) return err("cd", "too many arguments");
    if (argc == 1) {
        target = shell_get(sh, "HOME");
        if (!target || !*target) return err("cd", "HOME not set");
    } else if (strcmp(argv[1], "-") == 0) {
        target = shell_get(sh, "OLDPWD");
        if (!target || !*target) return err("cd", "OLDPWD not set");
        print = 1;
    } else {
        target = argv[1];
    }
    char *old = xstrdup(shell_get(sh, "PWD") ? shell_get(sh, "PWD") : "");
    char *dest = xstrdup(target);
    if (chdir(dest) != 0) {
        fprintf(stderr, "ember: cd: %s: %s\n", dest, strerror(errno));
        xfree(old);
        xfree(dest);
        return 1;
    }
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof cwd)) shell_set(sh, "PWD", cwd);
    shell_set(sh, "OLDPWD", old);
    shell_export(sh, "PWD");
    shell_export(sh, "OLDPWD");
    if (print && getcwd(cwd, sizeof cwd)) puts(cwd);
    xfree(old);
    xfree(dest);
    return 0;
}

static int valid_name(const char *s) {
    if (!(isalpha((unsigned char)s[0]) || s[0] == '_')) return 0;
    for (size_t i = 1; s[i]; i++) {
        if (!(isalnum((unsigned char)s[i]) || s[i] == '_')) return 0;
    }
    return 1;
}

static void print_quoted(const char *v) {
    putchar('"');
    for (; *v; v++) {
        if (*v == '"' || *v == '\\' || *v == '$' || *v == '`') putchar('\\');
        putchar(*v);
    }
    putchar('"');
}

static int bi_export(Shell *sh, int argc, char **argv) {
    if (argc == 1) {
        for (size_t i = 0; i < shell_var_count(sh); i++) {
            const Var *v = shell_var_at(sh, i);
            if (!v->exported) continue;
            printf("export %s=", v->name);
            print_quoted(v->value);
            putchar('\n');
        }
        return 0;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        char *eq = strchr(argv[i], '=');
        char *name = eq ? xstrndup(argv[i], (size_t)(eq - argv[i])) : xstrdup(argv[i]);
        if (!valid_name(name)) {
            fprintf(stderr, "ember: export: `%s': not a valid identifier\n", argv[i]);
            status = 1;
        } else {
            if (eq) shell_set(sh, name, eq + 1);
            shell_export(sh, name);
        }
        xfree(name);
    }
    return status;
}

static int bi_unset(Shell *sh, int argc, char **argv) {
    int status = 0;
    for (int i = 1; i < argc; i++) {
        if (!valid_name(argv[i])) {
            fprintf(stderr, "ember: unset: `%s': not a valid identifier\n", argv[i]);
            status = 1;
            continue;
        }
        shell_unset(sh, argv[i]);
    }
    return status;
}

static int bi_env(Shell *sh, int argc, char **argv) {
    (void)argc; (void)argv;
    for (size_t i = 0; i < shell_var_count(sh); i++) {
        const Var *v = shell_var_at(sh, i);
        if (v->exported) printf("%s=%s\n", v->name, v->value);
    }
    return 0;
}

static int bi_exit(Shell *sh, int argc, char **argv) {
    int code = sh->last_status;
    if (argc > 2) {
        fputs("ember: exit: too many arguments\n", stderr);
        return 1;
    }
    if (argc == 2) {
        char *end;
        errno = 0;
        long v = strtol(argv[1], &end, 10);
        if (errno || *end || end == argv[1]) {
            fprintf(stderr, "ember: exit: %s: numeric argument required\n", argv[1]);
            code = 2;
        } else {
            code = (int)(v & 0xff);
        }
    }
    sh->exiting = 1;
    sh->exit_code = code;
    return code;
}

static int bi_colon(Shell *sh, int argc, char **argv) {
    (void)sh; (void)argc; (void)argv;
    return 0;
}

static int bi_source(Shell *sh, int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "ember: %s: filename argument required\n", argv[0]);
        return 2;
    }
    char *path = argv[1];
    char *found = NULL;
    if (!strchr(path, '/')) {
        found = find_in_path(sh, path);
        if (found) path = found;
    }
    Vec saved;
    vec_init(&saved);
    int had_args = argc > 2;
    if (had_args) {
        for (size_t i = 0; i < sh->params.len; i++) vec_push(&saved, xstrdup(sh->params.items[i]));
        shell_set_params(sh, argv + 2, (size_t)(argc - 2));
    }
    int status = exec_file(sh, path);
    if (had_args) shell_set_params(sh, (char *const *)saved.items, saved.len);
    vec_free_all(&saved);
    xfree(found);
    return status;
}

static int bi_alias(Shell *sh, int argc, char **argv) {
    if (argc == 1) {
        for (size_t i = 0; i < sh->naliases; i++) {
            printf("alias %s=", sh->aliases[i].name);
            print_quoted(sh->aliases[i].value);
            putchar('\n');
        }
        return 0;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        char *eq = strchr(argv[i], '=');
        if (eq) {
            char *name = xstrndup(argv[i], (size_t)(eq - argv[i]));
            if (*name == '\0' || strpbrk(name, " \t/$`\"'|&;<>()")) {
                fprintf(stderr, "ember: alias: `%s': invalid alias name\n", name);
                status = 1;
            } else {
                shell_alias_set(sh, name, eq + 1);
            }
            xfree(name);
        } else {
            const char *v = shell_alias_get(sh, argv[i]);
            if (v) {
                printf("alias %s=", argv[i]);
                print_quoted(v);
                putchar('\n');
            } else {
                fprintf(stderr, "ember: alias: %s: not found\n", argv[i]);
                status = 1;
            }
        }
    }
    return status;
}

static int bi_unalias(Shell *sh, int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "-a") == 0) {
        while (sh->naliases) shell_alias_unset(sh, sh->aliases[0].name);
        return 0;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) {
        if (!shell_alias_unset(sh, argv[i])) {
            fprintf(stderr, "ember: unalias: %s: not found\n", argv[i]);
            status = 1;
        }
    }
    return status;
}

static int bi_history(Shell *sh, int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "-c") == 0) {
        history_clear(&sh->history);
        return 0;
    }
    size_t n = history_len(&sh->history), start = 0;
    if (argc > 1) {
        long want = atol(argv[1]);
        if (want > 0 && (size_t)want < n) start = n - (size_t)want;
    }
    for (size_t i = start; i < n; i++) {
        printf("%5lu  %s\n", history_number(&sh->history, i), history_get(&sh->history, i));
    }
    return 0;
}

static int bi_set(Shell *sh, int argc, char **argv) {
    if (argc == 1) {
        for (size_t i = 0; i < shell_var_count(sh); i++) {
            const Var *v = shell_var_at(sh, i);
            printf("%s=", v->name);
            print_quoted(v->value);
            putchar('\n');
        }
        return 0;
    }
    int i = 1;
    /* Option flags such as -e or -x are accepted and ignored for now. */
    while (i < argc && argv[i][0] == '-' && argv[i][1] && strcmp(argv[i], "--") != 0) i++;
    if (i < argc && strcmp(argv[i], "--") == 0) i++;
    if (i > 1 || (argc > 1 && strcmp(argv[1], "--") == 0)) {
        if (i < argc || strcmp(argv[argc - 1], "--") == 0 || argc == i) {
            shell_set_params(sh, argv + i, (size_t)(argc - i));
        }
    } else {
        shell_set_params(sh, argv + 1, (size_t)(argc - 1));
    }
    return 0;
}
