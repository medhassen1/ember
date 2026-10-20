#include "linebuf.h"
#include "test.h"
#include "util.h"

static void type(LineBuf *b, const char *s) {
    for (; *s; s++) linebuf_insert(b, *s);
}

TEST(linebuf_typing_appends) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "hello");
    CHECK_STR(b.text.data, "hello");
    CHECK_INT(b.cursor, 5);
    linebuf_free(&b);
}

TEST(linebuf_insert_in_the_middle) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "helo");
    linebuf_left(&b);
    linebuf_insert(&b, 'l');
    CHECK_STR(b.text.data, "hello");
    CHECK_INT(b.cursor, 4);
    linebuf_free(&b);
}

TEST(linebuf_backspace_and_delete) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "abcd");
    linebuf_backspace(&b);
    CHECK_STR(b.text.data, "abc");
    linebuf_home(&b);
    linebuf_backspace(&b); /* no-op at start */
    CHECK_STR(b.text.data, "abc");
    linebuf_delete(&b);
    CHECK_STR(b.text.data, "bc");
    linebuf_end(&b);
    linebuf_delete(&b); /* no-op at end */
    CHECK_STR(b.text.data, "bc");
    linebuf_free(&b);
}

TEST(linebuf_cursor_is_clamped) {
    LineBuf b;
    linebuf_init(&b);
    linebuf_left(&b);
    CHECK_INT(b.cursor, 0);
    type(&b, "ab");
    linebuf_right(&b);
    CHECK_INT(b.cursor, 2);
    linebuf_home(&b);
    CHECK_INT(b.cursor, 0);
    linebuf_end(&b);
    CHECK_INT(b.cursor, 2);
    linebuf_free(&b);
}

TEST(linebuf_kill_to_end_and_start) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "one two three");
    for (int i = 0; i < 6; i++) linebuf_left(&b);
    linebuf_kill_to_end(&b);
    CHECK_STR(b.text.data, "one two");
    linebuf_kill_to_start(&b);
    CHECK_STR(b.text.data, "");
    CHECK_INT(b.cursor, 0);
    linebuf_free(&b);
}

TEST(linebuf_kill_word_backwards) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "git commit  ");
    linebuf_kill_word(&b);
    CHECK_STR(b.text.data, "git ");
    linebuf_kill_word(&b);
    CHECK_STR(b.text.data, "");
    linebuf_kill_word(&b);
    CHECK_STR(b.text.data, "");
    linebuf_free(&b);
}

TEST(linebuf_transpose_swaps_characters) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "abc");
    linebuf_transpose(&b); /* at end: swaps the last two */
    CHECK_STR(b.text.data, "acb");
    linebuf_home(&b);
    linebuf_transpose(&b); /* at start: no-op */
    CHECK_STR(b.text.data, "acb");
    linebuf_right(&b);
    linebuf_transpose(&b);
    CHECK_STR(b.text.data, "cab");
    linebuf_free(&b);
}

TEST(linebuf_set_replaces_text) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "old");
    linebuf_set(&b, "brand new");
    CHECK_STR(b.text.data, "brand new");
    CHECK_INT(b.cursor, 9);
    linebuf_free(&b);
}

TEST(linebuf_does_not_leak) {
    long before = xalloc_live();
    LineBuf b;
    linebuf_init(&b);
    type(&b, "some text that grows past the initial capacity of sixteen bytes");
    linebuf_kill_word(&b);
    linebuf_free(&b);
    CHECK_INT(xalloc_live(), before);
}

TEST(linebuf_moves_over_whole_utf8_characters) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "a\xc3\xa9z"); /* a é z */
    CHECK_INT(b.cursor, 4);
    linebuf_left(&b);
    CHECK_INT(b.cursor, 3);
    linebuf_left(&b);
    CHECK_INT(b.cursor, 1); /* jumped over both bytes of é */
    linebuf_right(&b);
    CHECK_INT(b.cursor, 3);
    linebuf_free(&b);
}

TEST(linebuf_deletes_whole_utf8_characters) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "x\xe2\x82\xac" "y"); /* x € y */
    linebuf_left(&b);
    linebuf_backspace(&b);
    CHECK_STR(b.text.data, "xy");
    CHECK_INT(b.cursor, 1);
    linebuf_free(&b);
    linebuf_init(&b);
    type(&b, "\xc3\xa9\xc3\xa9");
    linebuf_home(&b);
    linebuf_delete(&b);
    CHECK_STR(b.text.data, "\xc3\xa9");
    linebuf_free(&b);
}

TEST(linebuf_transposes_multibyte_characters) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "\xc3\xa9x");
    linebuf_transpose(&b);
    CHECK_STR(b.text.data, "x\xc3\xa9");
    linebuf_free(&b);
}

TEST(linebuf_moves_by_words) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "one two  three");
    linebuf_word_left(&b);
    CHECK_INT(b.cursor, 9);
    linebuf_word_left(&b);
    CHECK_INT(b.cursor, 4);
    linebuf_word_left(&b);
    linebuf_word_left(&b);
    CHECK_INT(b.cursor, 0);
    linebuf_word_right(&b);
    CHECK_INT(b.cursor, 3);
    linebuf_word_right(&b);
    CHECK_INT(b.cursor, 7);
    linebuf_end(&b);
    linebuf_word_right(&b);
    CHECK_INT(b.cursor, 14);
    linebuf_free(&b);
}

TEST(linebuf_kill_word_forward_removes_to_the_end_of_the_word) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "alpha beta gamma");
    linebuf_home(&b);
    linebuf_word_right(&b);
    linebuf_kill_word_forward(&b);
    CHECK_STR(b.text.data, "alpha gamma");
    CHECK_INT(b.cursor, 5);
    linebuf_free(&b);
}

TEST(linebuf_yank_reinserts_the_last_kill) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "keep this");
    linebuf_kill_word(&b);
    CHECK_STR(b.text.data, "keep ");
    linebuf_home(&b);
    linebuf_yank(&b);
    CHECK_STR(b.text.data, "thiskeep ");
    CHECK_INT(b.cursor, 4);
    linebuf_free(&b);
}

TEST(linebuf_yank_with_nothing_killed_does_nothing) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "abc");
    linebuf_yank(&b);
    CHECK_STR(b.text.data, "abc");
    linebuf_free(&b);
}

TEST(linebuf_kill_to_end_and_start_feed_the_yank_buffer) {
    LineBuf b;
    linebuf_init(&b);
    type(&b, "abcdef");
    linebuf_left(&b);
    linebuf_left(&b);
    linebuf_kill_to_end(&b);
    CHECK_STR(b.killed.data, "ef");
    linebuf_kill_to_start(&b);
    CHECK_STR(b.killed.data, "abcd");
    CHECK_STR(b.text.data, "");
    linebuf_free(&b);
}

TEST(linebuf_replace_range_moves_the_cursor_after_the_new_text) {
    LineBuf b;
    linebuf_init(&b);
    linebuf_set(&b, "cat al rest");
    linebuf_replace(&b, 4, 6, "alpha.txt");
    CHECK_STR(b.text.data, "cat alpha.txt rest");
    CHECK_INT(b.cursor, 13);
    linebuf_replace(&b, 0, 3, "ls");
    CHECK_STR(b.text.data, "ls alpha.txt rest");
    linebuf_replace(&b, 100, 200, "!");
    CHECK_STR(b.text.data, "ls alpha.txt rest!");
    linebuf_free(&b);
}
