#include "brace.h"
#include "test.h"
#include "util.h"

static char *expand(const char *raw) {
    Vec v;
    vec_init(&v);
    brace_expand(raw, &v);
    Str s;
    str_init(&s);
    for (size_t i = 0; i < v.len; i++) {
        if (i) str_putc(&s, ' ');
        str_puts(&s, v.items[i]);
    }
    char *out = str_take(&s);
    str_free(&s);
    vec_free_all(&v);
    return out;
}

#define EXPECT(raw, expected)  \
    do {                       \
        char *_r = expand(raw); \
        CHECK_STR(_r, expected); \
        xfree(_r);             \
    } while (0)

TEST(brace_comma_lists) {
    EXPECT("a{b,c}d", "abd acd");
    EXPECT("{x,y,z}", "x y z");
    EXPECT("pre{1,2}post", "pre1post pre2post");
    EXPECT("{,a}", " a");
}

TEST(brace_nested_and_multiple) {
    EXPECT("{a,b{c,d}}", "a bc bd");
    EXPECT("{a,b}{1,2}", "a1 a2 b1 b2");
    EXPECT("x{a,b}y{1,2}z", "xay1z xay2z xby1z xby2z");
}

TEST(brace_numeric_sequences) {
    EXPECT("{1..5}", "1 2 3 4 5");
    EXPECT("{5..1}", "5 4 3 2 1");
    EXPECT("{-2..2}", "-2 -1 0 1 2");
    EXPECT("{1..10..3}", "1 4 7 10");
    EXPECT("{10..1..4}", "10 6 2");
    EXPECT("{01..03}", "01 02 03");
    EXPECT("f{08..11}", "f08 f09 f10 f11");
}

TEST(brace_letter_sequences) {
    EXPECT("{a..e}", "a b c d e");
    EXPECT("{e..a..2}", "e c a");
    EXPECT("{A..C}", "A B C");
}

TEST(brace_left_alone) {
    EXPECT("plain", "plain");
    EXPECT("{}", "{}");
    EXPECT("{a}", "{a}");
    EXPECT("{a,b", "{a,b");
    EXPECT("a}b", "a}b");
    EXPECT("${x}", "${x}");
    EXPECT("{1..a}", "{1..a}");
    EXPECT("{1..2..0}", "{1..2..0}");
}

TEST(brace_respects_quotes_and_escapes) {
    EXPECT("'{a,b}'", "'{a,b}'");
    EXPECT("\"{a,b}\"", "\"{a,b}\"");
    EXPECT("\\{a,b}", "\\{a,b}");
    EXPECT("{a,\"b,c\"}", "a \"b,c\"");
    EXPECT("${v:-{a,b}}{1,2}", "${v:-{a,b}}1 ${v:-{a,b}}2");
}

TEST(brace_inner_braces_without_commas_stay) {
    EXPECT("{{a,b}}", "{a} {b}");
}

TEST(brace_huge_sequences_are_refused) {
    EXPECT("{1..9999999}", "{1..9999999}");
}
