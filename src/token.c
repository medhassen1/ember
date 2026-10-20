#include "token.h"
#include "scan.h"

#include <ctype.h>
#include <string.h>

#include "util.h"

void tokens_init(TokenList *t) {
    t->items = NULL;
    t->len = t->cap = 0;
}

void tokens_free(TokenList *t) {
    for (size_t i = 0; i < t->len; i++) xfree(t->items[i].text);
    xfree(t->items);
    tokens_init(t);
}

void tokens_push(TokenList *t, TokenType type, char *text) {
    if (t->len == t->cap) {
        t->cap = t->cap ? t->cap * 2 : 16;
        t->items = xrealloc(t->items, t->cap * sizeof(Token));
    }
    t->items[t->len].type = type;
    t->items[t->len].text = text;
    t->items[t->len].flags = 0;
    t->len++;
}

const char *token_type_name(TokenType type) {
    switch (type) {
    case T_EOF: return "end of input";
    case T_WORD: return "word";
    case T_IONUMBER: return "number";
    case T_PIPE: return "|";
    case T_AND_IF: return "&&";
    case T_OR_IF: return "||";
    case T_SEMI: return ";";
    case T_AMP: return "&";
    case T_NEWLINE: return "newline";
    case T_LESS: return "<";
    case T_GREAT: return ">";
    case T_DGREAT: return ">>";
    case T_LESSAND: return "<&";
    case T_GREATAND: return ">&";
    case T_LPAREN: return "(";
    case T_RPAREN: return ")";
    case T_DSEMI: return ";;";
    case T_DLESS: return "<<";
    case T_DLESSDASH: return "<<-";
    case T_TLESS: return "<<<";
    case T_CLOBBER: return ">|";
    }
    return "?";
}

static int is_blank(char c) {
    return c == ' ' || c == '\t';
}

static int is_operator_char(char c) {
    return c == '|' || c == '&' || c == ';' || c == '<' || c == '>' || c == '(' || c == ')';
}

static int is_word_end(char c) {
    return c == '\0' || c == '\n' || is_blank(c) || is_operator_char(c);
}

/* Copy a `$(..)`, `$((..))`, `${..}` or backtick construct at src[*i] to
 * `word` verbatim. A lone '$' is copied as one character. */
static char *scan_substitution(const char *src, size_t *i, Str *word) {
    size_t end;
    if (src[*i] == '`') {
        end = scan_backtick_end(src, *i);
        if (end == 0) return xstrdup("unterminated backquote");
    } else if (src[*i + 1] == '(') {
        end = scan_dollar_end(src, *i);
        if (end == 0) return xstrdup("unterminated command substitution");
    } else if (src[*i + 1] == '{') {
        end = scan_dollar_end(src, *i);
        if (end == 0) return xstrdup("unterminated parameter expansion");
    } else {
        str_putc(word, src[(*i)++]);
        return NULL;
    }
    str_putn(word, src + *i, end - *i);
    *i = end;
    return NULL;
}

/* Scan one quoted or escaped unit starting at src[*i], appending it raw to
 * `word`. Returns an error message or NULL. */
static char *scan_quoted(const char *src, size_t *i, Str *word) {
    char c = src[*i];
    if (c == '\\') {
        str_putc(word, c);
        (*i)++;
        if (src[*i] == '\0') return NULL; /* trailing backslash stays literal */
        str_putc(word, src[(*i)++]);
        return NULL;
    }
    if (c == '\'') {
        size_t start = (*i)++;
        str_putc(word, '\'');
        while (src[*i] && src[*i] != '\'') str_putc(word, src[(*i)++]);
        if (!src[*i]) return xstrdup("unterminated single quote");
        str_putc(word, src[(*i)++]);
        (void)start;
        return NULL;
    }
    /* double quote */
    str_putc(word, '"');
    (*i)++;
    while (src[*i] && src[*i] != '"') {
        if (src[*i] == '\\' && src[*i + 1]) {
            str_putc(word, src[(*i)++]);
        } else if (src[*i] == '$' || src[*i] == '`') {
            char *err = scan_substitution(src, i, word);
            if (err) return err;
            continue;
        }
        str_putc(word, src[(*i)++]);
    }
    if (!src[*i]) return xstrdup("unterminated double quote");
    str_putc(word, src[(*i)++]);
    return NULL;
}

static int all_digits(const char *s, size_t n) {
    if (n == 0) return 0;
    for (size_t i = 0; i < n; i++) {
        if (!isdigit((unsigned char)s[i])) return 0;
    }
    return 1;
}

/* Recognise an operator at src[*i]; push it and advance. Returns 1 if matched. */
static int scan_operator(const char *src, size_t *i, TokenList *out) {
    char c = src[*i], n = src[*i + 1];
    TokenType type;
    size_t len = 1;
    switch (c) {
    case '|': if (n == '|') { type = T_OR_IF; len = 2; } else type = T_PIPE; break;
    case '&': if (n == '&') { type = T_AND_IF; len = 2; } else type = T_AMP; break;
    case ';': if (n == ';') { type = T_DSEMI; len = 2; } else type = T_SEMI; break;
    case '(': type = T_LPAREN; break;
    case ')': type = T_RPAREN; break;
    case '<':
        if (n == '&') { type = T_LESSAND; len = 2; }
        else if (n == '<' && src[*i + 2] == '<') { type = T_TLESS; len = 3; }
        else if (n == '<' && src[*i + 2] == '-') { type = T_DLESSDASH; len = 3; }
        else if (n == '<') { type = T_DLESS; len = 2; }
        else type = T_LESS;
        break;
    case '>':
        if (n == '>') { type = T_DGREAT; len = 2; }
        else if (n == '&') { type = T_GREATAND; len = 2; }
        else if (n == '|') { type = T_CLOBBER; len = 2; }
        else type = T_GREAT;
        break;
    default: return 0;
    }
    tokens_push(out, type, NULL);
    *i += len;
    return 1;
}


/* ---- here-documents -------------------------------------------------------------- */

typedef struct {
    size_t token;   /* index of the delimiter word; its text becomes the body */
    char *delim;    /* delimiter with quotes removed */
    int strip_tabs; /* <<- */
    int quoted;     /* the delimiter was quoted, so the body is not expanded */
} PendingHeredoc;

/* Remove quoting from a raw delimiter word. Sets *quoted if any was present. */
static char *unquote_delimiter(const char *raw, int *quoted) {
    Str out;
    str_init(&out);
    *quoted = 0;
    for (size_t i = 0; raw[i]; i++) {
        if (raw[i] == '\\' && raw[i + 1]) {
            *quoted = 1;
            str_putc(&out, raw[++i]);
        } else if (raw[i] == '\'' || raw[i] == '"') {
            char q = raw[i++];
            *quoted = 1;
            while (raw[i] && raw[i] != q) str_putc(&out, raw[i++]);
            if (!raw[i]) break;
        } else {
            str_putc(&out, raw[i]);
        }
    }
    char *r = str_take(&out);
    str_free(&out);
    return r;
}

/* Read the body of each pending here-document starting at src[*i] (just past
 * a newline). Returns an error message or NULL. */
static char *read_heredoc_bodies(const char *src, size_t *i, PendingHeredoc *pending, size_t n,
                                 TokenList *out) {
    for (size_t k = 0; k < n; k++) {
        PendingHeredoc *h = &pending[k];
        Str body;
        str_init(&body);
        int found = 0;
        while (src[*i] && !found) {
            size_t end = *i;
            while (src[end] && src[end] != '\n') end++;
            size_t start = *i;
            if (h->strip_tabs) {
                while (start < end && src[start] == '\t') start++;
            }
            size_t len = end - start;
            if (len == strlen(h->delim) && strncmp(src + start, h->delim, len) == 0) {
                found = 1;
            } else {
                str_putn(&body, src + start, len);
                if (src[end] == '\n') str_putc(&body, '\n');
            }
            *i = src[end] == '\n' ? end + 1 : end;
        }
        if (!found) {
            str_free(&body);
            return xstrdup("unterminated here-document");
        }
        xfree(out->items[h->token].text);
        out->items[h->token].text = str_take(&body);
        out->items[h->token].flags = h->quoted ? TF_QUOTED_DELIM : 0;
        str_free(&body);
    }
    return NULL;
}

static void pending_free(PendingHeredoc *p, size_t n) {
    for (size_t i = 0; i < n; i++) xfree(p[i].delim);
    xfree(p);
}

char *tokenize(const char *src, TokenList *out) {
    size_t i = 0;
    PendingHeredoc *pending = NULL;
    size_t npending = 0, cpending = 0;
    char *err = NULL;
    while (src[i] && !err) {
        char c = src[i];
        if (is_blank(c)) {
            i++;
        } else if (c == '\\' && src[i + 1] == '\n') {
            i += 2; /* line continuation */
        } else if (c == '\n') {
            tokens_push(out, T_NEWLINE, NULL);
            i++;
            if (npending) {
                err = read_heredoc_bodies(src, &i, pending, npending, out);
                for (size_t k = 0; k < npending; k++) xfree(pending[k].delim);
                npending = 0;
            }
        } else if (c == '#') {
            while (src[i] && src[i] != '\n') i++;
        } else if (scan_operator(src, &i, out)) {
            continue;
        } else {
            Str word;
            str_init(&word);
            while (!err && !is_word_end(src[i])) {
                if (src[i] == '$' || src[i] == '`') {
                    err = scan_substitution(src, &i, &word);
                } else if (src[i] == '\\' && src[i + 1] == '\n') {
                    i += 2;
                } else if (src[i] == '\\' || src[i] == '\'' || src[i] == '"') {
                    err = scan_quoted(src, &i, &word);
                } else {
                    str_putc(&word, src[i++]);
                }
            }
            if (err) {
                str_free(&word);
                break;
            }
            int after_heredoc_op = out->len > 0 && (out->items[out->len - 1].type == T_DLESS ||
                                                    out->items[out->len - 1].type == T_DLESSDASH);
            int strip = after_heredoc_op && out->items[out->len - 1].type == T_DLESSDASH;
            if ((src[i] == '<' || src[i] == '>') && all_digits(word.data, word.len)) {
                tokens_push(out, T_IONUMBER, str_take(&word));
            } else {
                tokens_push(out, T_WORD, str_take(&word));
                if (after_heredoc_op) {
                    if (npending == cpending) {
                        cpending = cpending ? cpending * 2 : 2;
                        pending = xrealloc(pending, cpending * sizeof *pending);
                    }
                    PendingHeredoc *h = &pending[npending++];
                    h->token = out->len - 1;
                    h->strip_tabs = strip;
                    h->delim = unquote_delimiter(out->items[out->len - 1].text, &h->quoted);
                }
            }
            str_free(&word);
        }
    }
    if (!err && npending) err = xstrdup("unterminated here-document");
    pending_free(pending, npending);
    if (!err) tokens_push(out, T_EOF, NULL);
    return err;
}
