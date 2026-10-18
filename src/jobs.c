#include "jobs.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "shell.h"
#include "util.h"

/* ---- table ------------------------------------------------------------ */

void jobs_init(JobTable *t) {
    memset(t, 0, sizeof *t);
    t->next_id = 1;
}

static void job_free(Job *j) {
    xfree(j->pids);
    xfree(j->finished);
    xfree(j->status);
    xfree(j->cmd);
    xfree(j);
}

void jobs_free(JobTable *t) {
    for (size_t i = 0; i < t->len; i++) job_free(t->items[i]);
    xfree(t->items);
    jobs_init(t);
}

void jobs_forget(Shell *sh) {
    jobs_free(&sh->jobs);
}

Job *jobs_add(Shell *sh, pid_t pgid, const pid_t *pids, size_t n, const char *cmd) {
    JobTable *t = &sh->jobs;
    Job *j = xcalloc(1, sizeof *j);
    /* Reuse the lowest free number so `%1` stays handy in long sessions. */
    int id = 1;
    for (;;) {
        int taken = 0;
        for (size_t i = 0; i < t->len; i++) {
            if (t->items[i]->id == id) taken = 1;
        }
        if (!taken) break;
        id++;
    }
    j->id = id;
    j->pgid = pgid;
    j->npids = n;
    j->pids = xcalloc(n ? n : 1, sizeof(pid_t));
    j->finished = xcalloc(n ? n : 1, sizeof(int));
    j->status = xcalloc(n ? n : 1, sizeof(int));
    memcpy(j->pids, pids, n * sizeof(pid_t));
    j->state = JOB_RUNNING;
    j->cmd = xstrdup(cmd);
    j->seq = ++t->seq;
    if (t->len == t->cap) {
        t->cap = t->cap ? t->cap * 2 : 8;
        t->items = xrealloc(t->items, t->cap * sizeof(Job *));
    }
    t->items[t->len++] = j;
    return j;
}

void jobs_remove(Shell *sh, Job *job) {
    JobTable *t = &sh->jobs;
    for (size_t i = 0; i < t->len; i++) {
        if (t->items[i] == job) {
            memmove(&t->items[i], &t->items[i + 1], (t->len - i - 1) * sizeof(Job *));
            t->len--;
            job_free(job);
            return;
        }
    }
}

Job *jobs_find_pid(Shell *sh, pid_t pid) {
    for (size_t i = 0; i < sh->jobs.len; i++) {
        Job *j = sh->jobs.items[i];
        for (size_t k = 0; k < j->npids; k++) {
            if (j->pids[k] == pid) return j;
        }
    }
    return NULL;
}

Job *jobs_find_id(Shell *sh, int id) {
    for (size_t i = 0; i < sh->jobs.len; i++) {
        if (sh->jobs.items[i]->id == id) return sh->jobs.items[i];
    }
    return NULL;
}

/* The most recently used job, optionally skipping `skip`. Stopped jobs are
 * preferred over running ones, as in bash. */
static Job *most_recent_ex(Shell *sh, const Job *skip, int include_done) {
    Job *best = NULL;
    for (int pass = 0; pass < 2 && !best; pass++) {
        for (size_t i = 0; i < sh->jobs.len; i++) {
            Job *j = sh->jobs.items[i];
            if (j == skip || (j->state == JOB_DONE && !include_done)) continue;
            if (pass == 0 && j->state != JOB_STOPPED) continue;
            if (!best || j->seq > best->seq) best = j;
        }
    }
    return best;
}

Job *jobs_current(Shell *sh) {
    return most_recent_ex(sh, NULL, 0);
}

Job *jobs_previous(Shell *sh) {
    return most_recent_ex(sh, jobs_current(sh), 0);
}

Job *jobs_resolve(Shell *sh, const char *spec) {
    if (!spec || !*spec || strcmp(spec, "%") == 0 || strcmp(spec, "%%") == 0 || strcmp(spec, "%+") == 0)
        return jobs_current(sh);
    if (strcmp(spec, "%-") == 0) return jobs_previous(sh);
    if (spec[0] != '%') return NULL;
    const char *rest = spec + 1;
    char *end;
    long id = strtol(rest, &end, 10);
    if (*rest && *end == '\0') return jobs_find_id(sh, (int)id);
    int contains = rest[0] == '?';
    if (contains) rest++;
    Job *match = NULL;
    for (size_t i = 0; i < sh->jobs.len; i++) {
        Job *j = sh->jobs.items[i];
        int hit = contains ? strstr(j->cmd, rest) != NULL : strncmp(j->cmd, rest, strlen(rest)) == 0;
        if (hit && (!match || j->seq > match->seq)) match = j;
    }
    return match;
}

/* ---- status tracking ---------------------------------------------------- */

int wait_status_to_code(int wstatus) {
    if (WIFEXITED(wstatus)) return WEXITSTATUS(wstatus);
    if (WIFSIGNALED(wstatus)) return 128 + WTERMSIG(wstatus);
    if (WIFSTOPPED(wstatus)) return 128 + WSTOPSIG(wstatus);
    return 1;
}

static void settle(Job *j) {
    for (size_t k = 0; k < j->npids; k++) {
        if (!j->finished[k]) return;
    }
    j->state = JOB_DONE;
    j->exit_status = j->npids ? j->status[j->npids - 1] : 0;
    j->notified = 0;
}

void jobs_note_status(Shell *sh, pid_t pid, int wstatus) {
    Job *j = jobs_find_pid(sh, pid);
    if (!j) return;
    size_t k = 0;
    while (j->pids[k] != pid) k++;
    if (WIFSTOPPED(wstatus)) {
        /* Every process of a stopped pipeline reports; announce the job once. */
        if (j->state != JOB_STOPPED) {
            j->state = JOB_STOPPED;
            j->notified = 0;
            j->seq = ++sh->jobs.seq;
        }
    } else if (WIFCONTINUED(wstatus)) {
        if (j->state == JOB_STOPPED) j->state = JOB_RUNNING;
        j->notified = 1;
    } else {
        j->finished[k] = 1;
        j->status[k] = wait_status_to_code(wstatus);
        if (k + 1 == j->npids) j->termsig = WIFSIGNALED(wstatus) ? WTERMSIG(wstatus) : 0;
        settle(j);
    }
}

void jobs_poll(Shell *sh) {
    int st;
    pid_t pid;
    while ((pid = waitpid(-1, &st, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
        jobs_note_status(sh, pid, st);
    }
}

int jobs_wait(Shell *sh, Job *job) {
    while (job->state == JOB_RUNNING) {
        int st;
        pid_t pid = waitpid(-1, &st, WUNTRACED);
        if (pid < 0) {
            if (errno == EINTR) continue;
            /* Nothing left to wait for: the children were reaped elsewhere. */
            for (size_t k = 0; k < job->npids; k++) {
                if (!job->finished[k]) {
                    job->finished[k] = 1;
                    job->status[k] = 1;
                }
            }
            settle(job);
            break;
        }
        jobs_note_status(sh, pid, st);
    }
    return job->state == JOB_DONE ? job->exit_status : 128 + SIGTSTP;
}

/* ---- terminal handoff ----------------------------------------------------- */

int jobs_run_fg(Shell *sh, Job *job) {
    int jc = sh->jc;
    if (jc) {
        if (job->has_tmodes) tcsetattr(sh->tty, TCSADRAIN, &job->tmodes);
        tcsetpgrp(sh->tty, job->pgid);
    }
    int status = jobs_wait(sh, job);
    if (jc) {
        tcsetpgrp(sh->tty, sh->shell_pgid);
        if (job->state == JOB_STOPPED) {
            tcgetattr(sh->tty, &job->tmodes);
            job->has_tmodes = 1;
        }
        tcsetattr(sh->tty, TCSADRAIN, &sh->shell_tmodes);
    }
    if (job->state == JOB_STOPPED) {
        job->notified = 1;
        job->seq = ++sh->jobs.seq;
        if (sh->interactive) {
            fputc('\n', stderr);
            jobs_print_one(sh, job, stderr, 0);
        }
        return 128 + SIGTSTP;
    }
    status = job->exit_status;
    if (jc && status == 128 + SIGINT) fputc('\n', stderr);
    /* Like other shells, say what killed a foreground job (Ctrl-C and a
     * closed pipe are ordinary and stay quiet). */
    if (sh->interactive && job->termsig && job->termsig != SIGINT && job->termsig != SIGPIPE) {
        const char *text = strsignal(job->termsig);
        fprintf(stderr, "%s\n", text ? text : "Killed");
    }
    jobs_remove(sh, job);
    return status;
}

void jobs_resume(Shell *sh, Job *job) {
    if (sh->jc && job->pgid > 0) {
        kill(-job->pgid, SIGCONT);
    } else {
        for (size_t k = 0; k < job->npids; k++) {
            if (!job->finished[k]) kill(job->pids[k], SIGCONT);
        }
    }
    job->state = JOB_RUNNING;
    job->notified = 1;
    job->seq = ++sh->jobs.seq;
}

/* ---- reporting -------------------------------------------------------------- */

const char *job_state_label(const Job *job) {
    static char buf[32];
    switch (job->state) {
    case JOB_RUNNING: return "Running";
    case JOB_STOPPED: return "Stopped";
    case JOB_DONE:
        if (job->termsig && job->termsig != SIGPIPE) {
            const char *text = strsignal(job->termsig);
            snprintf(buf, sizeof buf, "%s", text ? text : "Killed");
            return buf;
        }
        if (job->exit_status == 0) return "Done";
        snprintf(buf, sizeof buf, "Exit %d", job->exit_status);
        return buf;
    }
    return "?";
}

void jobs_print_one(Shell *sh, const Job *job, FILE *out, int with_pids) {
    /* Finished jobs are still shown with their +/- marker for one last report. */
    const Job *cur = most_recent_ex(sh, NULL, 1);
    const Job *prev = most_recent_ex(sh, cur, 1);
    char mark = job == cur ? '+' : job == prev ? '-' : ' ';
    const char *amp = job->state == JOB_RUNNING ? " &" : "";
    if (with_pids) {
        fprintf(out, "[%d]%c %ld %-22s%s%s\n", job->id, mark, (long)job->pgid, job_state_label(job), job->cmd, amp);
    } else {
        fprintf(out, "[%d]%c  %-24s%s%s\n", job->id, mark, job_state_label(job), job->cmd, amp);
    }
}

void jobs_prune(Shell *sh) {
    for (size_t i = 0; i < sh->jobs.len;) {
        Job *j = sh->jobs.items[i];
        if (j->state == JOB_DONE && j->notified) jobs_remove(sh, j);
        else i++;
    }
}

void jobs_notify(Shell *sh, FILE *out) {
    jobs_poll(sh);
    if (!out) return;
    for (size_t i = 0; i < sh->jobs.len; i++) {
        Job *j = sh->jobs.items[i];
        if (j->notified || j->state == JOB_RUNNING) continue;
        jobs_print_one(sh, j, out, 0);
        j->notified = 1;
    }
    jobs_prune(sh);
}

/* ---- leaving the shell ----------------------------------------------------- */

size_t jobs_count_stopped(Shell *sh) {
    size_t n = 0;
    for (size_t i = 0; i < sh->jobs.len; i++) {
        if (sh->jobs.items[i]->state == JOB_STOPPED) n++;
    }
    return n;
}

int jobs_warn_before_exit(Shell *sh) {
    if (!sh->interactive || jobs_count_stopped(sh) == 0) return 0;
    if (sh->warn_seq == sh->cmd_seq - 1) return 0;
    sh->warn_seq = sh->cmd_seq;
    fputs("There are stopped jobs.\n", stderr);
    return 1;
}

void jobs_hangup(Shell *sh) {
    for (size_t i = 0; i < sh->jobs.len; i++) {
        Job *j = sh->jobs.items[i];
        if (j->state == JOB_DONE) continue;
        if (sh->jc && j->pgid > 0) {
            kill(-j->pgid, SIGHUP);
            if (j->state == JOB_STOPPED) kill(-j->pgid, SIGCONT);
        } else {
            for (size_t k = 0; k < j->npids; k++) {
                if (j->finished[k]) continue;
                kill(j->pids[k], SIGHUP);
                if (j->state == JOB_STOPPED) kill(j->pids[k], SIGCONT);
            }
        }
    }
}
