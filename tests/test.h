#ifndef EMBER_TEST_H
#define EMBER_TEST_H

#include <stdio.h>
#include <string.h>

typedef void (*TestFn)(void);

void test_register(const char *name, TestFn fn);
void test_fail(const char *file, int line, const char *msg);
extern int g_test_failed;

#define TEST(name)                                                       \
    static void name(void);                                              \
    __attribute__((constructor)) static void register_##name(void) {     \
        test_register(#name, name);                                      \
    }                                                                    \
    static void name(void)

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            test_fail(__FILE__, __LINE__, #cond);                        \
            return;                                                      \
        }                                                                \
    } while (0)

#define CHECK_INT(a, b)                                                  \
    do {                                                                 \
        long long _a = (long long)(a), _b = (long long)(b);              \
        if (_a != _b) {                                                  \
            char _m[160];                                                \
            snprintf(_m, sizeof _m, "%s == %s (%lld != %lld)", #a, #b, _a, _b); \
            test_fail(__FILE__, __LINE__, _m);                           \
            return;                                                      \
        }                                                                \
    } while (0)

#define CHECK_STR(a, b)                                                  \
    do {                                                                 \
        const char *_a = (a), *_b = (b);                                 \
        if (!_a || !_b || strcmp(_a, _b) != 0) {                         \
            char _m[256];                                                \
            snprintf(_m, sizeof _m, "%s == %s (\"%s\" != \"%s\")", #a, #b, \
                     _a ? _a : "(null)", _b ? _b : "(null)");            \
            test_fail(__FILE__, __LINE__, _m);                           \
            return;                                                      \
        }                                                                \
    } while (0)

#endif
