#include "history.h"
#include "test.h"
#include "util.h"

TEST(history_stores_in_order) {
    History h;
    history_init(&h);
    CHECK(history_add(&h, "ls"));
    CHECK(history_add(&h, "pwd"));
    CHECK_INT(history_len(&h), 2);
    CHECK_STR(history_get(&h, 0), "ls");
    CHECK_STR(history_get(&h, 1), "pwd");
    CHECK(history_get(&h, 2) == NULL);
    history_free(&h);
}

TEST(history_ignores_blank_and_repeated_lines) {
    History h;
    history_init(&h);
    CHECK(!history_add(&h, ""));
    CHECK(!history_add(&h, "   \t"));
    CHECK(history_add(&h, "echo a"));
    CHECK(!history_add(&h, "echo a"));
    CHECK(history_add(&h, "echo b"));
    CHECK(history_add(&h, "echo a"));
    CHECK_INT(history_len(&h), 3);
    history_free(&h);
}

TEST(history_wraps_and_keeps_numbers_monotonic) {
    History h;
    history_init(&h);
    char buf[32];
    for (int i = 0; i < HISTORY_MAX + 5; i++) {
        snprintf(buf, sizeof buf, "cmd %d", i);
        history_add(&h, buf);
    }
    CHECK_INT(history_len(&h), HISTORY_MAX);
    CHECK_STR(history_get(&h, 0), "cmd 5");
    CHECK_INT(history_number(&h, 0), 6);
    snprintf(buf, sizeof buf, "cmd %d", HISTORY_MAX + 4);
    CHECK_STR(history_get(&h, HISTORY_MAX - 1), buf);
    CHECK_INT(history_number(&h, HISTORY_MAX - 1), HISTORY_MAX + 5);
    history_free(&h);
}

TEST(history_clear_releases_everything) {
    long before = xalloc_live();
    History h;
    history_init(&h);
    for (int i = 0; i < 50; i++) {
        char buf[16];
        snprintf(buf, sizeof buf, "c%d", i);
        history_add(&h, buf);
    }
    history_clear(&h);
    CHECK_INT(history_len(&h), 0);
    CHECK_INT(xalloc_live(), before);
    CHECK(history_add(&h, "after"));
    CHECK_STR(history_get(&h, 0), "after");
    history_free(&h);
}

TEST(history_search_back_finds_newest_match_first) {
    History h;
    history_init(&h);
    history_add(&h, "ls -l");
    history_add(&h, "make test");
    history_add(&h, "ls /tmp");
    history_add(&h, "echo hi");
    CHECK_INT(history_search_back(&h, "ls", history_len(&h)), 2);
    CHECK_INT(history_search_back(&h, "ls", 2), 0);
    CHECK_INT(history_search_back(&h, "ls", 0), (size_t)-1);
    CHECK_INT(history_search_back(&h, "test", history_len(&h)), 1);
    CHECK_INT(history_search_back(&h, "nomatch", history_len(&h)), (size_t)-1);
    CHECK_INT(history_search_back(&h, "", history_len(&h)), (size_t)-1);
    CHECK_INT(history_search_back(&h, "ls", 999), 2);
    history_free(&h);
}

TEST(history_search_back_matches_substrings_anywhere) {
    History h;
    history_init(&h);
    history_add(&h, "git commit -m message");
    CHECK_INT(history_search_back(&h, "commit", 1), 0);
    CHECK_INT(history_search_back(&h, "mess", 1), 0);
    history_free(&h);
}
