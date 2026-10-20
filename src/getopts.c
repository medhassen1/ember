/* The getopts builtin (POSIX). State lives in OPTIND, OPTARG and sh->optind_sub. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "builtins.h"

static char g_last_written[24]; /* what we last stored in OPTIND, to notice a user reset */

static void store_optind(Shell *sh, long v) {
    snprintf(g_last_written, sizeof g_last_written, "%ld", v);
    shell_set(sh, "OPTIND", g_last_written);
}

static int done(Shell *sh, const char *var, long optind) {
    store_optind(sh, optind);
    sh->optind_sub = 0;
    shell_set(sh, var, "?");
    return 1;
}

int cmd_getopts(Shell *sh, int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "ember: getopts: usage: getopts optstring name [arg ...]\n");
        return 2;
    }
    const char *spec = argv[1];
    const char *var = argv[2];
    int silent = spec[0] == ':';
    if (silent) spec++;

    char **args;
    size_t nargs;
    if (argc > 3) {
        args = argv + 3;
        nargs = (size_t)(argc - 3);
    } else {
        args = (char **)sh->params.items;
        nargs = sh->params.len;
    }

    const char *cur = shell_get(sh, "OPTIND");
    long optind = cur ? strtol(cur, NULL, 10) : 1;
    if (optind < 1) optind = 1;
    if (!cur || strcmp(cur, g_last_written) != 0) sh->optind_sub = 0; /* script reset OPTIND */

    shell_unset(sh, "OPTARG");
    if ((size_t)optind > nargs) return done(sh, var, optind);
    const char *word = args[optind - 1];
    if (sh->optind_sub == 0) {
        if (strcmp(word, "--") == 0) return done(sh, var, optind + 1);
        if (word[0] != '-' || word[1] == '\0') return done(sh, var, optind);
        sh->optind_sub = 1;
    }
    char opt = word[sh->optind_sub++];
    int last_in_word = word[sh->optind_sub] == '\0';
    const char *found = opt == ':' ? NULL : strchr(spec, opt);
    char optstr[2] = {opt, '\0'};

    long next = optind;
    if (last_in_word) {
        next = optind + 1;
        sh->optind_sub = 0;
    }

    if (!found) {
        if (silent) {
            shell_set(sh, "OPTARG", optstr);
        } else {
            fprintf(stderr, "ember: illegal option -- %c\n", opt);
        }
        shell_set(sh, var, "?");
        store_optind(sh, next);
        return 0;
    }
    if (found[1] == ':') { /* option takes an argument */
        const char *value = NULL;
        if (!last_in_word) {
            value = word + sh->optind_sub;
            next = optind + 1;
            sh->optind_sub = 0;
        } else if ((size_t)next <= nargs) {
            value = args[next - 1];
            next++;
        }
        if (!value) {
            sh->optind_sub = 0;
            if (silent) {
                shell_set(sh, "OPTARG", optstr);
                shell_set(sh, var, ":");
            } else {
                fprintf(stderr, "ember: option requires an argument -- %c\n", opt);
                shell_set(sh, var, "?");
            }
            store_optind(sh, next);
            return 0;
        }
        shell_set(sh, "OPTARG", value);
    }
    shell_set(sh, var, optstr);
    store_optind(sh, next);
    return 0;
}
