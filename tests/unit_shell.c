#include "shell.h"
#include "test.h"
#include "util.h"

TEST(shell_set_get_overwrite_unset) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    CHECK(shell_get(&sh, "FOO") == NULL);
    shell_set(&sh, "FOO", "1");
    CHECK_STR(shell_get(&sh, "FOO"), "1");
    shell_set(&sh, "FOO", "two");
    CHECK_STR(shell_get(&sh, "FOO"), "two");
    CHECK(shell_unset(&sh, "FOO"));
    CHECK(!shell_unset(&sh, "FOO"));
    CHECK(shell_get(&sh, "FOO") == NULL);
    shell_free(&sh);
}

TEST(shell_imports_environment_as_exported) {
    char *envp[] = {(char *)"A=1", (char *)"B=two=2", (char *)"BROKEN", (char *)"=x", NULL};
    Shell sh;
    shell_init(&sh, envp, "t");
    CHECK_STR(shell_get(&sh, "A"), "1");
    CHECK_STR(shell_get(&sh, "B"), "two=2");
    CHECK(shell_is_exported(&sh, "A"));
    CHECK(shell_get(&sh, "BROKEN") == NULL);
    CHECK(shell_get(&sh, "PATH") != NULL);
    CHECK_STR(shell_get(&sh, "IFS"), " \t\n");
    shell_free(&sh);
}

TEST(shell_build_env_only_includes_exported) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    shell_set(&sh, "LOCAL", "no");
    shell_set(&sh, "VISIBLE", "yes");
    shell_export(&sh, "VISIBLE");
    shell_export(&sh, "NEWLY");
    char **env = shell_build_env(&sh);
    int saw_visible = 0, saw_local = 0, saw_newly = 0;
    for (size_t i = 0; env[i]; i++) {
        if (strcmp(env[i], "VISIBLE=yes") == 0) saw_visible = 1;
        if (strncmp(env[i], "LOCAL=", 6) == 0) saw_local = 1;
        if (strncmp(env[i], "NEWLY", 5) == 0) saw_newly = 1;
    }
    CHECK(saw_visible);
    CHECK(!saw_local);
    CHECK(!saw_newly); /* exported but never given a value: not in the environment */
    shell_set(&sh, "NEWLY", "now");
    shell_free_env(env);
    env = shell_build_env(&sh);
    saw_newly = 0;
    for (size_t i = 0; env[i]; i++) {
        if (strcmp(env[i], "NEWLY=now") == 0) saw_newly = 1;
    }
    CHECK(saw_newly); /* the export flag survives the first assignment */
    shell_free_env(env);
    shell_free(&sh);
}

TEST(shell_sorted_variable_listing) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    shell_set(&sh, "ZED", "1");
    shell_set(&sh, "ALPHA", "2");
    shell_set(&sh, "MID", "3");
    size_t n = shell_var_count(&sh);
    for (size_t i = 1; i < n; i++) {
        CHECK(strcmp(shell_var_at(&sh, i - 1)->name, shell_var_at(&sh, i)->name) < 0);
    }
    CHECK(shell_var_at(&sh, n) == NULL);
    shell_free(&sh);
}

TEST(shell_aliases) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    shell_alias_set(&sh, "ll", "ls -l");
    shell_alias_set(&sh, "la", "ls -a");
    CHECK_STR(shell_alias_get(&sh, "ll"), "ls -l");
    shell_alias_set(&sh, "ll", "ls -lh");
    CHECK_STR(shell_alias_get(&sh, "ll"), "ls -lh");
    CHECK(shell_alias_unset(&sh, "ll"));
    CHECK(shell_alias_get(&sh, "ll") == NULL);
    CHECK_STR(shell_alias_get(&sh, "la"), "ls -a");
    CHECK(!shell_alias_unset(&sh, "nope"));
    shell_free(&sh);
}

TEST(shell_positional_parameters_are_copied) {
    Shell sh;
    shell_init(&sh, NULL, "t");
    char *args[] = {(char *)"x", (char *)"y"};
    shell_set_params(&sh, args, 2);
    CHECK_INT(sh.params.len, 2);
    CHECK_STR(sh.params.items[1], "y");
    shell_set_params(&sh, args, 0);
    CHECK_INT(sh.params.len, 0);
    shell_free(&sh);
}

TEST(shell_free_releases_everything) {
    long before = xalloc_live();
    char *envp[] = {(char *)"A=1", NULL};
    Shell sh;
    shell_init(&sh, envp, "t");
    shell_set(&sh, "B", "2");
    shell_alias_set(&sh, "x", "y");
    history_add(&sh.history, "ls");
    char *args[] = {(char *)"p"};
    shell_set_params(&sh, args, 1);
    shell_free(&sh);
    CHECK_INT(xalloc_live(), before);
}
