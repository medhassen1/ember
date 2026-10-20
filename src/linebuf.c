#include "linebuf.h"

#include <ctype.h>
#include <string.h>

void linebuf_init(LineBuf *b) {
    str_init(&b->text);
    str_init(&b->killed);
    b->cursor = 0;
}

void linebuf_free(LineBuf *b) {
    str_free(&b->text);
    str_free(&b->killed);
    b->cursor = 0;
}

static int is_continuation(char c) {
    return ((unsigned char)c & 0xC0) == 0x80;
}

/* Start of the character before byte offset `i`. */
static size_t prev_boundary(const LineBuf *b, size_t i) {
    if (i == 0) return 0;
    i--;
    while (i > 0 && is_continuation(b->text.data[i])) i--;
    return i;
}

/* Start of the character after the one beginning at `i`. */
static size_t next_boundary(const LineBuf *b, size_t i) {
    if (i >= b->text.len) return b->text.len;
    i++;
    while (i < b->text.len && is_continuation(b->text.data[i])) i++;
    return i;
}

void linebuf_set(LineBuf *b, const char *text) {
    str_clear(&b->text);
    str_puts(&b->text, text);
    b->cursor = b->text.len;
}

void linebuf_insert(LineBuf *b, char c) {
    str_putc(&b->text, c); /* grow by one, then shift the tail right */
    memmove(b->text.data + b->cursor + 1, b->text.data + b->cursor, b->text.len - b->cursor - 1);
    b->text.data[b->cursor++] = c;
}

static void erase_range(LineBuf *b, size_t from, size_t to) {
    memmove(b->text.data + from, b->text.data + to, b->text.len - to + 1);
    b->text.len -= to - from;
}

void linebuf_backspace(LineBuf *b) {
    if (b->cursor == 0) return;
    size_t from = prev_boundary(b, b->cursor);
    erase_range(b, from, b->cursor);
    b->cursor = from;
}

void linebuf_delete(LineBuf *b) {
    if (b->cursor >= b->text.len) return;
    erase_range(b, b->cursor, next_boundary(b, b->cursor));
}

void linebuf_left(LineBuf *b) {
    b->cursor = prev_boundary(b, b->cursor);
}

void linebuf_right(LineBuf *b) {
    b->cursor = next_boundary(b, b->cursor);
}

void linebuf_home(LineBuf *b) {
    b->cursor = 0;
}

void linebuf_end(LineBuf *b) {
    b->cursor = b->text.len;
}

/* Remove [from, to) and remember it for yanking (when non-empty). */
static void kill_range(LineBuf *b, size_t from, size_t to) {
    if (to <= from) return;
    str_clear(&b->killed);
    str_putn(&b->killed, b->text.data + from, to - from);
    erase_range(b, from, to);
}

void linebuf_kill_to_end(LineBuf *b) {
    kill_range(b, b->cursor, b->text.len);
}

void linebuf_kill_to_start(LineBuf *b) {
    kill_range(b, 0, b->cursor);
    b->cursor = 0;
}

void linebuf_kill_word(LineBuf *b) {
    size_t i = b->cursor;
    while (i > 0 && isspace((unsigned char)b->text.data[i - 1])) i--;
    while (i > 0 && !isspace((unsigned char)b->text.data[i - 1])) i--;
    kill_range(b, i, b->cursor);
    b->cursor = i;
}

void linebuf_transpose(LineBuf *b) {
    if (b->text.len < 2 || b->cursor == 0) return;
    if (b->cursor == b->text.len) b->cursor = prev_boundary(b, b->cursor);
    size_t left = prev_boundary(b, b->cursor);
    size_t right_end = next_boundary(b, b->cursor);
    size_t llen = b->cursor - left, rlen = right_end - b->cursor;
    char *tmp = xmalloc(llen + rlen);
    memcpy(tmp, b->text.data + b->cursor, rlen);
    memcpy(tmp + rlen, b->text.data + left, llen);
    memcpy(b->text.data + left, tmp, llen + rlen);
    xfree(tmp);
    b->cursor = right_end;
}

void linebuf_word_left(LineBuf *b) {
    size_t i = b->cursor;
    while (i > 0 && isspace((unsigned char)b->text.data[i - 1])) i--;
    while (i > 0 && !isspace((unsigned char)b->text.data[i - 1])) i--;
    b->cursor = i;
}

void linebuf_word_right(LineBuf *b) {
    size_t i = b->cursor;
    while (i < b->text.len && isspace((unsigned char)b->text.data[i])) i++;
    while (i < b->text.len && !isspace((unsigned char)b->text.data[i])) i++;
    b->cursor = i;
}

void linebuf_kill_word_forward(LineBuf *b) {
    size_t save = b->cursor;
    linebuf_word_right(b);
    size_t to = b->cursor;
    b->cursor = save;
    kill_range(b, save, to);
}

void linebuf_insert_str(LineBuf *b, const char *s) {
    for (; *s; s++) linebuf_insert(b, *s);
}

void linebuf_yank(LineBuf *b) {
    if (b->killed.len) linebuf_insert_str(b, b->killed.data);
}

void linebuf_replace(LineBuf *b, size_t start, size_t end, const char *s) {
    if (end > b->text.len) end = b->text.len;
    if (start > end) start = end;
    char *tail = xstrdup(b->text.data + end);
    b->text.len = start;
    b->text.data[start] = '\0';
    str_puts(&b->text, s);
    b->cursor = b->text.len;
    str_puts(&b->text, tail);
    xfree(tail);
}
