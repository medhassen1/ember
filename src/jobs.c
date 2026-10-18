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
static Job *most_recent(Shell *sh, const Job *skip) {
    Job *best = NULL;
    for (int pass = 0; pass < 2 && !best; pass++) {
        for (size_t i = 0; i < sh->jobs.len; i++) {
            Job *j = sh->jobs.items[i];
            if (j == skip || j->state == JOB_DONE) continue;
            if (pass == 0 && j->state != JOB_STOPPED) continue;
            if (!best || j->seq > best->seq) best = j;
        }
    }
    return best;
}

Job *jobs_current(Shell *sh) {
    return most_recent(sh, NULL);
}

Job *jobs_previous(Shell *sh) {
    return most_recent(sh, jobs_current(sh));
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
