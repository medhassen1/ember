#include "lineedit.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "linebuf.h"

static char *read_plain(const char *prompt) {
    fputs(prompt, stdout);
    fflush(stdout);
    char *line = NULL;
    size_t cap = 0;
    ssize_t n = getline(&line, &cap, stdin);
    if (n < 0) {
        free(line);
        return NULL;
    }
    if (n > 0 && line[n - 1] == '\n') line[n - 1] = '\0';
    char *out = xstrdup(line);
    free(line);
    return out;
}

static int read_byte(void) {
    unsigned char c;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n == 1) return c;
        if (n == 0) return -1;
        if (errno != EINTR) return -1;
    }
}

static void redraw(const char *prompt, const LineBuf *b) {
    Str out;
    str_init(&out);
    str_puts(&out, "\r");
    str_puts(&out, prompt);
    str_putn(&out, b->text.data, b->text.len);
    str_puts(&out, "\x1b[K\r");
    size_t col = strlen(prompt) + b->cursor;
    if (col > 0) str_printf(&out, "\x1b[%zuC", col);
    ssize_t ignored = write(STDOUT_FILENO, out.data, out.len);
    (void)ignored;
    str_free(&out);
}

typedef enum { KEY_NONE, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_DELETE } Key;

/* Decode the tail of an escape sequence after ESC has been read. */
static Key read_escape(void) {
    int c = read_byte();
    if (c == 'O') {
        c = read_byte();
        return c == 'H' ? KEY_HOME : c == 'F' ? KEY_END : KEY_NONE;
    }
    if (c != '[') return KEY_NONE;
    c = read_byte();
    switch (c) {
    case 'A': return KEY_UP;
    case 'B': return KEY_DOWN;
    case 'C': return KEY_RIGHT;
    case 'D': return KEY_LEFT;
    case 'H': return KEY_HOME;
    case 'F': return KEY_END;
    default: break;
    }
    if (c >= '0' && c <= '9') {
        int d = c;
        c = read_byte();
        if (c != '~') return KEY_NONE;
        switch (d) {
        case '1': case '7': return KEY_HOME;
        case '3': return KEY_DELETE;
        case '4': case '8': return KEY_END;
        default: return KEY_NONE;
        }
    }
    return KEY_NONE;
}
