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
