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
