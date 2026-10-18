#ifndef EMBER_JOBS_H
#define EMBER_JOBS_H

#include <stdio.h>
#include <sys/types.h>
#include <termios.h>

typedef struct Shell Shell;

typedef enum { JOB_RUNNING, JOB_STOPPED, JOB_DONE } JobState;

/* One pipeline started by the shell: a set of processes that stop, continue
 * and finish together. */
typedef struct {
    int id;              /* the N in %N */
    pid_t pgid;          /* process group (the first pid in job-control mode) */
    pid_t *pids;
    int *finished;       /* per process: has it exited or been killed? */
    int *status;         /* per process: shell-style exit status once finished */
    size_t npids;
    JobState state;
    int exit_status;     /* status of the last process; valid when DONE */
    int termsig;         /* signal that killed the last process, or 0 */
    char *cmd;           /* text shown by `jobs` */
    int notified;        /* the user has been told about the latest change */
    unsigned seq;        /* recency: larger means more recently used */
    int has_tmodes;
    struct termios tmodes; /* terminal settings saved when the job stopped */
} Job;

typedef struct {
    Job **items;
    size_t len, cap;
    int next_id;
    unsigned seq;
} JobTable;

/* Shell-style status for a waitpid result: exit code, or 128 + signal. */
int wait_status_to_code(int wstatus);

void jobs_init(JobTable *t);
void jobs_free(JobTable *t);
/* Drop all bookkeeping without waiting; for freshly forked children. */
void jobs_forget(Shell *sh);

Job *jobs_add(Shell *sh, pid_t pgid, const pid_t *pids, size_t n, const char *cmd);
void jobs_remove(Shell *sh, Job *job);
Job *jobs_find_pid(Shell *sh, pid_t pid);
Job *jobs_find_id(Shell *sh, int id);
/* Resolve %N %% %+ %- %string %?string and bare current-job references. */
Job *jobs_resolve(Shell *sh, const char *spec);
Job *jobs_current(Shell *sh);
Job *jobs_previous(Shell *sh);

/* Record a wait status for `pid`; updates the owning job's state. */
void jobs_note_status(Shell *sh, pid_t pid, int wstatus);
/* Collect any children that changed state, without blocking. */
void jobs_poll(Shell *sh);
/* Block until the job finishes or stops; returns the shell-style status. */
int jobs_wait(Shell *sh, Job *job);
/* Give the job the terminal (when job control is on), wait, take it back.
 * Removes finished jobs; reports stopped ones. Returns the status. */
int jobs_run_fg(Shell *sh, Job *job);
/* Drop finished jobs the user has already been told about. */
void jobs_prune(Shell *sh);
/* Resume a stopped job with SIGCONT. */
void jobs_resume(Shell *sh, Job *job);

/* Number of stopped jobs. */
size_t jobs_count_stopped(Shell *sh);
/* True (and a warning is printed) the first time the user tries to leave an
 * interactive shell that still has stopped jobs; leaving again right away is
 * allowed. Call once per attempt, after bumping sh->cmd_seq. */
int jobs_warn_before_exit(Shell *sh);
/* Send SIGHUP (and SIGCONT, so stopped jobs see it) to every live job. */
void jobs_hangup(Shell *sh);

/* Print "[1]+  Done   cmd" lines for jobs that changed since the last call. */
void jobs_notify(Shell *sh, FILE *out);
/* One line of `jobs` output. */
void jobs_print_one(Shell *sh, const Job *job, FILE *out, int with_pids);
const char *job_state_label(const Job *job);

#endif
