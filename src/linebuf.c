#include "linebuf.h"

#include <ctype.h>
#include <string.h>

void linebuf_init(LineBuf *b) {
    str_init(&b->text);
    b->cursor = 0;
}

void linebuf_free(LineBuf *b) {
    str_free(&b->text);
    b->cursor = 0;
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
    erase_range(b, b->cursor - 1, b->cursor);
    b->cursor--;
}

void linebuf_delete(LineBuf *b) {
    if (b->cursor >= b->text.len) return;
    erase_range(b, b->cursor, b->cursor + 1);
}
