/* Builtins that deal with jobs and signals: jobs, fg, bg, wait, kill, disown. */

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "builtins.h"
#include "jobs.h"
#include "signals.h"

static int by_id(const void *a, const void *b) {
    return (*(Job *const *)a)->id - (*(Job *const *)b)->id;
}

/* Snapshot of the job pointers ordered by number, for stable listings. */
static Job **sorted_jobs(Shell *sh, size_t *n) {
    *n = sh->jobs.len;
    Job **v = xmalloc((*n + 1) * sizeof *v);
    if (*n > 0) {
        memcpy(v, sh->jobs.items, *n * sizeof *v);
        qsort(v, *n, sizeof *v, by_id);
    }
    return v;
}

static Job *job_for_arg(Shell *sh, const char *cmd, const char *arg) {
    Job *j = jobs_resolve(sh, arg);
    if (!j) {
        if (arg && *arg) fprintf(stderr, "ember: %s: %s: no such job\n", cmd, arg);
        else fprintf(stderr, "ember: %s: current: no such job\n", cmd);
    }
    return j;
}

int cmd_jobs(Shell *sh, int argc, char **argv) {
    int with_pids = 0, pids_only = 0, only_running = 0, only_stopped = 0, i = 1;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "--") == 0) {
            i++;
            break;
        }
        for (const char *f = argv[i] + 1; *f; f++) {
            switch (*f) {
            case 'l': with_pids = 1; break;
            case 'p': pids_only = 1; break;
            case 'r': only_running = 1; break;
            case 's': only_stopped = 1; break;
            default:
                fprintf(stderr, "ember: jobs: -%c: invalid option\n", *f);
                return 2;
            }
        }
    }
    jobs_poll(sh);
    size_t n;
    Job **v = sorted_jobs(sh, &n);
    int status = 0;
    for (size_t k = 0; k < n; k++) {
        Job *j = v[k];
        if (i < argc) {
            int wanted = 0;
            for (int a = i; a < argc; a++) {
                if (jobs_resolve(sh, argv[a]) == j) wanted = 1;
            }
            if (!wanted) continue;
        }
        if (only_running && j->state != JOB_RUNNING) continue;
        if (only_stopped && j->state != JOB_STOPPED) continue;
        if (pids_only) printf("%ld\n", (long)j->pgid);
        else jobs_print_one(sh, j, stdout, with_pids);
        j->notified = 1;
    }
    if (i < argc) {
        for (int a = i; a < argc; a++) {
            if (!jobs_resolve(sh, argv[a])) {
                fprintf(stderr, "ember: jobs: %s: no such job\n", argv[a]);
                status = 1;
            }
        }
    }
    xfree(v);
    jobs_prune(sh);
    return status;
}

int cmd_fg(Shell *sh, int argc, char **argv) {
    if (!sh->jc) {
        fputs("ember: fg: no job control\n", stderr);
        return 1;
    }
    Job *j = job_for_arg(sh, "fg", argc > 1 ? argv[1] : "");
    if (!j) return 1;
    printf("%s\n", j->cmd);
    fflush(stdout);
    jobs_resume(sh, j);
    return jobs_run_fg(sh, j);
}

int cmd_bg(Shell *sh, int argc, char **argv) {
    if (!sh->jc) {
        fputs("ember: bg: no job control\n", stderr);
        return 1;
    }
    int status = 0;
    int count = argc > 1 ? argc - 1 : 1;
    for (int a = 0; a < count; a++) {
        Job *j = job_for_arg(sh, "bg", argc > 1 ? argv[a + 1] : "");
        if (!j) {
            status = 1;
            continue;
        }
        if (j->state == JOB_RUNNING) {
            fprintf(stderr, "ember: bg: job %d already in background\n", j->id);
            continue;
        }
        jobs_resume(sh, j);
        jobs_print_one(sh, j, stdout, 0);
    }
    return status;
}

/* Block until `job` ends, then forget it. */
static int wait_for_job(Shell *sh, Job *job) {
    while (job->state != JOB_DONE) {
        if (job->state == JOB_STOPPED) {
            if (!sh->jc) return 128 + SIGTSTP;
            jobs_resume(sh, job);
        }
        jobs_wait(sh, job);
    }
    int status = job->exit_status;
    job->notified = 1;
    jobs_prune(sh);
    return status;
}

int cmd_wait(Shell *sh, int argc, char **argv) {
    if (argc == 1) {
        for (;;) {
            Job *pending = NULL;
            for (size_t i = 0; i < sh->jobs.len; i++) {
                if (sh->jobs.items[i]->state == JOB_RUNNING) pending = sh->jobs.items[i];
            }
            if (!pending) break;
            jobs_wait(sh, pending);
        }
        for (size_t i = 0; i < sh->jobs.len; i++) {
            if (sh->jobs.items[i]->state == JOB_DONE) sh->jobs.items[i]->notified = 1;
        }
        jobs_prune(sh);
        return 0;
    }
    int status = 0;
    for (int a = 1; a < argc; a++) {
        Job *j = NULL;
        if (argv[a][0] == '%') {
            j = jobs_resolve(sh, argv[a]);
        } else {
            char *end;
            long pid = strtol(argv[a], &end, 10);
            if (*end == '\0' && pid > 0) j = jobs_find_pid(sh, (pid_t)pid);
        }
        if (!j) {
            fprintf(stderr, "ember: wait: %s: no such job or process\n", argv[a]);
            status = 127;
            continue;
        }
        status = wait_for_job(sh, j);
    }
    return status;
}

/* ---- kill ------------------------------------------------------------------ */

static void kill_usage(void) {
    fputs("usage: kill [-s sigspec | -n signum | -sigspec] pid | %job ... or kill -l [sigspec]\n", stderr);
}

static int list_signals(int argc, char **argv) {
    if (argc > 0) {
        int status = 0;
        for (int i = 0; i < argc; i++) {
            int num = signal_from_name(argv[i]);
            const char *name = num >= 0 ? signal_name(num) : NULL;
            if (isdigit((unsigned char)argv[i][0])) {
                if (name) puts(name);
                else { fprintf(stderr, "ember: kill: %s: invalid signal specification\n", argv[i]); status = 1; }
            } else if (num >= 0) {
                printf("%d\n", num);
            } else {
                fprintf(stderr, "ember: kill: %s: invalid signal specification\n", argv[i]);
                status = 1;
            }
        }
        return status;
    }
    int col = 0;
    for (int n = 1; n < signal_count(); n++) {
        const char *name = signal_name(n);
        if (!name) continue;
        printf("%2d) SIG%-8s", n, name);
        if (++col % 5 == 0) putchar('\n');
    }
    if (col % 5) putchar('\n');
    return 0;
}

int cmd_kill(Shell *sh, int argc, char **argv) {
    int sig = SIGTERM, i = 1;
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        const char *a = argv[i];
        if (strcmp(a, "--") == 0) {
            i++;
            break;
        }
        if (strcmp(a, "-l") == 0 || strcmp(a, "-L") == 0) return list_signals(argc - i - 1, argv + i + 1);
        if (strcmp(a, "-s") == 0 || strcmp(a, "-n") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "ember: kill: %s: option requires an argument\n", a);
                kill_usage();
                return 2;
            }
            sig = signal_from_name(argv[i + 1]);
            if (sig < 0) {
                fprintf(stderr, "ember: kill: %s: invalid signal specification\n", argv[i + 1]);
                return 1;
            }
            i += 2;
            continue;
        }
        sig = signal_from_name(a + 1);
        if (sig < 0) {
            /* Not a signal: probably a negative pid. */
            break;
        }
        i++;
    }
    if (i >= argc) {
        kill_usage();
        return 2;
    }
    int status = 0;
    for (; i < argc; i++) {
        const char *t = argv[i];
        if (t[0] == '%') {
            Job *j = jobs_resolve(sh, t);
            if (!j) {
                fprintf(stderr, "ember: kill: %s: no such job\n", t);
                status = 1;
                continue;
            }
            int rc = sh->jc ? kill(-j->pgid, sig) : 0;
            if (!sh->jc) {
                for (size_t k = 0; k < j->npids; k++) {
                    if (!j->finished[k] && kill(j->pids[k], sig) < 0) rc = -1;
                }
            }
            if (rc < 0) {
                fprintf(stderr, "ember: kill: %s: %s\n", t, strerror(errno));
                status = 1;
            }
            continue;
        }
        char *end;
        long pid = strtol(t, &end, 10);
        if (*end != '\0') {
            fprintf(stderr, "ember: kill: %s: arguments must be process or job IDs\n", t);
            status = 1;
            continue;
        }
        if (kill((pid_t)pid, sig) < 0) {
            fprintf(stderr, "ember: kill: (%ld) - %s\n", pid, strerror(errno));
            status = 1;
        }
    }
    return status;
}

int cmd_disown(Shell *sh, int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "-a") == 0) {
        while (sh->jobs.len) jobs_remove(sh, sh->jobs.items[0]);
        return 0;
    }
    int status = 0;
    int count = argc > 1 ? argc - 1 : 1;
    for (int a = 0; a < count; a++) {
        Job *j = job_for_arg(sh, "disown", argc > 1 ? argv[a + 1] : "");
        if (j) jobs_remove(sh, j);
        else status = 1;
    }
    return status;
}
