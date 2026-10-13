#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "exec.h"
#include "test.h"
#include "util.h"

/* Run `src` in `sh` with stdout captured to a temp file; return the output. */
static char *capture(Shell *sh, const char *src) {
    char path[] = "/tmp/ember-unit-XXXXXX";
    int fd = mkstemp(path);
    fflush(stdout);
    int saved = dup(STDOUT_FILENO), saved_err = dup(STDERR_FILENO);
    int null = open("/dev/null", O_WRONLY);
    dup2(fd, STDOUT_FILENO);
    dup2(null, STDERR_FILENO); /* keep diagnostics out of the test log */
    exec_string(sh, src);
    fflush(stdout);
    dup2(saved, STDOUT_FILENO);
    dup2(saved_err, STDERR_FILENO);
    close(saved);
    close(saved_err);
    close(null);
    close(fd);
    FILE *f = fopen(path, "r");
    Str out;
    str_init(&out);
    char buf[512];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) str_putn(&out, buf, n);
    fclose(f);
    unlink(path);
    char *result = str_take(&out);
    str_free(&out);
    return result;
}

/* Run for side effects only; discards the captured output. */
static void quiet(Shell *sh, const char *src) {
    xfree(capture(sh, src));
}

static void fresh(Shell *sh) {
    char *envp[] = {(char *)"HOME=/home/unit", (char *)"PATH=/usr/bin:/bin", NULL};
    shell_init(sh, envp, "ember");
}

#define EXPECT_OUT(sh, src, expected)   \
    do {                                \
        char *_o = capture(sh, src);    \
        CHECK_STR(_o, expected);        \
        xfree(_o);                      \
    } while (0)

TEST(exec_runs_builtins_in_process) {
    Shell sh;
    fresh(&sh);
    EXPECT_OUT(&sh, "echo hi there", "hi there\n");
    EXPECT_OUT(&sh, "X=5; echo $X", "5\n");
    CHECK_STR(shell_get(&sh, "X"), "5");
    shell_free(&sh);
}

TEST(exec_updates_last_status) {
    Shell sh;
    fresh(&sh);
    quiet(&sh, "false");
    CHECK_INT(sh.last_status, 1);
    quiet(&sh, "true");
    CHECK_INT(sh.last_status, 0);
    quiet(&sh, "nosuchcommand_xyz 2>/dev/null");
    CHECK_INT(sh.last_status, 127);
    shell_free(&sh);
}

TEST(exec_and_or_lists_follow_status) {
    Shell sh;
    fresh(&sh);
    EXPECT_OUT(&sh, "false && echo a; true || echo b; false || echo c", "c\n");
    EXPECT_OUT(&sh, "true && echo d && echo e", "d\ne\n");
    shell_free(&sh);
}

TEST(exec_exit_sets_flag_and_stops_the_list) {
    Shell sh;
    fresh(&sh);
    EXPECT_OUT(&sh, "echo before; exit 9; echo after", "before\n");
    CHECK(sh.exiting);
    CHECK_INT(sh.exit_code, 9);
    shell_free(&sh);
}

TEST(exec_export_and_unset_change_the_environment) {
    Shell sh;
    fresh(&sh);
    quiet(&sh, "export GREETING=hello");
    CHECK(shell_is_exported(&sh, "GREETING"));
    quiet(&sh, "unset GREETING");
    CHECK(shell_get(&sh, "GREETING") == NULL);
    shell_free(&sh);
}

TEST(exec_prefix_assignment_is_temporary_for_builtins) {
    Shell sh;
    fresh(&sh);
    quiet(&sh, "KEEP=1");
    quiet(&sh, "KEEP=2 true");
    CHECK_STR(shell_get(&sh, "KEEP"), "1");
    CHECK(!shell_is_exported(&sh, "KEEP"));
    quiet(&sh, "TEMP=x true");
    CHECK(shell_get(&sh, "TEMP") == NULL);
    shell_free(&sh);
}

TEST(exec_builtin_redirection_restores_stdout) {
    Shell sh;
    fresh(&sh);
    EXPECT_OUT(&sh, "echo hidden > /dev/null; echo visible", "visible\n");
    shell_free(&sh);
}

TEST(exec_aliases_expand_only_the_command_word) {
    Shell sh;
    fresh(&sh);
    quiet(&sh, "alias hi='echo hello'");
    EXPECT_OUT(&sh, "hi world", "hello world\n");
    EXPECT_OUT(&sh, "echo hi", "hi\n");
    shell_free(&sh);
}

TEST(exec_syntax_errors_give_status_two) {
    Shell sh;
    fresh(&sh);
    EXPECT_OUT(&sh, "echo ok; echo ( 2>/dev/null", "");
    CHECK_INT(sh.last_status, 2);
    shell_free(&sh);
}

TEST(exec_find_in_path_handles_names_and_paths) {
    Shell sh;
    fresh(&sh);
    char *sh_path = find_in_path(&sh, "sh");
    CHECK(sh_path != NULL);
    CHECK(strstr(sh_path, "/sh") != NULL);
    xfree(sh_path);
    CHECK(find_in_path(&sh, "definitely-not-a-command") == NULL);
    CHECK(find_in_path(&sh, "") == NULL);
    char *direct = find_in_path(&sh, "/bin/sh");
    CHECK(direct != NULL);
    xfree(direct);
    CHECK(find_in_path(&sh, "/etc") == NULL);
    shell_free(&sh);
}

TEST(exec_source_needs_more_detects_incomplete_input) {
    CHECK(source_needs_more("echo 'open"));
    CHECK(source_needs_more("echo \"open"));
    CHECK(source_needs_more("echo a |"));
    CHECK(source_needs_more("true &&"));
    CHECK(source_needs_more("echo a \\"));
    CHECK(source_needs_more("echo a \\\n"));
    CHECK(!source_needs_more("echo done"));
    CHECK(!source_needs_more("echo a \\\\"));
    CHECK(!source_needs_more(""));
    CHECK(!source_needs_more("echo ("));
}

TEST(exec_does_not_leak) {
    long before = xalloc_live();
    Shell sh;
    fresh(&sh);
    char *o = capture(&sh, "A=1 echo $A \"$HOME\" | cat; alias z='echo z'; z; export Q=1; unset Q; cd /; cd -");
    xfree(o);
    o = capture(&sh, "echo bad ( 2>/dev/null; nosuchcmd_xyz 2>/dev/null; echo x > /dev/null");
    xfree(o);
    shell_free(&sh);
    CHECK_INT(xalloc_live(), before);
}
