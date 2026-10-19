#include "test.h"
#include "token.h"
#include "util.h"

/* Render tokens as "word:text" / operator names joined by spaces. */
static char *render(const char *src) {
    TokenList t;
    tokens_init(&t);
    char *err = tokenize(src, &t);
    Str out;
    str_init(&out);
    if (err) {
        str_printf(&out, "ERR:%s", err);
        xfree(err);
    } else {
        for (size_t i = 0; i + 1 < t.len; i++) {
            if (i) str_putc(&out, ' ');
            if (t.items[i].text) str_printf(&out, "%s", t.items[i].text);
            else str_puts(&out, token_type_name(t.items[i].type));
        }
    }
    tokens_free(&t);
    char *result = str_take(&out);
    str_free(&out);
    return result;
}

#define EXPECT_TOKENS(src, expected)        \
    do {                                    \
        char *_r = render(src);             \
        CHECK_STR(_r, expected);            \
        xfree(_r);                          \
    } while (0)

TEST(token_splits_words_on_blanks) {
    EXPECT_TOKENS("echo  hello\tworld", "echo hello world");
    EXPECT_TOKENS("", "");
    EXPECT_TOKENS("   ", "");
}

TEST(token_recognises_operators) {
    EXPECT_TOKENS("a|b", "a | b");
    EXPECT_TOKENS("a||b&&c", "a || b && c");
    EXPECT_TOKENS("a;b&", "a ; b &");
    EXPECT_TOKENS("a>b>>c<d", "a > b >> c < d");
    EXPECT_TOKENS("a>&b<&c", "a >& b <& c");
}

TEST(token_ionumber_requires_adjacent_redirect) {
    TokenList t;
    tokens_init(&t);
    char *err = tokenize("cmd 2>err 3<in 4 >out", &t);
    CHECK(err == NULL);
    CHECK_INT(t.items[1].type, T_IONUMBER);
    CHECK_STR(t.items[1].text, "2");
    CHECK_INT(t.items[4].type, T_IONUMBER);
    CHECK_STR(t.items[4].text, "3");
    CHECK_INT(t.items[7].type, T_WORD); /* "4" is a plain word: a blank separates it */
    tokens_free(&t);
}

TEST(token_keeps_quotes_in_raw_words) {
    EXPECT_TOKENS("echo 'a b' \"c d\"", "echo 'a b' \"c d\"");
    EXPECT_TOKENS("echo a\\ b", "echo a\\ b");
    EXPECT_TOKENS("echo \"a\\\"b\"", "echo \"a\\\"b\"");
}

TEST(token_quoted_operators_are_literal) {
    EXPECT_TOKENS("echo '|' \";\" \\&", "echo '|' \";\" \\&");
}

TEST(token_adjacent_quotes_form_one_word) {
    EXPECT_TOKENS("a'b'\"c\"d", "a'b'\"c\"d");
}

TEST(token_comments_and_newlines) {
    EXPECT_TOKENS("a # comment\nb", "a newline b");
    EXPECT_TOKENS("# only comment", "");
    EXPECT_TOKENS("a#b", "a#b");
    EXPECT_TOKENS("a\n\nb", "a newline newline b");
}

TEST(token_line_continuation) {
    EXPECT_TOKENS("ec\\\nho hi", "echo hi");
    EXPECT_TOKENS("a \\\n b", "a b");
}

TEST(token_reports_unterminated_quotes) {
    EXPECT_TOKENS("echo 'oops", "ERR:unterminated single quote");
    EXPECT_TOKENS("echo \"oops", "ERR:unterminated double quote");
}

TEST(token_splits_parentheses_and_double_semicolon) {
    EXPECT_TOKENS("(a)", "( a )");
    EXPECT_TOKENS("a;;b", "a ;; b");
    EXPECT_TOKENS("echo '(' \\( \"(\"", "echo '(' \\( \"(\"");
}

TEST(token_does_not_leak) {
    long before = xalloc_live();
    char *r = render("a | b > c 2>&1 ; d 'e f' && g");
    xfree(r);
    char *e = render("'broken");
    xfree(e);
    CHECK_INT(xalloc_live(), before);
}

TEST(token_command_substitution_stays_in_one_word) {
    TokenList t;
    tokens_init(&t);
    char *err = tokenize("echo $(echo \"a b\" | tr a b) tail", &t);
    CHECK(err == NULL);
    CHECK_INT(t.len, 4); /* echo, $(...), tail, EOF */
    CHECK_STR(t.items[1].text, "$(echo \"a b\" | tr a b)");
    tokens_free(&t);
}

TEST(token_backticks_and_braces_stay_in_one_word) {
    TokenList t;
    tokens_init(&t);
    CHECK(tokenize("a`echo x y`b ${v:-a b}c \"$(echo ')')\"", &t) == NULL);
    CHECK_INT(t.len, 4);
    CHECK_STR(t.items[0].text, "a`echo x y`b");
    CHECK_STR(t.items[1].text, "${v:-a b}c");
    CHECK_STR(t.items[2].text, "\"$(echo ')')\"");
    tokens_free(&t);
}

TEST(token_unterminated_substitutions_are_errors) {
    TokenList t;
    tokens_init(&t);
    char *err = tokenize("echo $(oops", &t);
    CHECK(err != NULL && strstr(err, "unterminated command substitution") != NULL);
    xfree(err);
    tokens_free(&t);
    tokens_init(&t);
    err = tokenize("echo `oops", &t);
    CHECK(err != NULL && strstr(err, "backquote") != NULL);
    xfree(err);
    tokens_free(&t);
    tokens_init(&t);
    err = tokenize("echo ${oops", &t);
    CHECK(err != NULL && strstr(err, "parameter expansion") != NULL);
    xfree(err);
    tokens_free(&t);
}

TEST(token_heredoc_body_replaces_the_delimiter_word) {
    TokenList t;
    tokens_init(&t);
    CHECK(tokenize("cat <<EOF\nline one\nline two\nEOF\necho after\n", &t) == NULL);
    /* cat, <<, body, NEWLINE, echo, after, NEWLINE, EOF */
    CHECK_INT(t.items[1].type, T_DLESS);
    CHECK_INT(t.items[2].type, T_WORD);
    CHECK_STR(t.items[2].text, "line one\nline two\n");
    CHECK_INT(t.items[2].flags, 0);
    CHECK_INT(t.items[3].type, T_NEWLINE);
    CHECK_STR(t.items[4].text, "echo");
    tokens_free(&t);
}

TEST(token_heredoc_quoted_delimiter_is_literal) {
    TokenList t;
    tokens_init(&t);
    CHECK(tokenize("cat <<'END'\n$x\nEND\n", &t) == NULL);
    CHECK_STR(t.items[2].text, "$x\n");
    CHECK_INT(t.items[2].flags, TF_QUOTED_DELIM);
    tokens_free(&t);
    tokens_init(&t);
    CHECK(tokenize("cat << \\E\"N\"D\nbody\nEND\n", &t) == NULL);
    CHECK_INT(t.items[2].flags, TF_QUOTED_DELIM);
    tokens_free(&t);
}

TEST(token_heredoc_dash_strips_leading_tabs) {
    TokenList t;
    tokens_init(&t);
    CHECK(tokenize("cat <<-EOF\n\t\tindented\n\tEOF\n", &t) == NULL);
    CHECK_INT(t.items[1].type, T_DLESSDASH);
    CHECK_STR(t.items[2].text, "indented\n");
    tokens_free(&t);
}

TEST(token_two_heredocs_on_one_line_read_in_order) {
    TokenList t;
    tokens_init(&t);
    CHECK(tokenize("cmd <<A <<B\nfirst\nA\nsecond\nB\n", &t) == NULL);
    CHECK_STR(t.items[2].text, "first\n");
    CHECK_STR(t.items[4].text, "second\n");
    tokens_free(&t);
}

TEST(token_heredoc_without_terminator_is_incomplete) {
    TokenList t;
    tokens_init(&t);
    char *err = tokenize("cat <<EOF\nno end\n", &t);
    CHECK(err != NULL && strstr(err, "unterminated here-document") != NULL);
    xfree(err);
    tokens_free(&t);
    tokens_init(&t);
    err = tokenize("cat <<EOF", &t);
    CHECK(err != NULL);
    xfree(err);
    tokens_free(&t);
}

TEST(token_here_string_operator) {
    TokenList t;
    tokens_init(&t);
    CHECK(tokenize("cat <<< word", &t) == NULL);
    CHECK_INT(t.items[1].type, T_TLESS);
    CHECK_INT(t.items[2].type, T_WORD);
    tokens_free(&t);
}

TEST(token_heredoc_empty_body_and_blank_lines) {
    TokenList t;
    tokens_init(&t);
    CHECK(tokenize("cat <<EOF\nEOF\n", &t) == NULL);
    CHECK_STR(t.items[2].text, "");
    tokens_free(&t);
    tokens_init(&t);
    CHECK(tokenize("cat <<EOF\n\n\nx\nEOF\n", &t) == NULL);
    CHECK_STR(t.items[2].text, "\n\nx\n");
    tokens_free(&t);
}
