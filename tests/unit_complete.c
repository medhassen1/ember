#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "complete.h"
#include "test.h"

static Shell g_sh;
static char g_dir[64];
static char g_old[512];

static void touch(const char *name, int mode) {
    FILE *f = fopen(name, "w");
    if (f) fclose(f);
    if (chmod(name, (mode_t)mode) != 0) return;
}

static void setup(void) {
    strcpy(g_dir, "/tmp/ember-comp-XXXXXX");
    if (!mkdtemp(g_dir)) return;
    if (!getcwd(g_old, sizeof g_old)) g_old[0] = 0;
    if (chdir(g_dir) != 0) return;
    touch("alpha.txt", 0644);
    touch("alpine", 0644);
    touch("beta", 0644);
    touch(".hidden", 0644);
    touch("with space", 0644);
    if (mkdir("dir", 0755) != 0) return;
    touch("dir/inner", 0644);
    touch("runme", 0755);
    if (mkdir("bin", 0755) != 0) return;
    touch("bin/mytool", 0755);
    touch("bin/notexec", 0644);
    char *envp[] = {(char *)"HOME=/nonexistent", (char *)"FOOVAR=1", (char *)"FOOBAR=2", NULL};
    shell_init(&g_sh, envp, "ember");
    shell_set(&g_sh, "PATH", "bin");
}

static void teardown(void) {
    shell_free(&g_sh);
    if (chdir(g_old) != 0) return;
    char cmd[128];
    snprintf(cmd, sizeof cmd, "rm -rf %s", g_dir);
    if (system(cmd) != 0) return;
}

static char *joined(const Vec *v) {
    Str s;
    str_init(&s);
    for (size_t i = 0; i < v->len; i++) {
        if (i) str_putc(&s, '|');
        str_puts(&s, v->items[i]);
    }
    char *r = str_take(&s);
    str_free(&s);
    return r;
}

/* Complete `line`; returns the candidate list joined with '|'. */
static char *comp(const char *line, size_t *start, char **common) {
    Vec v;
    vec_init(&v);
    *common = complete_line(&g_sh, line, start, &v);
    char *r = joined(&v);
    vec_free_all(&v);
    return r;
}

#define EXPECT(line, want_start, want_cands, want_common)         \
    do {                                                          \
        size_t _s;                                                \
        char *_c;                                                 \
        char *_r = comp(line, &_s, &_c);                          \
        CHECK_INT(_s, want_start);                                \
        CHECK_STR(_r, want_cands);                                \
        CHECK_STR(_c, want_common);                               \
        xfree(_r);                                                \
        xfree(_c);                                                \
    } while (0)

TEST(complete_files_in_argument_position) {
    setup();
    EXPECT("cat al", 4, "alpha.txt|alpine", "alp");
    EXPECT("cat alpha", 4, "alpha.txt", "alpha.txt");
    EXPECT("cat be", 4, "beta", "beta");
    EXPECT("cat zzz", 4, "", "");
    teardown();
}

TEST(complete_hides_dotfiles_unless_asked) {
    setup();
    EXPECT("ls .h", 3, ".hidden", ".hidden");
    size_t s;
    char *c;
    char *r = comp("ls ", &s, &c);
    CHECK(strstr(r, ".hidden") == NULL);
    xfree(r);
    xfree(c);
    teardown();
}

TEST(complete_directories_get_a_slash_and_descend) {
    setup();
    EXPECT("ls di", 3, "dir/", "dir/");
    EXPECT("ls dir/", 3, "dir/inner", "dir/inner");
    EXPECT("ls ./di", 3, "./dir/", "./dir/");
    teardown();
}

TEST(complete_escapes_special_characters) {
    setup();
    EXPECT("cat wi", 4, "with\\ space", "with\\ space");
    EXPECT("cat with\\ s", 4, "with\\ space", "with\\ space");
    teardown();
}

TEST(complete_commands_in_first_position) {
    setup();
    shell_set(&g_sh, "PATH", "bin");
    EXPECT("myt", 0, "mytool", "mytool");
    EXPECT("echo", 0, "echo", "echo");
    EXPECT("notex", 0, "", "");
    teardown();
}

TEST(complete_commands_include_builtins_functions_and_aliases) {
    setup();
    shell_alias_set(&g_sh, "ll", "ls -l");
    size_t s;
    char *c;
    char *r = comp("ex", &s, &c);
    CHECK(strstr(r, "exit") != NULL);
    xfree(r);
    xfree(c);
    r = comp("l", &s, &c);
    CHECK(strstr(r, "ll") != NULL);
    CHECK(strstr(r, "local") != NULL);
    xfree(r);
    xfree(c);
    teardown();
}

TEST(complete_command_position_after_operators) {
    setup();
    EXPECT("echo hi | myt", 10, "mytool", "mytool");
    EXPECT("true && myt", 8, "mytool", "mytool");
    EXPECT("echo hi; myt", 9, "mytool", "mytool");
    EXPECT("(myt", 1, "mytool", "mytool");
    teardown();
}

TEST(complete_path_like_first_word_completes_files) {
    setup();
    EXPECT("./run", 0, "./runme", "./runme");
    EXPECT("bin/my", 0, "bin/mytool", "bin/mytool");
    teardown();
}

TEST(complete_variables) {
    setup();
    EXPECT("echo $FOO", 5, "$FOOBAR|$FOOVAR", "$FOO");
    EXPECT("echo $FOOV", 5, "$FOOVAR", "$FOOVAR");
    teardown();
}

TEST(complete_after_a_quote_or_blank_starts_a_new_word) {
    setup();
    EXPECT("cat 'a b' be", 10, "beta", "beta");
    EXPECT("cat ", 4, "alpha.txt|alpine|beta|bin/|dir/|runme|with\\ space", "");
    teardown();
}

TEST(common_prefix_helper) {
    Vec v;
    vec_init(&v);
    char *p = common_prefix(&v);
    CHECK_STR(p, "");
    xfree(p);
    vec_push(&v, xstrdup("foobar"));
    vec_push(&v, xstrdup("foobaz"));
    vec_push(&v, xstrdup("foo"));
    p = common_prefix(&v);
    CHECK_STR(p, "foo");
    xfree(p);
    vec_free_all(&v);
}

TEST(escape_helper_escapes_shell_specials) {
    Str s;
    str_init(&s);
    complete_escape("a b$c'd\\e", &s);
    CHECK_STR(s.data, "a\\ b\\$c\\'d\\\\e");
    str_free(&s);
}
