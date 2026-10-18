#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "jobs.h"
#include "shell.h"
#include "test.h"

/* Wait-status encodings used by Linux, spelled out so the tests need no child. */
#define WS_EXIT(code) ((code) << 8)
#define WS_SIGNALED(sig) (sig)
#define WS_STOPPED(sig) (((sig) << 8) | 0x7f)
#define WS_CONTINUED 0xffff

static Job *add(Shell *sh, pid_t first, size_t n, const char *cmd) {
    pid_t pids[8];
    for (size_t i = 0; i < n; i++) pids[i] = first + (pid_t)i;
    return jobs_add(sh, first, pids, n, cmd);
}

TEST(jobs_add_assigns_the_lowest_free_number) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *a = add(&sh, 100, 1, "a");
    Job *b = add(&sh, 200, 1, "b");
    Job *c = add(&sh, 300, 1, "c");
    CHECK_INT(a->id, 1);
    CHECK_INT(b->id, 2);
    CHECK_INT(c->id, 3);
    jobs_remove(&sh, b);
    Job *d = add(&sh, 400, 1, "d");
    CHECK_INT(d->id, 2);
    CHECK_INT(sh.jobs.len, 3);
    shell_free(&sh);
}

TEST(jobs_find_by_pid_and_id) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *p = add(&sh, 500, 3, "x | y | z");
    CHECK(jobs_find_pid(&sh, 500) == p);
    CHECK(jobs_find_pid(&sh, 502) == p);
    CHECK(jobs_find_pid(&sh, 503) == NULL);
    CHECK(jobs_find_id(&sh, p->id) == p);
    CHECK(jobs_find_id(&sh, 9) == NULL);
    shell_free(&sh);
}

TEST(jobs_resolve_understands_every_spec_form) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *a = add(&sh, 100, 1, "sleep 100");
    Job *b = add(&sh, 200, 1, "vim notes");
    Job *c = add(&sh, 300, 1, "make all");
    CHECK(jobs_resolve(&sh, "%1") == a);
    CHECK(jobs_resolve(&sh, "%2") == b);
    CHECK(jobs_resolve(&sh, "%%") == c);
    CHECK(jobs_resolve(&sh, "%+") == c);
    CHECK(jobs_resolve(&sh, "%-") == b);
    CHECK(jobs_resolve(&sh, "") == c);
    CHECK(jobs_resolve(&sh, "%vim") == b);
    CHECK(jobs_resolve(&sh, "%?all") == c);
    CHECK(jobs_resolve(&sh, "%?100") == a);
    CHECK(jobs_resolve(&sh, "%7") == NULL);
    CHECK(jobs_resolve(&sh, "%nothing") == NULL);
    CHECK(jobs_resolve(&sh, "12") == NULL);
    shell_free(&sh);
}

TEST(jobs_exit_status_marks_a_job_done) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *j = add(&sh, 100, 1, "true");
    CHECK_INT(j->state, JOB_RUNNING);
    jobs_note_status(&sh, 100, WS_EXIT(5));
    CHECK_INT(j->state, JOB_DONE);
    CHECK_INT(j->exit_status, 5);
    CHECK_INT(j->termsig, 0);
    CHECK_STR(job_state_label(j), "Exit 5");
    shell_free(&sh);
}

TEST(jobs_zero_exit_is_labelled_done) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *j = add(&sh, 100, 1, "true");
    jobs_note_status(&sh, 100, WS_EXIT(0));
    CHECK_STR(job_state_label(j), "Done");
    shell_free(&sh);
}

TEST(jobs_pipeline_finishes_only_when_every_process_has) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *j = add(&sh, 100, 3, "a | b | c");
    jobs_note_status(&sh, 100, WS_EXIT(1));
    jobs_note_status(&sh, 102, WS_EXIT(0));
    CHECK_INT(j->state, JOB_RUNNING);
    jobs_note_status(&sh, 101, WS_EXIT(9));
    CHECK_INT(j->state, JOB_DONE);
    CHECK_INT(j->exit_status, 0); /* the last stage decides */
    shell_free(&sh);
}

TEST(jobs_killed_process_records_the_signal) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *j = add(&sh, 100, 1, "sleep 9");
    jobs_note_status(&sh, 100, WS_SIGNALED(SIGTERM));
    CHECK_INT(j->state, JOB_DONE);
    CHECK_INT(j->exit_status, 128 + SIGTERM);
    CHECK_INT(j->termsig, SIGTERM);
    CHECK_STR(job_state_label(j), "Terminated");
    shell_free(&sh);
}

TEST(jobs_sigpipe_death_still_reads_as_an_exit_status) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *j = add(&sh, 100, 1, "yes");
    jobs_note_status(&sh, 100, WS_SIGNALED(SIGPIPE));
    CHECK_STR(job_state_label(j), "Exit 141");
    shell_free(&sh);
}

TEST(jobs_unknown_pids_are_ignored) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *j = add(&sh, 100, 1, "x");
    jobs_note_status(&sh, 4242, WS_EXIT(1));
    CHECK_INT(j->state, JOB_RUNNING);
    shell_free(&sh);
}

TEST(jobs_stop_and_continue_cycle) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *j = add(&sh, 100, 2, "a | b");
    jobs_note_status(&sh, 100, WS_STOPPED(SIGTSTP));
    CHECK_INT(j->state, JOB_STOPPED);
    CHECK_INT(j->notified, 0);
    j->notified = 1;
    jobs_note_status(&sh, 101, WS_STOPPED(SIGTSTP));
    CHECK_INT(j->notified, 1); /* the second process must not re-announce */
    jobs_note_status(&sh, 100, WS_CONTINUED);
    CHECK_INT(j->state, JOB_RUNNING);
    shell_free(&sh);
}

TEST(jobs_current_prefers_stopped_jobs) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *a = add(&sh, 100, 1, "first");
    Job *b = add(&sh, 200, 1, "second");
    CHECK(jobs_current(&sh) == b);
    CHECK(jobs_previous(&sh) == a);
    jobs_note_status(&sh, 100, WS_STOPPED(SIGTSTP));
    CHECK(jobs_current(&sh) == a);
    CHECK(jobs_previous(&sh) == b);
    shell_free(&sh);
}

TEST(jobs_current_ignores_finished_jobs) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *a = add(&sh, 100, 1, "one");
    Job *b = add(&sh, 200, 1, "two");
    jobs_note_status(&sh, 200, WS_EXIT(0));
    CHECK(jobs_current(&sh) == a);
    CHECK(jobs_previous(&sh) == NULL);
    (void)b;
    shell_free(&sh);
}

TEST(jobs_prune_drops_only_reported_finished_jobs) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *a = add(&sh, 100, 1, "a");
    Job *b = add(&sh, 200, 1, "b");
    Job *c = add(&sh, 300, 1, "c");
    jobs_note_status(&sh, 100, WS_EXIT(0));
    jobs_note_status(&sh, 200, WS_EXIT(0));
    a->notified = 1;
    jobs_prune(&sh);
    CHECK_INT(sh.jobs.len, 2);
    CHECK(jobs_find_id(&sh, b->id) == b);
    CHECK(jobs_find_id(&sh, c->id) == c);
    shell_free(&sh);
}

TEST(jobs_forget_empties_the_table) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    add(&sh, 100, 1, "a");
    add(&sh, 200, 1, "b");
    jobs_forget(&sh);
    CHECK_INT(sh.jobs.len, 0);
    CHECK_INT(add(&sh, 300, 1, "c")->id, 1);
    shell_free(&sh);
}

static char *render(void (*fn)(Shell *, FILE *), Shell *sh) {
    FILE *f = tmpfile();
    fn(sh, f);
    long n = ftell(f);
    rewind(f);
    char *buf = xmalloc((size_t)n + 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    buf[got] = '\0';
    fclose(f);
    return buf;
}

static void notify_into(Shell *sh, FILE *f) {
    jobs_notify(sh, f);
}

TEST(jobs_notify_reports_finished_and_stopped_jobs_once) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    add(&sh, 100, 1, "sleep 1");
    add(&sh, 200, 1, "vim");
    add(&sh, 300, 1, "sleep 9");
    jobs_note_status(&sh, 100, WS_EXIT(0));
    jobs_note_status(&sh, 200, WS_STOPPED(SIGTSTP));
    char *first = render(notify_into, &sh);
    CHECK(strstr(first, "Done") != NULL);
    CHECK(strstr(first, "sleep 1") != NULL);
    CHECK(strstr(first, "Stopped") != NULL);
    CHECK(strstr(first, "vim") != NULL);
    CHECK(strstr(first, "sleep 9") == NULL); /* running jobs stay quiet */
    char *second = render(notify_into, &sh);
    CHECK_STR(second, "");
    CHECK_INT(sh.jobs.len, 2); /* the finished job was pruned */
    xfree(first);
    xfree(second);
    shell_free(&sh);
}

TEST(jobs_print_one_formats_markers_and_state) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    Job *a = add(&sh, 100, 1, "sleep 100");
    Job *b = add(&sh, 200, 1, "sleep 200");
    FILE *f = tmpfile();
    jobs_print_one(&sh, a, f, 0);
    jobs_print_one(&sh, b, f, 1);
    rewind(f);
    char line1[128], line2[128];
    CHECK(fgets(line1, sizeof line1, f) != NULL);
    CHECK(fgets(line2, sizeof line2, f) != NULL);
    fclose(f);
    CHECK_STR(line1, "[1]-  Running                 sleep 100 &\n");
    CHECK(strncmp(line2, "[2]+ 200 Running", 16) == 0);
    shell_free(&sh);
}
