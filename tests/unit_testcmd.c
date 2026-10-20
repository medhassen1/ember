#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "builtins.h"
#include "test.h"

static Shell g_sh;

/* Run `test` with the given words (argv[0] chooses test or [). */
static int run(int argc, ...) {
    char *argv[16];
    va_list ap;
    va_start(ap, argc);
    for (int i = 0; i < argc; i++) argv[i] = va_arg(ap, char *);
    va_end(ap);
    argv[argc] = NULL;
    return cmd_test(&g_sh, argc, argv);
}

#define T(...) run(sizeof((char *[]){__VA_ARGS__}) / sizeof(char *), __VA_ARGS__)

TEST(test_no_and_one_argument) {
    CHECK_INT(T("test"), 1);
    CHECK_INT(T("test", "x"), 0);
    CHECK_INT(T("test", ""), 1);
    CHECK_INT(T("test", "-n"), 0);
    CHECK_INT(T("test", "!"), 0);
}

TEST(test_string_operators) {
    CHECK_INT(T("test", "a", "=", "a"), 0);
    CHECK_INT(T("test", "a", "==", "a"), 0);
    CHECK_INT(T("test", "a", "!=", "b"), 0);
    CHECK_INT(T("test", "a", "=", "b"), 1);
    CHECK_INT(T("test", "a", "<", "b"), 0);
    CHECK_INT(T("test", "b", ">", "a"), 0);
    CHECK_INT(T("test", "-z", ""), 0);
    CHECK_INT(T("test", "-z", "x"), 1);
    CHECK_INT(T("test", "-n", "x"), 0);
    CHECK_INT(T("test", "-n", ""), 1);
}

TEST(test_integer_operators) {
    CHECK_INT(T("test", "1", "-eq", "1"), 0);
    CHECK_INT(T("test", "1", "-ne", "2"), 0);
    CHECK_INT(T("test", "1", "-lt", "2"), 0);
    CHECK_INT(T("test", "2", "-le", "2"), 0);
    CHECK_INT(T("test", "3", "-gt", "2"), 0);
    CHECK_INT(T("test", "3", "-ge", "4"), 1);
    CHECK_INT(T("test", "-5", "-lt", "0"), 0);
}

TEST(test_bad_integers_are_usage_errors) {
    CHECK_INT(T("test", "x", "-eq", "1"), 2);
    CHECK_INT(T("test", "1", "-eq", ""), 2);
    CHECK_INT(T("test", "1.5", "-eq", "1"), 2);
}

TEST(test_file_operators) {
    CHECK_INT(T("test", "-e", "/etc/passwd"), 0);
    CHECK_INT(T("test", "-f", "/etc/passwd"), 0);
    CHECK_INT(T("test", "-d", "/etc"), 0);
    CHECK_INT(T("test", "-d", "/etc/passwd"), 1);
    CHECK_INT(T("test", "-e", "/no/such/file"), 1);
    CHECK_INT(T("test", "-s", "/etc/passwd"), 0);
    CHECK_INT(T("test", "-r", "/etc/passwd"), 0);
    CHECK_INT(T("test", "-x", "/bin/sh"), 0);
    CHECK_INT(T("test", "-L", "/bin/sh"), 0);
    CHECK_INT(T("test", "-t", "99"), 1);
}

TEST(test_negation_and_grouping) {
    CHECK_INT(T("test", "!", "-d", "/etc"), 1);
    CHECK_INT(T("test", "!", "a", "=", "b"), 0);
    CHECK_INT(T("test", "(", "a", "=", "a", ")"), 0);
    CHECK_INT(T("test", "!", "(", "a", "=", "a", ")"), 1);
    CHECK_INT(T("test", "(", "x", ")"), 0);
}

TEST(test_and_or) {
    CHECK_INT(T("test", "a", "=", "a", "-a", "b", "=", "b"), 0);
    CHECK_INT(T("test", "a", "=", "a", "-a", "b", "=", "c"), 1);
    CHECK_INT(T("test", "a", "=", "b", "-o", "b", "=", "b"), 0);
    CHECK_INT(T("test", "a", "=", "b", "-o", "b", "=", "c"), 1);
    CHECK_INT(T("test", "1", "-eq", "1", "-a", "!", "2", "-eq", "3"), 0);
}

TEST(test_ambiguous_operands_follow_the_argument_count_rules) {
    /* Three arguments: a binary operator in the middle wins. */
    CHECK_INT(T("test", "-n", "=", "-n"), 0);
    CHECK_INT(T("test", "!", "=", "!"), 0);
    CHECK_INT(T("test", "-a", "-a", "-a"), 0);
    CHECK_INT(T("test", "(", "=", ")"), 1);
    CHECK_INT(T("test", "-o", "-o", "-o"), 0);
}

TEST(test_usage_errors) {
    CHECK_INT(T("test", "a", "b"), 2);
    CHECK_INT(T("test", "a", "-eq"), 2);
    CHECK_INT(T("test", "a", "b", "c"), 2);
}

TEST(test_bracket_form_requires_the_closing_bracket) {
    CHECK_INT(T("[", "a", "=", "a", "]"), 0);
    CHECK_INT(T("[", "]"), 1);
    CHECK_INT(T("[", "a", "=", "a"), 2);
    CHECK_INT(T("["), 2);
}
