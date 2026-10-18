#include "signals.h"

#include <ctype.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

static const struct {
    const char *name;
    int number;
} TABLE[] = {
    {"HUP", SIGHUP},   {"INT", SIGINT},   {"QUIT", SIGQUIT}, {"ILL", SIGILL},
    {"TRAP", SIGTRAP}, {"ABRT", SIGABRT}, {"BUS", SIGBUS},   {"FPE", SIGFPE},
    {"KILL", SIGKILL}, {"USR1", SIGUSR1}, {"SEGV", SIGSEGV}, {"USR2", SIGUSR2},
    {"PIPE", SIGPIPE}, {"ALRM", SIGALRM}, {"TERM", SIGTERM}, {"CHLD", SIGCHLD},
    {"CONT", SIGCONT}, {"STOP", SIGSTOP}, {"TSTP", SIGTSTP}, {"TTIN", SIGTTIN},
    {"TTOU", SIGTTOU}, {"URG", SIGURG},   {"XCPU", SIGXCPU}, {"XFSZ", SIGXFSZ},
    {"VTALRM", SIGVTALRM}, {"PROF", SIGPROF}, {"WINCH", SIGWINCH}, {"IO", SIGIO},
    {"SYS", SIGSYS},
};

#define NTABLE (sizeof TABLE / sizeof TABLE[0])

int signal_count(void) {
    int max = 0;
    for (size_t i = 0; i < NTABLE; i++) {
        if (TABLE[i].number > max) max = TABLE[i].number;
    }
    return max + 1;
}

const char *signal_name(int sig) {
    for (size_t i = 0; i < NTABLE; i++) {
        if (TABLE[i].number == sig) return TABLE[i].name;
    }
    return NULL;
}

int signal_from_name(const char *name) {
    if (!*name) return -1;
    if (isdigit((unsigned char)name[0])) {
        char *end;
        long n = strtol(name, &end, 10);
        return (*end == '\0' && n >= 0 && n < 65) ? (int)n : -1;
    }
    if (strncasecmp(name, "SIG", 3) == 0) name += 3;
    for (size_t i = 0; i < NTABLE; i++) {
        if (strcasecmp(TABLE[i].name, name) == 0) return TABLE[i].number;
    }
    return -1;
}
