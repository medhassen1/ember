#include "test.h"

#include <stdlib.h>

#define MAX_TESTS 512

static struct {
    const char *name;
    TestFn fn;
} g_tests[MAX_TESTS];
static int g_count;
int g_test_failed;
static int g_failures;

void test_register(const char *name, TestFn fn) {
    if (g_count < MAX_TESTS) {
        g_tests[g_count].name = name;
        g_tests[g_count].fn = fn;
        g_count++;
    }
}

void test_fail(const char *file, int line, const char *msg) {
    g_test_failed = 1;
    printf("  FAIL %s:%d: %s\n", file, line, msg);
}

int main(int argc, char **argv) {
    const char *filter = argc > 1 ? argv[1] : NULL;
    int ran = 0;
    for (int i = 0; i < g_count; i++) {
        if (filter && !strstr(g_tests[i].name, filter)) continue;
        g_test_failed = 0;
        g_tests[i].fn();
        ran++;
        if (g_test_failed) {
            g_failures++;
            printf("not ok  %s\n", g_tests[i].name);
        }
    }
    printf("%d tests, %d failed\n", ran, g_failures);
    return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
