#include <string.h>
#include <unistd.h>

#include "layout.h"
#include "prompt.h"
#include "test.h"

static Shell *fresh(void) {
    static Shell sh;
    shell_init(&sh, NULL, "t");
    shell_set(&sh, "HOME", "/home/ada");
    shell_set(&sh, "PWD", "/home/ada/src/proj");
    shell_set(&sh, "USER", "ada");
    return &sh;
}

#define EXPAND_EQ(sh, fmt, want)                          \
    do {                                                  \
        char *_e = prompt_expand((sh), (fmt));            \
        CHECK_STR(_e, (want));                            \
        xfree(_e);                                        \
    } while (0)

TEST(prompt_expands_user_and_directories) {
    Shell *sh = fresh();
    EXPAND_EQ(sh, "\\u", "ada");
    EXPAND_EQ(sh, "\\w", "~/src/proj");
    EXPAND_EQ(sh, "\\W", "proj");
    shell_set(sh, "PWD", "/home/ada");
    EXPAND_EQ(sh, "\\w", "~");
    EXPAND_EQ(sh, "\\W", "~");
    shell_set(sh, "PWD", "/etc/ssh");
    EXPAND_EQ(sh, "\\w|\\W", "/etc/ssh|ssh");
    shell_set(sh, "PWD", "/");
    EXPAND_EQ(sh, "\\W", "/");
    shell_free(sh);
}

TEST(prompt_home_prefix_must_end_at_a_component) {
    Shell *sh = fresh();
    shell_set(sh, "PWD", "/home/adam");
    EXPAND_EQ(sh, "\\w", "/home/adam");
    shell_free(sh);
}

TEST(prompt_expands_status_and_literals) {
    Shell *sh = fresh();
    sh->last_status = 7;
    EXPAND_EQ(sh, "[\\?]", "[7]");
    EXPAND_EQ(sh, "a\\\\b", "a\\b");
    EXPAND_EQ(sh, "x\\ny", "x\ny");
    EXPAND_EQ(sh, "\\e[0m", "\033[0m");
    EXPAND_EQ(sh, "\\101\\x", "A\\x");
    EXPAND_EQ(sh, "\\[\\]plain", "plain");
    EXPAND_EQ(sh, "trailing\\", "trailing\\");
    shell_free(sh);
}

TEST(prompt_dollar_matches_privilege) {
    Shell *sh = fresh();
    char *e = prompt_expand(sh, "\\$");
    CHECK_STR(e, geteuid() == 0 ? "#" : "$");
    xfree(e);
    shell_free(sh);
}

TEST(prompt_counts_jobs_and_shell_name) {
    Shell *sh = fresh();
    pid_t pid = 10;
    jobs_add(sh, 10, &pid, 1, "sleep 1");
    EXPAND_EQ(sh, "\\j jobs, \\s \\v", "1 jobs, ember 0.1.0");
    shell_free(sh);
}

TEST(prompt_primary_defaults_and_follows_ps1) {
    Shell *sh = fresh();
    char *p = prompt_primary(sh);
    CHECK(strncmp(p, "ember:~/src/proj", 16) == 0);
    xfree(p);
    sh->last_status = 3;
    p = prompt_primary(sh);
    CHECK(strncmp(p, "ember[3]:~/src/proj", 19) == 0);
    xfree(p);
    shell_set(sh, "PS1", "\\u> ");
    p = prompt_primary(sh);
    CHECK_STR(p, "ada> ");
    xfree(p);
    shell_free(sh);
}

TEST(prompt_secondary_defaults_and_follows_ps2) {
    Shell *sh = fresh();
    char *p = prompt_secondary(sh);
    CHECK_STR(p, "> ");
    xfree(p);
    shell_set(sh, "PS2", "... ");
    p = prompt_secondary(sh);
    CHECK_STR(p, "... ");
    xfree(p);
    shell_free(sh);
}

TEST(prompt_columns_ignore_escape_sequences) {
    CHECK_INT(prompt_columns("ember:~$ "), 9);
    CHECK_INT(prompt_columns("\033[1;32mok\033[0m> "), 4);
    CHECK_INT(prompt_columns("first line\nsecond> "), 8);
    CHECK_INT(prompt_columns("caf\xc3\xa9> "), 6);
    CHECK_INT(prompt_columns(""), 0);
    CHECK_INT(prompt_extra_rows("a\nb\nc"), 2);
    CHECK_INT(prompt_extra_rows("plain"), 0);
}
