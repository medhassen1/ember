#include <errno.h>
#include <fcntl.h>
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

static void on_sigwinch(int sig) {
    (void)sig;
    lineedit_winch = 1;
}

static void install_interactive_signals(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = on_sigint;
    sigaction(SIGINT, &sa, NULL);
    sa.sa_handler = on_sigwinch;
    sigaction(SIGWINCH, &sa, NULL);
    signal(SIGQUIT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
}

/* Take charge of the terminal: become a process group leader and own the
 * foreground. Leaves job control off when there is no controlling terminal. */
static void init_job_control(Shell *sh) {
    int fd = open("/dev/tty", O_RDWR | O_CLOEXEC);
    if (fd < 0) return;
    int tty = fcntl(fd, F_DUPFD_CLOEXEC, 10);
    close(fd);
    if (tty < 0) return;
    while (tcgetpgrp(tty) != getpgrp()) kill(-getpgrp(), SIGTTIN);
    install_interactive_signals();
    if (setpgid(0, 0) < 0 && errno != EPERM) {
        close(tty);
        return;
    }
    sh->shell_pgid = getpid();
    if (tcsetpgrp(tty, sh->shell_pgid) < 0 || tcgetattr(tty, &sh->shell_tmodes) < 0) {
        close(tty);
        return;
    }
    sh->tty = tty;
    sh->jc = 1;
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
    init_job_control(sh);
    load_rc(sh);
    while (!sh->exiting) {
        exec_reap_background(sh);
        char *prompt = build_prompt(sh);
        char *line = lineedit_read(sh, prompt);
        xfree(prompt);
        sh->cmd_seq++;
        if (!line) {
            if (jobs_warn_before_exit(sh)) continue;
            break;
        }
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
    jobs_hangup(sh);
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
