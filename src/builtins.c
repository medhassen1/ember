#include "builtins.h"
#include "trap.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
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

void print_quoted(const char *v) {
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
            if (!v->isset) continue;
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
    int status = 0, functions = 0, i = 1;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "-f") == 0) functions = 1;
        else if (strcmp(argv[i], "-v") == 0) functions = 0;
        else if (strcmp(argv[i], "--") == 0) { i++; break; }
        else {
            fprintf(stderr, "ember: unset: %s: invalid option\n", argv[i]);
            return 2;
        }
    }
    for (; i < argc; i++) {
        if (functions) {
            shell_func_unset(sh, argv[i]);
            continue;
        }
        if (!valid_name(argv[i])) {
            fprintf(stderr, "ember: unset: `%s': not a valid identifier\n", argv[i]);
            status = 1;
            continue;
        }
        if (shell_is_readonly(sh, argv[i])) {
            fprintf(stderr, "ember: unset: %s: readonly variable\n", argv[i]);
            status = 1;
            continue;
        }
        shell_unset(sh, argv[i]);
    }
    return status;
}

static int bi_readonly(Shell *sh, int argc, char **argv) {
    int i = 1;
    if (i < argc && strcmp(argv[i], "-p") == 0) i++;
    if (i >= argc) {
        for (size_t k = 0; k < shell_var_count(sh); k++) {
            const Var *v = shell_var_at(sh, k);
            if (!v->readonly) continue;
            if (!v->isset) {
                printf("readonly %s\n", v->name);
                continue;
            }
            printf("readonly %s=", v->name);
            print_quoted(v->value);
            putchar('\n');
        }
        return 0;
    }
    int status = 0;
    for (; i < argc; i++) {
        char *eq = strchr(argv[i], '=');
        char *name = eq ? xstrndup(argv[i], (size_t)(eq - argv[i])) : xstrdup(argv[i]);
        if (!valid_name(name)) {
            fprintf(stderr, "ember: readonly: `%s': not a valid identifier\n", argv[i]);
            status = 1;
        } else {
            if (eq) shell_set(sh, name, eq + 1);
            if (!sh->expand_error) shell_set_readonly(sh, name);
        }
        xfree(name);
    }
    return status;
}

static int bi_env(Shell *sh, int argc, char **argv) {
    (void)argc; (void)argv;
    for (size_t i = 0; i < shell_var_count(sh); i++) {
        const Var *v = shell_var_at(sh, i);
        if (!v->isset) continue;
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
    if (jobs_warn_before_exit(sh)) return 1;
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


/* Read one line from fd 0 a byte at a time so nothing past the newline is consumed. */
static int bi_read(Shell *sh, int argc, char **argv) {
    int raw = 0, i = 1;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "-r") == 0) raw = 1;
        else if (strcmp(argv[i], "--") == 0) { i++; break; }
        else {
            fprintf(stderr, "ember: read: %s: invalid option\n", argv[i]);
            return 2;
        }
    }
    Str line;
    str_init(&line);
    int got_newline = 0;
    char c;
    ssize_t n;
    while ((n = read(STDIN_FILENO, &c, 1)) == 1) {
        if (c == '\n') { got_newline = 1; break; }
        if (c == '\\' && !raw) {
            if (read(STDIN_FILENO, &c, 1) != 1) break;
            if (c == '\n') continue; /* line continuation */
        }
        str_putc(&line, c);
    }
    const char *ifs = shell_get(sh, "IFS");
    if (!ifs) ifs = " \t\n";
    int nvars = argc - i;
    const char *names[1] = {"REPLY"};
    char **vars = nvars > 0 ? argv + i : (char **)names;
    if (nvars == 0) nvars = 1;
    const char *p = line.data;
    for (int v = 0; v < nvars; v++) {
        while (*p && strchr(ifs, *p) && strchr(" \t\n", *p)) p++;
        if (v == nvars - 1) {
            /* the last variable takes the rest of the line, minus trailing blanks */
            size_t len = strlen(p);
            while (len > 0 && strchr(ifs, p[len - 1]) && strchr(" \t\n", p[len - 1])) len--;
            char *val = xstrndup(p, len);
            shell_set(sh, vars[v], val);
            xfree(val);
            p += strlen(p);
        } else {
            size_t len = 0;
            while (p[len] && !strchr(ifs, p[len])) len++;
            char *val = xstrndup(p, len);
            shell_set(sh, vars[v], val);
            xfree(val);
            p += len;
            if (*p) p++;
        }
    }
    str_free(&line);
    return got_newline ? 0 : 1;
}

static int bi_shift(Shell *sh, int argc, char **argv) {
    long n = 1;
    if (argc > 2) {
        fputs("ember: shift: too many arguments\n", stderr);
        return 1;
    }
    if (argc == 2) {
        char *end;
        n = strtol(argv[1], &end, 10);
        if (*end || n < 0) {
            fprintf(stderr, "ember: shift: %s: numeric argument required\n", argv[1]);
            return 1;
        }
    }
    if ((size_t)n > sh->params.len) {
        fputs("ember: shift: shift count out of range\n", stderr);
        return 1;
    }
    for (long i = 0; i < n; i++) {
        xfree(sh->params.items[0]);
        vec_remove(&sh->params, 0);
    }
    return 0;
}

static int bi_type(Shell *sh, int argc, char **argv) {
    int status = 0;
    for (int i = 1; i < argc; i++) {
        const char *alias = shell_alias_get(sh, argv[i]);
        if (alias) {
            printf("%s is aliased to `%s'\n", argv[i], alias);
            continue;
        }
        if (shell_func_get(sh, argv[i])) {
            printf("%s is a function\n", argv[i]);
            continue;
        }
        if (builtin_find(argv[i])) {
            printf("%s is a shell builtin\n", argv[i]);
            continue;
        }
        char *path = find_in_path(sh, argv[i]);
        if (path) {
            printf("%s is %s\n", argv[i], path);
            xfree(path);
        } else {
            fprintf(stderr, "ember: type: %s: not found\n", argv[i]);
            status = 1;
        }
    }
    return status;
}

static int bi_help(Shell *sh, int argc, char **argv) {
    (void)sh; (void)argc; (void)argv;
    size_t n;
    const Builtin *t = builtin_table(&n);
    for (size_t i = 0; i < n; i++) printf("%-8s %s\n", t[i].name, t[i].summary);
    return 0;
}

static const Builtin g_builtins[] = {
    {":", bi_colon, "do nothing, successfully"},
    {".", bi_source, "run a file in the current shell"},
    {"break", cmd_break, "leave a loop"},
    {"command", cmd_command, "run a command or describe how it resolves"},
    {"continue", cmd_continue, "start the next loop iteration"},
    {"eval", cmd_eval, "run arguments as a command"},
    {"local", cmd_local, "make variables local to a function"},
    {"return", cmd_return, "return from a function or sourced file"},
    {"[", cmd_test, "evaluate a conditional expression"},
    {"alias", bi_alias, "define or show aliases"},
    {"bg", cmd_bg, "resume a stopped job in the background"},
    {"cd", bi_cd, "change directory"},
    {"echo", bi_echo, "print arguments"},
    {"env", bi_env, "print the exported environment"},
    {"exit", bi_exit, "leave the shell"},
    {"exec", cmd_exec_placeholder, "replace the shell or apply redirections permanently"},
    {"export", bi_export, "mark variables for export"},
    {"disown", cmd_disown, "forget jobs"},
    {"false", bi_false, "fail"},
    {"fg", cmd_fg, "bring a job to the foreground"},
    {"getopts", cmd_getopts, "parse option arguments"},
    {"help", bi_help, "list builtins"},
    {"history", bi_history, "show command history"},
    {"jobs", cmd_jobs, "list jobs"},
    {"kill", cmd_kill, "send a signal to a process or job"},
    {"printf", cmd_printf, "format and print data"},
    {"pwd", bi_pwd, "print the working directory"},
    {"shift", bi_shift, "drop positional parameters"},
    {"read", bi_read, "read a line into variables"},
    {"readonly", bi_readonly, "mark variables as read-only"},
    {"set", cmd_set, "set options and positional parameters"},
    {"source", bi_source, "run a file in the current shell"},
    {"test", cmd_test, "evaluate a conditional expression"},
    {"trap", cmd_trap, "run commands when signals arrive"},
    {"true", bi_true, "succeed"},
    {"type", bi_type, "describe how a name would be run"},
    {"ulimit", cmd_ulimit, "show or set resource limits"},
    {"umask", cmd_umask, "show or set the file creation mask"},
    {"unalias", bi_unalias, "remove aliases"},
    {"unset", bi_unset, "remove variables"},
    {"wait", cmd_wait, "wait for background jobs"},
};

const Builtin *builtin_table(size_t *count) {
    *count = sizeof g_builtins / sizeof g_builtins[0];
    return g_builtins;
}

int builtin_is_special(const char *name) {
    static const char *const special[] = {":", ".", "break", "continue", "eval", "exec", "exit", "export",
                                          "readonly", "return", "set", "shift", "source", "trap", "unset"};
    for (size_t i = 0; i < sizeof special / sizeof special[0]; i++) {
        if (strcmp(special[i], name) == 0) return 1;
    }
    return 0;
}

const Builtin *builtin_find(const char *name) {
    size_t n;
    const Builtin *t = builtin_table(&n);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(t[i].name, name) == 0) return &t[i];
    }
    return NULL;
}

int builtin_run(const Builtin *b, Shell *sh, int argc, char **argv) {
    int status = b->fn(sh, argc, argv);
    fflush(stdout);
    return status;
}
