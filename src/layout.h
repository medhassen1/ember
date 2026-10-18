#ifndef EMBER_LAYOUT_H
#define EMBER_LAYOUT_H

#include <stddef.h>

/* Where a prompt plus an edited line land on a terminal `width` columns wide.
 * Pure arithmetic so it can be tested without a terminal. */
typedef struct {
    size_t rows;        /* screen rows the prompt and line occupy */
    size_t end_row;     /* row (from 0) where the last character leaves the cursor */
    size_t end_col;
    size_t cursor_row;  /* row and column of the edit cursor */
    size_t cursor_col;
} Layout;

/* Columns used by the first `n` bytes of UTF-8 text: one per code point. */
size_t utf8_cols(const char *s, size_t n);

/* Visible columns of the last line of a prompt: escape sequences such as
 * colour codes take no space and each UTF-8 code point takes one. */
size_t prompt_columns(const char *prompt);

/* Newlines inside a prompt; a multi-line prompt occupies that many extra rows. */
size_t prompt_extra_rows(const char *prompt);

/* `cursor` is a byte offset into `text` (length `len`). A width of 0 is
 * treated as 80. */
Layout layout_compute(size_t prompt_cols, const char *text, size_t len, size_t cursor, size_t width);

#endif
