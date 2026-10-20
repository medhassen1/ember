#include "trap.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "exec.h"
#include "signals.h"

#define MAX_TRAP 64

volatile sig_atomic_t trap_pending;
static volatile sig_atomic_t g_arrived[MAX_TRAP + 1];
static struct sigaction g_saved[MAX_TRAP + 1];
static int g_have_saved[MAX_TRAP + 1];
static int g_running;

static void on_trapped_signal(int sig) {
    if (sig > 0 && sig <= MAX_TRAP) g_arrived[sig] = 1;
    trap_pending = 1;
}

static int is_uint(const char *s) {
    if (!*s) return 0;
    for (; *s; s++) {
        if (!isdigit((unsigned char)*s)) return 0;
    }
    return 1;
}

/* "EXIT", "0", "INT", "SIGINT" or "2" -> number; -1 if invalid. */
static int parse_signal(const char *spec) {
    if (strcmp(spec, "EXIT") == 0 || strcmp(spec, "0") == 0) return 0;
    int sig = signal_from_name(spec);
    return sig > MAX_TRAP ? -1 : sig;
}

static void print_quoted_action(const char *s) {
    putchar('\'');
    for (; *s; s++) {
        if (*s == '\'') fputs("'\\''", stdout);
        else putchar(*s);
    }
    putchar('\'');
}

static void list_traps(Shell *sh) {
    for (int sig = 0; sig <= MAX_TRAP; sig++) {
        if (!sh->traps[sig]) continue;
        const char *name = sig == 0 ? "EXIT" : signal_name(sig);
        printf("trap -- ");
        print_quoted_action(sh->traps[sig]);
        printf(" %s\n", name ? name : "?");
    }
}

static int set_trap(Shell *sh, int sig, const char *action) {
    xfree(sh->traps[sig]);
    sh->traps[sig] = NULL;
    if (sig == 0) {
        if (action) sh->traps[0] = xstrdup(action);
        return 0;
    }
    if (sig == SIGKILL || sig == SIGSTOP) {
        fprintf(stderr, "ember: trap: %s cannot be trapped\n", signal_name(sig));
        return 1;
    }
    if (action == NULL) { /* back to the disposition the shell started with */
        if (g_have_saved[sig]) {
            sigaction(sig, &g_saved[sig], NULL);
            g_have_saved[sig] = 0;
        } else {
            signal(sig, SIG_DFL);
        }
        return 0;
    }
    sh->traps[sig] = xstrdup(action);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = *action ? on_trapped_signal : SIG_IGN;
    struct sigaction prev;
    if (sigaction(sig, &sa, &prev) == 0 && !g_have_saved[sig]) {
        g_saved[sig] = prev;
        g_have_saved[sig] = 1;
    }
    return 0;
}

int cmd_trap(Shell *sh, int argc, char **argv) {
    int i = 1;
    if (i < argc && strcmp(argv[i], "--") == 0) i++;
    if (i >= argc || strcmp(argv[i], "-p") == 0) {
        list_traps(sh);
        return 0;
    }
    const char *action = NULL;
    int reset = 0;
    if (is_uint(argv[i])) {
        reset = 1; /* trap 2 3: every operand is a signal */
    } else {
        action = argv[i++];
        if (strcmp(action, "-") == 0) reset = 1;
        if (i >= argc) {
            fprintf(stderr, "ember: trap: usage: trap [action] signal...\n");
            return 2;
        }
    }
    int status = 0;
    for (; i < argc; i++) {
        int sig = parse_signal(argv[i]);
        if (sig < 0) {
            fprintf(stderr, "ember: trap: %s: invalid signal specification\n", argv[i]);
            status = 1;
            continue;
        }
        if (set_trap(sh, sig, reset ? NULL : action) != 0) status = 1;
    }
    return status;
}

void trap_run_pending(Shell *sh) {
    if (g_running) return;
    trap_pending = 0;
    g_running = 1;
    for (int sig = 1; sig <= MAX_TRAP; sig++) {
        if (!g_arrived[sig]) continue;
        g_arrived[sig] = 0;
        if (!sh->traps[sig] || !*sh->traps[sig]) continue;
        char *cmd = xstrdup(sh->traps[sig]);
        int saved = sh->last_status;
        exec_string(sh, cmd);
        if (!sh->exiting) sh->last_status = saved;
        xfree(cmd);
    }
    g_running = 0;
}

int trap_run_exit(Shell *sh, int status) {
    if (!sh->traps[0] || !*sh->traps[0]) return status;
    char *cmd = sh->traps[0];
    sh->traps[0] = NULL; /* run at most once */
    int was_exiting = sh->exiting;
    sh->exiting = 0;
    sh->last_status = status;
    exec_string(sh, cmd);
    xfree(cmd);
    if (sh->exiting) status = sh->exit_code;
    sh->exiting = was_exiting;
    return status;
}

void trap_reset_in_child(Shell *sh) {
    xfree(sh->traps[0]);
    sh->traps[0] = NULL;
    for (int sig = 1; sig <= MAX_TRAP; sig++) {
        if (sh->traps[sig] && *sh->traps[sig]) {
            xfree(sh->traps[sig]);
            sh->traps[sig] = NULL;
            signal(sig, SIG_DFL);
        }
        g_arrived[sig] = 0;
    }
    trap_pending = 0;
}
