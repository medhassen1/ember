#include "builtins.h"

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
