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
