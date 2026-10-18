#include "lineedit.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "linebuf.h"

volatile sig_atomic_t lineedit_winch;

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

typedef struct {
    Shell *sh;
    size_t pos;   /* history index being shown; == history_len for the live line */
    char *draft;  /* the unfinished line saved while browsing history */
} Browse;

static void history_step(Browse *br, LineBuf *b, int direction) {
    size_t len = history_len(&br->sh->history);
    if (direction < 0) {
        if (br->pos == 0) return;
        if (br->pos == len) {
            xfree(br->draft);
            br->draft = xstrdup(b->text.data);
        }
        br->pos--;
        linebuf_set(b, history_get(&br->sh->history, br->pos));
    } else {
        if (br->pos >= len) return;
        br->pos++;
        linebuf_set(b, br->pos == len ? (br->draft ? br->draft : "") : history_get(&br->sh->history, br->pos));
    }
}

static void apply_key(Browse *br, LineBuf *b, Key k) {
    switch (k) {
    case KEY_UP: history_step(br, b, -1); break;
    case KEY_DOWN: history_step(br, b, +1); break;
    case KEY_LEFT: linebuf_left(b); break;
    case KEY_RIGHT: linebuf_right(b); break;
    case KEY_HOME: linebuf_home(b); break;
    case KEY_END: linebuf_end(b); break;
    case KEY_DELETE: linebuf_delete(b); break;
    case KEY_NONE: break;
    }
}

char *lineedit_read(Shell *sh, const char *prompt) {
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return read_plain(prompt);

    struct termios orig, raw;
    if (tcgetattr(STDIN_FILENO, &orig) < 0) return read_plain(prompt);
    raw = orig;
    raw.c_lflag &= (tcflag_t) ~(ECHO | ICANON | ISIG | IEXTEN);
    raw.c_iflag &= (tcflag_t) ~(IXON | ICRNL);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

    LineBuf b;
    linebuf_init(&b);
    Browse br = {sh, history_len(&sh->history), NULL};
    char *result = NULL;
    int done = 0;
    redraw(prompt, &b);
    while (!done) {
        int c = read_byte();
        switch (c) {
        case -1:
            done = 1;
            break;
        case '\r':
        case '\n':
            if (write(STDOUT_FILENO, "\r\n", 2) < 0) { /* ignore */ }
            result = str_take(&b.text);
            done = 1;
            break;
        case 4: /* Ctrl-D */
            if (b.text.len == 0) {
                if (write(STDOUT_FILENO, "\r\n", 2) < 0) { /* ignore */ }
                done = 1;
            } else {
                linebuf_delete(&b);
            }
            break;
        case 3: /* Ctrl-C */
            if (write(STDOUT_FILENO, "^C\r\n", 4) < 0) { /* ignore */ }
            result = xstrdup("");
            done = 1;
            break;
        case 1: linebuf_home(&b); break;
        case 5: linebuf_end(&b); break;
        case 2: linebuf_left(&b); break;
        case 6: linebuf_right(&b); break;
        case 11: linebuf_kill_to_end(&b); break;
        case 21: linebuf_kill_to_start(&b); break;
        case 23: linebuf_kill_word(&b); break;
        case 20: linebuf_transpose(&b); break;
        case 16: history_step(&br, &b, -1); break;
        case 14: history_step(&br, &b, +1); break;
        case 12: /* Ctrl-L */
            if (write(STDOUT_FILENO, "\x1b[H\x1b[2J", 7) < 0) { /* ignore */ }
            break;
        case 127:
        case 8:
            linebuf_backspace(&b);
            break;
        case 27:
            apply_key(&br, &b, read_escape());
            break;
        default:
            if (c >= 32) linebuf_insert(&b, (char)c);
            break;
        }
        if (!done) redraw(prompt, &b);
    }
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig);
    xfree(br.draft);
    linebuf_free(&b);
    return result;
}
