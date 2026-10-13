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

TEST(token_rejects_unquoted_parentheses) {
    EXPECT_TOKENS("echo (", "ERR:syntax error near unexpected token `('");
    EXPECT_TOKENS("a ) b", "ERR:syntax error near unexpected token `)'");
    EXPECT_TOKENS("echo $(date)", "ERR:command substitution is not supported yet");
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
