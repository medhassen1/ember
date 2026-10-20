#ifndef EMBER_LINEBUF_H
#define EMBER_LINEBUF_H

#include "util.h"

/* Editable text with a cursor. Pure data structure: no terminal I/O, so the
 * editing rules can be unit-tested. Offsets are in bytes, but
 * cursor movement and deletion step over whole UTF-8 characters. */
typedef struct {
    Str text;
    size_t cursor;
    Str killed;   /* most recently killed text, for yanking */
} LineBuf;

void linebuf_init(LineBuf *b);
void linebuf_free(LineBuf *b);
void linebuf_set(LineBuf *b, const char *text); /* replaces text, cursor at end */
void linebuf_insert(LineBuf *b, char c);
void linebuf_backspace(LineBuf *b);
void linebuf_delete(LineBuf *b);
void linebuf_left(LineBuf *b);
void linebuf_right(LineBuf *b);
void linebuf_home(LineBuf *b);
void linebuf_end(LineBuf *b);
void linebuf_kill_to_end(LineBuf *b);   /* Ctrl-K */
void linebuf_kill_to_start(LineBuf *b); /* Ctrl-U */
void linebuf_kill_word(LineBuf *b);     /* Ctrl-W */
void linebuf_transpose(LineBuf *b);     /* Ctrl-T */
void linebuf_word_left(LineBuf *b);     /* Alt-B, Ctrl-Left */
void linebuf_word_right(LineBuf *b);    /* Alt-F, Ctrl-Right */
void linebuf_kill_word_forward(LineBuf *b); /* Alt-D */
void linebuf_yank(LineBuf *b);          /* Ctrl-Y: reinsert the last kill */
void linebuf_insert_str(LineBuf *b, const char *s); /* insert text at the cursor */
/* Replace bytes [start, end) with `s` and put the cursor after it. */
void linebuf_replace(LineBuf *b, size_t start, size_t end, const char *s);

#endif
