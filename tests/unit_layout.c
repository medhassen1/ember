#include "layout.h"
#include "test.h"

TEST(layout_counts_code_points_not_bytes) {
    CHECK_INT(utf8_cols("abc", 3), 3);
    CHECK_INT(utf8_cols("h\xc3\xa9llo", 6), 5);   /* é is two bytes */
    CHECK_INT(utf8_cols("\xe2\x82\xac", 3), 1);   /* € is three */
    CHECK_INT(utf8_cols("abc", 0), 0);
}

TEST(layout_short_line_fits_on_one_row) {
    Layout l = layout_compute(6, "hello", 5, 5, 80);
    CHECK_INT(l.rows, 1);
    CHECK_INT(l.cursor_row, 0);
    CHECK_INT(l.cursor_col, 11);
    CHECK_INT(l.end_col, 11);
}

TEST(layout_long_line_wraps_onto_more_rows) {
    char text[200];
    for (int i = 0; i < 150; i++) text[i] = 'x';
    Layout l = layout_compute(10, text, 150, 150, 80);
    CHECK_INT(l.rows, 3);          /* 160 columns at width 80 end on row 2 */
    CHECK_INT(l.end_row, 2);
    CHECK_INT(l.end_col, 0);
    CHECK_INT(l.cursor_row, 2);
    Layout mid = layout_compute(10, text, 150, 80, 80);
    CHECK_INT(mid.cursor_row, 1);
    CHECK_INT(mid.cursor_col, 10);
}

TEST(layout_cursor_in_the_middle_of_a_wrapped_line) {
    char text[100];
    for (int i = 0; i < 100; i++) text[i] = 'y';
    Layout l = layout_compute(2, text, 100, 10, 40);
    CHECK_INT(l.rows, 3);
    CHECK_INT(l.cursor_row, 0);
    CHECK_INT(l.cursor_col, 12);
}

TEST(layout_exact_fit_pushes_the_end_to_the_next_row) {
    char text[80];
    for (int i = 0; i < 78; i++) text[i] = 'z';
    Layout l = layout_compute(2, text, 78, 78, 80);
    CHECK_INT(l.end_row, 1);
    CHECK_INT(l.end_col, 0);
    CHECK_INT(l.rows, 2);
}

TEST(layout_zero_width_defaults_to_eighty_and_clamps_cursor) {
    Layout l = layout_compute(0, "ab", 2, 99, 0);
    CHECK_INT(l.cursor_col, 2);
    CHECK_INT(l.rows, 1);
}

TEST(layout_multibyte_text_uses_code_point_columns) {
    const char *text = "caf\xc3\xa9";
    Layout l = layout_compute(1, text, 5, 5, 80);
    CHECK_INT(l.cursor_col, 5);
}
