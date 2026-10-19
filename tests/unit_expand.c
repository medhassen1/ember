#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "expand.h"
#include "test.h"
#include "util.h"

static Shell g_sh;

static void setup(void) {
    char *envp[] = {(char *)"HOME=/home/test", (char *)"NAME=world", (char *)"SPACED=a  b   c", (char *)"EMPTY=", NULL};
    shell_init(&g_sh, envp, "ember");
    g_sh.last_status = 7;
    g_sh.pid = 4242;
}

/* Expand a raw word and join the resulting fields with '|'. */
static char *fields(const char *raw) {
    Vec v;
    vec_init(&v);
    expand_word_fields(&g_sh, raw, &v);
    Str s;
    str_init(&s);
    for (size_t i = 0; i < v.len; i++) {
        if (i) str_putc(&s, '|');
        str_puts(&s, v.items[i]);
    }
    char *out = str_take(&s);
    str_free(&s);
    vec_free_all(&v);
    return out;
}

#define EXPECT_FIELDS(raw, expected)  \
    do {                              \
        char *_r = fields(raw);       \
        CHECK_STR(_r, expected);      \
        xfree(_r);                    \
    } while (0)

TEST(expand_plain_words_pass_through) {
    setup();
    EXPECT_FIELDS("hello", "hello");
    EXPECT_FIELDS("a-b.c/d", "a-b.c/d");
    shell_free(&g_sh);
}

TEST(expand_quote_removal) {
    setup();
    EXPECT_FIELDS("'a b'", "a b");
    EXPECT_FIELDS("\"a b\"", "a b");
    EXPECT_FIELDS("a'b c'd", "ab cd");
    EXPECT_FIELDS("\\$HOME", "$HOME");
    EXPECT_FIELDS("a\\ b", "a b");
    shell_free(&g_sh);
}

TEST(expand_empty_quotes_make_an_empty_field) {
    setup();
    EXPECT_FIELDS("\"\"", "");
    EXPECT_FIELDS("''", "");
    Vec v;
    vec_init(&v);
    expand_word_fields(&g_sh, "\"\"", &v);
    CHECK_INT(v.len, 1);
    vec_free_all(&v);
    shell_free(&g_sh);
}

TEST(expand_variables) {
    setup();
    EXPECT_FIELDS("$NAME", "world");
    EXPECT_FIELDS("${NAME}!", "world!");
    EXPECT_FIELDS("hello-$NAME-x", "hello-world-x");
    EXPECT_FIELDS("$NAME$NAME", "worldworld");
    EXPECT_FIELDS("${NAME}s", "worlds");
    shell_free(&g_sh);
}

TEST(expand_single_quotes_block_variables) {
    setup();
    EXPECT_FIELDS("'$NAME'", "$NAME");
    EXPECT_FIELDS("\"$NAME\"", "world");
    EXPECT_FIELDS("\"\\$NAME\"", "$NAME");
    EXPECT_FIELDS("\"a\\b\"", "a\\b");
    shell_free(&g_sh);
}

TEST(expand_special_parameters) {
    setup();
    EXPECT_FIELDS("$?", "7");
    EXPECT_FIELDS("$$", "4242");
    EXPECT_FIELDS("$0", "ember");
    EXPECT_FIELDS("$#", "0");
    char *args[] = {(char *)"one", (char *)"two"};
    shell_set_params(&g_sh, args, 2);
    EXPECT_FIELDS("$1-$2-$3", "one-two-");
    EXPECT_FIELDS("$#", "2");
    EXPECT_FIELDS("$@", "one|two");
    EXPECT_FIELDS("\"$*\"", "one two");
    shell_free(&g_sh);
}

TEST(expand_unquoted_results_are_split_on_ifs) {
    setup();
    EXPECT_FIELDS("$SPACED", "a|b|c");
    EXPECT_FIELDS("\"$SPACED\"", "a  b   c");
    EXPECT_FIELDS("x$SPACED", "xa|b|c");
    EXPECT_FIELDS("$SPACED-y", "a|b|c-y");
    shell_set(&g_sh, "IFS", ":");
    shell_set(&g_sh, "PATHLIKE", "/bin:/usr/bin::/opt");
    EXPECT_FIELDS("$PATHLIKE", "/bin|/usr/bin||/opt");
    shell_free(&g_sh);
}

TEST(expand_unset_and_empty_variables_vanish_unless_quoted) {
    setup();
    Vec v;
    vec_init(&v);
    expand_word_fields(&g_sh, "$NOPE", &v);
    CHECK_INT(v.len, 0);
    expand_word_fields(&g_sh, "$EMPTY", &v);
    CHECK_INT(v.len, 0);
    expand_word_fields(&g_sh, "\"$NOPE\"", &v);
    CHECK_INT(v.len, 1);
    vec_free_all(&v);
    shell_free(&g_sh);
}

TEST(expand_tilde_only_at_word_start) {
    setup();
    EXPECT_FIELDS("~", "/home/test");
    EXPECT_FIELDS("~/bin", "/home/test/bin");
    EXPECT_FIELDS("a~", "a~");
    EXPECT_FIELDS("~user", "~user");
    EXPECT_FIELDS("'~'", "~");
    shell_free(&g_sh);
}

TEST(expand_lone_dollar_is_literal) {
    setup();
    EXPECT_FIELDS("$", "$");
    EXPECT_FIELDS("a$", "a$");
    EXPECT_FIELDS("\"$ \"", "$ ");
    shell_free(&g_sh);
}

TEST(expand_string_mode_never_splits) {
    setup();
    char *s = expand_word_string(&g_sh, "$SPACED");
    CHECK_STR(s, "a  b   c");
    xfree(s);
    s = expand_word_string(&g_sh, "$NOPE");
    CHECK_STR(s, "");
    xfree(s);
    s = expand_word_string(&g_sh, "~/x");
    CHECK_STR(s, "/home/test/x");
    xfree(s);
    shell_free(&g_sh);
}

TEST(expand_words_concatenates_fields) {
    setup();
    Vec raw, out;
    vec_init(&raw);
    vec_init(&out);
    vec_push(&raw, xstrdup("echo"));
    vec_push(&raw, xstrdup("$SPACED"));
    vec_push(&raw, xstrdup("\"x y\""));
    expand_words(&g_sh, &raw, &out);
    CHECK_INT(out.len, 5);
    CHECK_STR(out.items[4], "x y");
    vec_free_all(&raw);
    vec_free_all(&out);
    shell_free(&g_sh);
}

TEST(expand_does_not_leak) {
    long before = xalloc_live();
    setup();
    char *a = fields("pre-$SPACED-\"$NAME\"-${HOME}-$?");
    xfree(a);
    shell_free(&g_sh);
    CHECK_INT(xalloc_live(), before);
}

TEST(expand_option_flags_parameter_is_empty_by_default) {
    setup();
    EXPECT_FIELDS("a$-b", "ab");
    shell_free(&g_sh);
}

TEST(expand_bad_substitution_sets_the_error_flag) {
    setup();
    char *r = fields("${}");
    CHECK_STR(r, "");
    xfree(r);
    CHECK_INT(g_sh.expand_error, 1);
    g_sh.expand_error = 0;
    r = fields("${1x}");
    xfree(r);
    CHECK_INT(g_sh.expand_error, 1);
    shell_free(&g_sh);
}

/* ---- day 3 ---------------------------------------------------------------- */

TEST(expand_default_and_alternate_operators) {
    setup();
    EXPECT_FIELDS("${UNSET:-d}", "d");
    EXPECT_FIELDS("${EMPTY:-d}", "d");
    EXPECT_FIELDS("${EMPTY-d}", "");
    EXPECT_FIELDS("${NAME:-d}", "world");
    EXPECT_FIELDS("${NAME:+alt}", "alt");
    EXPECT_FIELDS("${EMPTY:+alt}", "");
    EXPECT_FIELDS("${EMPTY+alt}", "alt");
    EXPECT_FIELDS("${UNSET+alt}", "");
    shell_free(&g_sh);
}

TEST(expand_assign_default_sets_the_variable) {
    setup();
    EXPECT_FIELDS("${NEWVAR:=made}", "made");
    CHECK_STR(shell_get(&g_sh, "NEWVAR"), "made");
    EXPECT_FIELDS("${NEWVAR:=other}", "made");
    shell_free(&g_sh);
}

TEST(expand_error_operator_flags_a_fatal_error) {
    setup();
    EXPECT_FIELDS("${NAME:?no}", "world");
    CHECK_INT(g_sh.expand_error, 0);
    char *r = fields("${UNSET:?gone}");
    xfree(r);
    CHECK_INT(g_sh.expand_error, 2);
    g_sh.expand_error = 0;
    shell_free(&g_sh);
}

TEST(expand_length_operator) {
    setup();
    EXPECT_FIELDS("${#NAME}", "5");
    EXPECT_FIELDS("${#EMPTY}", "0");
    EXPECT_FIELDS("${#UNSET}", "0");
    shell_set(&g_sh, "UTF", "h\xc3\xa9\xc3\xa9");
    EXPECT_FIELDS("${#UTF}", "3");
    char *args[] = {(char *)"a", (char *)"b", (char *)"c"};
    shell_set_params(&g_sh, args, 3);
    EXPECT_FIELDS("${#}", "3");
    EXPECT_FIELDS("${#@}", "3");
    shell_free(&g_sh);
}

TEST(expand_trim_operators) {
    setup();
    shell_set(&g_sh, "P", "/usr/local/bin/tool.tar.gz");
    EXPECT_FIELDS("${P#/}", "usr/local/bin/tool.tar.gz");
    EXPECT_FIELDS("${P#*/}", "usr/local/bin/tool.tar.gz");
    EXPECT_FIELDS("${P##*/}", "tool.tar.gz");
    EXPECT_FIELDS("${P%.gz}", "/usr/local/bin/tool.tar");
    EXPECT_FIELDS("${P%.*}", "/usr/local/bin/tool.tar");
    EXPECT_FIELDS("${P%%.*}", "/usr/local/bin/tool");
    EXPECT_FIELDS("${P%/*}", "/usr/local/bin");
    EXPECT_FIELDS("${P#zzz}", "/usr/local/bin/tool.tar.gz");
    EXPECT_FIELDS("${P%zzz}", "/usr/local/bin/tool.tar.gz");
    shell_free(&g_sh);
}

TEST(expand_trim_pattern_quoting) {
    setup();
    shell_set(&g_sh, "V", "a*b");
    EXPECT_FIELDS("\"${V#a*}\"", "*b");
    EXPECT_FIELDS("${V#\"a*\"}", "b");
    EXPECT_FIELDS("${V#a\\*}", "b");
    shell_free(&g_sh);
}

TEST(expand_nested_operators) {
    setup();
    EXPECT_FIELDS("${UNSET:-${NAME}}", "world");
    EXPECT_FIELDS("${UNSET:-${UNSET2:-deep}}", "deep");
    EXPECT_FIELDS("\"${UNSET:-a b}\"", "a b");
    EXPECT_FIELDS("${UNSET:-a b}", "a b");
    shell_free(&g_sh);
}

TEST(expand_at_gives_separate_fields_only_in_quotes) {
    setup();
    char *args[] = {(char *)"a b", (char *)"", (char *)"c"};
    shell_set_params(&g_sh, args, 3);
    EXPECT_FIELDS("\"$@\"", "a b||c");
    EXPECT_FIELDS("$@", "a|b|c");
    EXPECT_FIELDS("\"$*\"", "a b  c");
    EXPECT_FIELDS("x\"$@\"y", "xa b||cy");
    shell_free(&g_sh);
}

TEST(expand_quoted_at_with_no_parameters_vanishes) {
    setup();
    EXPECT_FIELDS("\"$@\"", "");
    EXPECT_FIELDS("x\"$@\"", "x");
    EXPECT_FIELDS("\"\"", "");
    shell_free(&g_sh);
}

TEST(expand_star_joins_with_the_first_ifs_character) {
    setup();
    char *args[] = {(char *)"a", (char *)"b"};
    shell_set_params(&g_sh, args, 2);
    shell_set(&g_sh, "IFS", ":");
    EXPECT_FIELDS("\"$*\"", "a:b");
    shell_set(&g_sh, "IFS", "");
    EXPECT_FIELDS("\"$*\"", "ab");
    shell_free(&g_sh);
}

TEST(expand_ifs_delimiter_rules) {
    setup();
    shell_set(&g_sh, "IFS", ":");
    shell_set(&g_sh, "V", "a::b:");
    EXPECT_FIELDS("$V", "a||b");
    shell_set(&g_sh, "V", ":a");
    EXPECT_FIELDS("$V", "|a");
    shell_set(&g_sh, "IFS", ": ");
    shell_set(&g_sh, "V", "  a : b  ");
    EXPECT_FIELDS("$V", "a|b");
    shell_set(&g_sh, "IFS", "");
    shell_set(&g_sh, "V", "a b");
    EXPECT_FIELDS("$V", "a b");
    shell_free(&g_sh);
}

TEST(expand_arithmetic_and_command_substitution) {
    setup();
    EXPECT_FIELDS("$((1+2*3))", "7");
    EXPECT_FIELDS("x$((2*3))y", "x6y");
    EXPECT_FIELDS("$(echo hi)", "hi");
    EXPECT_FIELDS("`echo tick`", "tick");
    EXPECT_FIELDS("\"$(printf 'a   b')\"", "a   b");
    EXPECT_FIELDS("$(echo a   b)", "a|b");
    EXPECT_FIELDS("$(echo $(echo n))", "n");
    shell_free(&g_sh);
}

TEST(expand_arithmetic_error_sets_the_flag) {
    setup();
    char *r = fields("$((1/0))");
    xfree(r);
    CHECK_INT(g_sh.expand_error, 1);
    g_sh.expand_error = 0;
    shell_free(&g_sh);
}

TEST(expand_command_substitution_status_is_recorded) {
    setup();
    g_sh.subst_ran = 0;
    char *r = fields("$(exit 4)");
    xfree(r);
    CHECK_INT(g_sh.subst_ran, 1);
    CHECK_INT(g_sh.subst_status, 4);
    shell_free(&g_sh);
}

TEST(expand_tilde_forms) {
    setup();
    EXPECT_FIELDS("~", "/home/test");
    EXPECT_FIELDS("~/x", "/home/test/x");
    EXPECT_FIELDS("\"~\"", "~");
    EXPECT_FIELDS("a~", "a~");
    EXPECT_FIELDS("~no-such-user-zzz", "~no-such-user-zzz");
    shell_free(&g_sh);
}

TEST(expand_heredoc_body_rules) {
    setup();
    char *r = expand_heredoc_body(&g_sh, "hi $NAME \"q\" 'q' \\$x \\\\ $((1+1))\n");
    CHECK_STR(r, "hi world \"q\" 'q' $x \\ 2\n");
    xfree(r);
    shell_free(&g_sh);
}

TEST(expand_word_pattern_escapes_quoted_characters) {
    setup();
    char *r = expand_word_pattern(&g_sh, "a*'?'\"[\"");
    CHECK_STR(r, "a*\\?\\[");
    xfree(r);
    shell_free(&g_sh);
}

TEST(expand_pattern_match_helper) {
    CHECK(pattern_match("a*", "abc"));
    CHECK(pattern_match("[a-c]x", "bx"));
    CHECK(!pattern_match("a?", "abc"));
    CHECK(pattern_match("*", ""));
    CHECK(pattern_match("[!a]b", "cb"));
}

static void touch_file(const char *name) {
    FILE *f = fopen(name, "w");
    if (f) fclose(f);
}

TEST(expand_globbing_uses_the_filesystem_and_respects_quotes) {
    setup();
    char dir[] = "/tmp/ember-glob-XXXXXX";
    CHECK(mkdtemp(dir) != NULL);
    char old[512];
    CHECK(getcwd(old, sizeof old) != NULL);
    CHECK(chdir(dir) == 0);
    touch_file("a.txt");
    touch_file("b.txt");
    touch_file(".hidden");
    EXPECT_FIELDS("*.txt", "a.txt|b.txt");
    EXPECT_FIELDS("*", "a.txt|b.txt");
    EXPECT_FIELDS(".h*", ".hidden");
    EXPECT_FIELDS("\"*.txt\"", "*.txt");
    EXPECT_FIELDS("\\*.txt", "*.txt");
    EXPECT_FIELDS("*.nope", "*.nope");
    shell_set(&g_sh, "PAT", "?.txt");
    EXPECT_FIELDS("$PAT", "a.txt|b.txt");
    EXPECT_FIELDS("\"$PAT\"", "?.txt");
    g_sh.noglob = 1;
    EXPECT_FIELDS("*.txt", "*.txt");
    g_sh.noglob = 0;
    unlink("a.txt");
    unlink("b.txt");
    unlink(".hidden");
    CHECK(chdir(old) == 0);
    rmdir(dir);
    shell_free(&g_sh);
}

TEST(expand_words_applies_brace_expansion_first) {
    setup();
    Vec raw, out;
    vec_init(&raw);
    vec_init(&out);
    vec_push(&raw, xstrdup("{a,b}$NAME"));
    vec_push(&raw, xstrdup("{1..3}"));
    expand_words(&g_sh, &raw, &out);
    CHECK_INT(out.len, 5);
    CHECK_STR(out.items[0], "aworld");
    CHECK_STR(out.items[1], "bworld");
    CHECK_STR(out.items[4], "3");
    vec_free_all(&raw);
    vec_free_all(&out);
    shell_free(&g_sh);
}
