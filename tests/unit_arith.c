#include "arith.h"
#include "test.h"

static Shell g_sh;

static void setup(void) {
    char *envp[] = {(char *)"X=7", (char *)"EXPR=2+3", (char *)"EMPTY=", NULL};
    shell_init(&g_sh, envp, "ember");
}

static long ev(const char *expr) {
    long v = -999999;
    char *err = NULL;
    if (arith_eval(&g_sh, expr, &v, &err) != 0) {
        xfree(err);
        return -888888;
    }
    return v;
}

static int fails(const char *expr, const char *needle) {
    long v;
    char *err = NULL;
    int rc = arith_eval(&g_sh, expr, &v, &err);
    int ok = rc != 0 && err && strstr(err, needle) != NULL;
    xfree(err);
    return ok;
}

TEST(arith_constants_and_bases) {
    setup();
    CHECK_INT(ev("42"), 42);
    CHECK_INT(ev("0x1F"), 31);
    CHECK_INT(ev("017"), 15);
    CHECK_INT(ev("  7  "), 7);
    CHECK_INT(ev(""), 0);
    shell_free(&g_sh);
}

TEST(arith_precedence_and_parens) {
    setup();
    CHECK_INT(ev("1 + 2 * 3"), 7);
    CHECK_INT(ev("(1 + 2) * 3"), 9);
    CHECK_INT(ev("10 - 4 - 3"), 3);
    CHECK_INT(ev("2 * 3 % 4"), 2);
    CHECK_INT(ev("100 / 7"), 14);
    CHECK_INT(ev("-7 / 2"), -3);
    CHECK_INT(ev("-7 % 3"), -1);
    shell_free(&g_sh);
}

TEST(arith_unary_and_bitwise) {
    setup();
    CHECK_INT(ev("-(3)"), -3);
    CHECK_INT(ev("!0"), 1);
    CHECK_INT(ev("!5"), 0);
    CHECK_INT(ev("~0"), -1);
    CHECK_INT(ev("6 & 3"), 2);
    CHECK_INT(ev("6 | 3"), 7);
    CHECK_INT(ev("6 ^ 3"), 5);
    CHECK_INT(ev("1 << 4"), 16);
    CHECK_INT(ev("256 >> 4"), 16);
    shell_free(&g_sh);
}

TEST(arith_comparison_and_logic) {
    setup();
    CHECK_INT(ev("3 < 4"), 1);
    CHECK_INT(ev("3 >= 4"), 0);
    CHECK_INT(ev("3 == 3"), 1);
    CHECK_INT(ev("3 != 3"), 0);
    CHECK_INT(ev("1 && 0 || 1"), 1);
    CHECK_INT(ev("0 || 0"), 0);
    shell_free(&g_sh);
}

TEST(arith_ternary_is_lazy) {
    setup();
    CHECK_INT(ev("1 ? 10 : 20"), 10);
    CHECK_INT(ev("0 ? 10 : 20"), 20);
    CHECK_INT(ev("1 ? 5 : 1/0"), 5);
    CHECK_INT(ev("0 && 1/0"), 0);
    CHECK_INT(ev("1 || 1/0"), 1);
    shell_free(&g_sh);
}

TEST(arith_variables) {
    setup();
    CHECK_INT(ev("X * 2"), 14);
    CHECK_INT(ev("EXPR * 2"), 10);
    CHECK_INT(ev("EMPTY + 1"), 1);
    CHECK_INT(ev("UNSET_VAR + 1"), 1);
    shell_free(&g_sh);
}

TEST(arith_assignment_operators) {
    setup();
    CHECK_INT(ev("Y = 5"), 5);
    CHECK_STR(shell_get(&g_sh, "Y"), "5");
    CHECK_INT(ev("Y += 3"), 8);
    CHECK_INT(ev("Y *= 2"), 16);
    CHECK_INT(ev("Y <<= 1"), 32);
    CHECK_INT(ev("Y -= 2, Y + 1"), 31);
    CHECK_STR(shell_get(&g_sh, "Y"), "30");
    CHECK_INT(ev("A = B = 4"), 4);
    CHECK_STR(shell_get(&g_sh, "A"), "4");
    CHECK_STR(shell_get(&g_sh, "B"), "4");
    CHECK_INT(ev("0 ? (Z = 1) : 2"), 2);
    CHECK(shell_get(&g_sh, "Z") == NULL);
    shell_free(&g_sh);
}

TEST(arith_errors) {
    setup();
    CHECK(fails("1 / 0", "division by zero"));
    CHECK(fails("5 % 0", "division by zero"));
    CHECK(fails("1 +", "unexpected end"));
    CHECK(fails("(1 + 2", "missing )"));
    CHECK(fails("1 2", "syntax error"));
    CHECK(fails("12abc", "invalid number"));
    CHECK(fails("0x", "invalid number"));
    CHECK(fails("1 ? 2", "expected :"));
    shell_free(&g_sh);
}

TEST(arith_overflow_wraps_without_trapping) {
    setup();
    CHECK_INT(ev("9223372036854775807 + 1"), (-9223372036854775807LL - 1));
    CHECK_INT(ev("-9223372036854775807 - 2") == 9223372036854775807LL, 1);
    CHECK_INT(ev("(-9223372036854775807 - 1) / -1"), (-9223372036854775807LL - 1));
    shell_free(&g_sh);
}

TEST(arith_recursive_variable_is_bounded) {
    setup();
    shell_set(&g_sh, "LOOP", "LOOP + 1");
    CHECK(fails("LOOP", "recursion"));
    shell_free(&g_sh);
}
