#include "scan.h"
#include "test.h"

TEST(scan_paren_simple) {
    CHECK_INT(scan_paren_end("(abc)", 0), 5);
    CHECK_INT(scan_paren_end("x(abc)y", 1), 6);
    CHECK_INT(scan_paren_end("()", 0), 2);
}

TEST(scan_paren_nested) {
    CHECK_INT(scan_paren_end("(a (b) c)", 0), 9);
    CHECK_INT(scan_paren_end("(a $(b (c)) d)", 0), 14);
}

TEST(scan_paren_ignores_quoted_parens) {
    CHECK_INT(scan_paren_end("(echo \")\")", 0), 10);
    CHECK_INT(scan_paren_end("(echo ')')", 0), 10);
    CHECK_INT(scan_paren_end("(echo \\))", 0), 9);
    CHECK_INT(scan_paren_end("(echo `echo )`)", 0), 15);
}

TEST(scan_paren_unterminated) {
    CHECK_INT(scan_paren_end("(abc", 0), 0);
    CHECK_INT(scan_paren_end("(a 'b)", 0), 0);
    CHECK_INT(scan_paren_end("(a \"b)", 0), 0);
    CHECK_INT(scan_paren_end("(a (b)", 0), 0);
}

TEST(scan_brace_nested_and_quoted) {
    CHECK_INT(scan_brace_end("{a}", 0), 3);
    CHECK_INT(scan_brace_end("{a:-${b}}", 0), 9);
    CHECK_INT(scan_brace_end("{a:-\"}\"}", 0), 8);
    CHECK_INT(scan_brace_end("{a:-$(echo })}", 0), 14);
    CHECK_INT(scan_brace_end("{abc", 0), 0);
}

TEST(scan_backtick_end_handles_escapes) {
    CHECK_INT(scan_backtick_end("`ls`", 0), 4);
    CHECK_INT(scan_backtick_end("`echo \\`x\\``", 0), 12);
    CHECK_INT(scan_backtick_end("`open", 0), 0);
}

TEST(scan_dollar_end_variants) {
    CHECK_INT(scan_dollar_end("$(ls)", 0), 5);
    CHECK_INT(scan_dollar_end("$((1+2))", 0), 8);
    CHECK_INT(scan_dollar_end("${x}", 0), 4);
    CHECK_INT(scan_dollar_end("$x", 0), 1);
    CHECK_INT(scan_dollar_end("$(oops", 0), 0);
}
