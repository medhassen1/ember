#include "layout.h"

size_t utf8_cols(const char *s, size_t n) {
    size_t cols = 0;
    for (size_t i = 0; i < n; i++) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) cols++;
    }
    return cols;
}

Layout layout_compute(size_t prompt_cols, const char *text, size_t len, size_t cursor, size_t width) {
    if (width == 0) width = 80;
    if (cursor > len) cursor = len;
    size_t end = prompt_cols + utf8_cols(text, len);
    size_t at = prompt_cols + utf8_cols(text, cursor);
    Layout l;
    l.end_row = end / width;
    l.end_col = end % width;
    l.rows = l.end_row + 1;
    l.cursor_row = at / width;
    l.cursor_col = at % width;
    return l;
}

size_t prompt_columns(const char *prompt) {
    size_t cols = 0;
    for (const char *p = prompt; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '\n') {
            cols = 0;
        } else if (c == 0x1b && p[1] == '[') {
            p += 2;
            while (*p && !((*p >= '@' && *p <= '~'))) p++;
            if (!*p) break;
        } else if ((c & 0xC0) != 0x80 && c >= 32) {
            cols++;
        }
    }
    return cols;
}

size_t prompt_extra_rows(const char *prompt) {
    size_t n = 0;
    for (const char *p = prompt; *p; p++) {
        if (*p == '\n') n++;
    }
    return n;
}
