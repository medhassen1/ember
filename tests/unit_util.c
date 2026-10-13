#include "test.h"
#include "util.h"

TEST(str_appends_and_grows) {
    Str s;
    str_init(&s);
    for (int i = 0; i < 100; i++) str_putc(&s, (char)('a' + i % 26));
    CHECK_INT(s.len, 100);
    CHECK(s.data[100] == '\0');
    str_puts(&s, "-tail");
    CHECK_INT(s.len, 105);
    str_free(&s);
}

TEST(str_printf_formats) {
    Str s;
    str_init(&s);
    str_printf(&s, "%d-%s", 42, "x");
    str_printf(&s, "/%03d", 7);
    CHECK_STR(s.data, "42-x/007");
    str_free(&s);
}

TEST(str_take_resets_buffer) {
    Str s;
    str_init(&s);
    str_puts(&s, "hello");
    char *taken = str_take(&s);
    CHECK_STR(taken, "hello");
    CHECK_INT(s.len, 0);
    str_puts(&s, "again");
    CHECK_STR(s.data, "again");
    xfree(taken);
    str_free(&s);
}

TEST(vec_push_pop_remove) {
    Vec v;
    vec_init(&v);
    for (int i = 0; i < 20; i++) vec_push(&v, xstrdup("x"));
    CHECK_INT(v.len, 20);
    xfree(vec_pop(&v));
    xfree(v.items[3]);
    vec_remove(&v, 3);
    CHECK_INT(v.len, 18);
    vec_free_all(&v);
    CHECK_INT(v.len, 0);
}

TEST(vec_to_argv_is_null_terminated) {
    Vec v;
    vec_init(&v);
    vec_push(&v, xstrdup("ls"));
    vec_push(&v, xstrdup("-l"));
    char **argv = vec_to_argv(&v);
    CHECK_STR(argv[0], "ls");
    CHECK_STR(argv[1], "-l");
    CHECK(argv[2] == NULL);
    xfree(argv);
    vec_free_all(&v);
}

TEST(allocation_counter_balances) {
    long before = xalloc_live();
    char *a = xstrdup("abc");
    char *b = xstrndup("abcdef", 3);
    CHECK_STR(b, "abc");
    CHECK_INT(xalloc_live(), before + 2);
    xfree(a);
    xfree(b);
    xfree(NULL);
    CHECK_INT(xalloc_live(), before);
}
