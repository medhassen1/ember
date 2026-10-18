#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "exec.h"
#include "lineedit.h"
#include "shell.h"

extern char **environ;

#define EMBER_VERSION "0.1.0"

static void usage(FILE *out) {
    fputs("usage: ember [-c command [name [args...]]] [script [args...]]\n"
          "       ember --version | --help\n",
          out);
}

static void on_sigint(int sig) {
    (void)sig; /* only here so the shell survives Ctrl-C while a child runs */
}

static void install_interactive_signals(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    signal(SIGTSTP, SIG_IGN); /* real job control arrives on day 2 */
    signal(SIGQUIT, SIG_IGN);
}

/* "ember:~/src$ " or "ember[1]:/tmp# " after a failing command. */
static char *build_prompt(const Shell *sh) {
    const char *pwd = shell_get(sh, "PWD");
    const char *home = shell_get(sh, "HOME");
    char cwd[PATH_MAX];
    if (!pwd && getcwd(cwd, sizeof cwd)) pwd = cwd;
    Str p;
    str_init(&p);
    str_puts(&p, "ember");
    if (sh->last_status != 0) str_printf(&p, "[%d]", sh->last_status);
    str_putc(&p, ':');
    if (pwd && home && *home && strncmp(pwd, home, strlen(home)) == 0 &&
        (pwd[strlen(home)] == '\0' || pwd[strlen(home)] == '/')) {
        str_putc(&p, '~');
        str_puts(&p, pwd + strlen(home));
    } else {
        str_puts(&p, pwd ? pwd : "?");
    }
    str_puts(&p, geteuid() == 0 ? "# " : "$ ");
    char *out = str_take(&p);
    str_free(&p);
    return out;
}

static void load_rc(Shell *sh) {
    const char *home = shell_get(sh, "HOME");
    if (!home) return;
    Str path;
    str_init(&path);
    str_printf(&path, "%s/.emberrc", home);
    if (access(path.data, R_OK) == 0) exec_file(sh, path.data);
    str_free(&path);
}

static int run_interactive(Shell *sh) {
    install_interactive_signals();
    load_rc(sh);
    while (!sh->exiting) {
        exec_reap_background(sh);
        char *prompt = build_prompt(sh);
        char *line = lineedit_read(sh, prompt);
        xfree(prompt);
        if (!line) break;
        Str src;
        str_init(&src);
        str_puts(&src, line);
        xfree(line);
        while (source_needs_more(src.data)) {
            char *more = lineedit_read(sh, "> ");
            if (!more) break;
            str_putc(&src, '\n');
            str_puts(&src, more);
            xfree(more);
        }
        history_add(&sh->history, src.data);
        if (src.len > 0) exec_string(sh, src.data);
        str_free(&src);
    }
    return sh->exiting ? sh->exit_code : sh->last_status;
}

static int run_stdin(Shell *sh) {
    Str text;
    str_init(&text);
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, stdin)) > 0) str_putn(&text, buf, n);
    exec_string(sh, text.data);
    str_free(&text);
    return sh->exiting ? sh->exit_code : sh->last_status;
}

int main(int argc, char **argv) {
    Shell sh;
    shell_init(&sh, environ, argv[0]);
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof cwd)) {
        shell_set(&sh, "PWD", cwd);
        shell_export(&sh, "PWD");
    }
    int status = 0;

    if (argc >= 2 && (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-V") == 0)) {
        puts("ember " EMBER_VERSION);
    } else if (argc >= 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        usage(stdout);
    } else if (argc >= 2 && strcmp(argv[1], "-c") == 0) {
        if (argc < 3) {
            fputs("ember: -c: option requires an argument\n", stderr);
            usage(stderr);
            status = 2;
        } else {
            if (argc > 3) {
                xfree(sh.name);
                sh.name = xstrdup(argv[3]);
                shell_set_params(&sh, argv + 4, (size_t)(argc - 4));
            }
            status = exec_string(&sh, argv[2]);
            if (sh.exiting) status = sh.exit_code;
        }
    } else if (argc >= 2 && argv[1][0] == '-' && argv[1][1] != '\0') {
        fprintf(stderr, "ember: %s: invalid option\n", argv[1]);
        usage(stderr);
        status = 2;
    } else if (argc >= 2) {
        xfree(sh.name);
        sh.name = xstrdup(argv[1]);
        shell_set_params(&sh, argv + 2, (size_t)(argc - 2));
        status = exec_file(&sh, argv[1]);
        if (sh.exiting) status = sh.exit_code;
    } else if (isatty(STDIN_FILENO)) {
        sh.interactive = 1;
        status = run_interactive(&sh);
    } else {
        status = run_stdin(&sh);
    }

    fflush(NULL);
    shell_free(&sh);
    return status;
}
