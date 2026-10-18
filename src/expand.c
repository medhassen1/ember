#include "expand.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *expand_parameter(Shell *sh, const char *name) {
    char buf[32];
    if (strcmp(name, "?") == 0) {
        snprintf(buf, sizeof buf, "%d", sh->last_status);
        return xstrdup(buf);
    }
    if (strcmp(name, "$") == 0) {
        snprintf(buf, sizeof buf, "%ld", (long)sh->pid);
        return xstrdup(buf);
    }
    if (strcmp(name, "!") == 0) {
        if (sh->last_bg_pid == 0) return xstrdup("");
        snprintf(buf, sizeof buf, "%ld", (long)sh->last_bg_pid);
        return xstrdup(buf);
    }
    if (strcmp(name, "#") == 0) {
        snprintf(buf, sizeof buf, "%zu", sh->params.len);
        return xstrdup(buf);
    }
    if (strcmp(name, "0") == 0) return xstrdup(sh->name);
    if (strcmp(name, "@") == 0 || strcmp(name, "*") == 0) {
        Str joined;
        str_init(&joined);
        for (size_t i = 0; i < sh->params.len; i++) {
            if (i) str_putc(&joined, ' ');
            str_puts(&joined, sh->params.items[i]);
        }
        char *out = str_take(&joined);
        str_free(&joined);
        return out;
    }
    if (isdigit((unsigned char)name[0])) {
        size_t idx = (size_t)atoi(name);
        return xstrdup(idx >= 1 && idx <= sh->params.len ? sh->params.items[idx - 1] : "");
    }
    const char *v = shell_get(sh, name);
    return xstrdup(v ? v : "");
}

typedef struct {
    Shell *sh;
    int split;     /* perform IFS field splitting on unquoted expansions */
    Str cur;       /* field being built */
    int has;       /* the current field exists even if empty (quoted "") */
    Vec *out;
} Ctx;

static void flush_field(Ctx *c) {
    if (c->has) {
        vec_push(c->out, xstrdup(c->cur.data));
        str_clear(&c->cur);
        c->has = 0;
    }
}

static void add_quoted(Ctx *c, const char *s, size_t n) {
    str_putn(&c->cur, s, n);
    c->has = 1;
}

/* Append an expansion result; split on IFS when unquoted. */
static void add_expansion(Ctx *c, const char *value, int quoted) {
    if (quoted || !c->split) {
        if (*value || quoted) c->has = 1;
        str_puts(&c->cur, value);
        return;
    }
    const char *ifs = shell_get(c->sh, "IFS");
    if (!ifs) ifs = " \t\n";
    for (const char *p = value; *p; p++) {
        if (strchr(ifs, *p)) {
            /* Whitespace delimiters collapse; any other IFS character ends a
             * field even when that field is empty ("a::b" has three fields). */
            if (*p != ' ' && *p != '\t' && *p != '\n') c->has = 1;
            flush_field(c);
        } else {
            str_putc(&c->cur, *p);
            c->has = 1;
        }
    }
}

static int is_name_start(char ch) {
    return isalpha((unsigned char)ch) || ch == '_';
}

static int is_name_char(char ch) {
    return isalnum((unsigned char)ch) || ch == '_';
}

/* Handle "$..." at raw[*i] == '$'. Advances *i past what it consumed. */
static void expand_dollar(Ctx *c, const char *raw, size_t *i, int quoted) {
    size_t j = *i + 1;
    char *name = NULL;
    if (raw[j] == '{') {
        const char *close = strchr(raw + j, '}');
        if (close && close > raw + j + 1) {
            name = xstrndup(raw + j + 1, (size_t)(close - (raw + j + 1)));
            j = (size_t)(close - raw) + 1;
        }
    } else if (is_name_start(raw[j])) {
        size_t k = j;
        while (is_name_char(raw[k])) k++;
        name = xstrndup(raw + j, k - j);
        j = k;
    } else if (isdigit((unsigned char)raw[j]) || strchr("?$#@*!", raw[j]) != NULL) {
        if (raw[j] == '\0') {
            name = NULL;
        } else {
            name = xstrndup(raw + j, 1);
            j++;
        }
    }
    if (!name) {
        add_quoted(c, "$", 1); /* a lone '$' is literal */
        *i += 1;
        return;
    }
    char *value = expand_parameter(c->sh, name);
    add_expansion(c, value, quoted);
    xfree(value);
    xfree(name);
    *i = j;
}

static void expand_tilde(Ctx *c, const char *raw, size_t *i) {
    if (raw[*i] != '~' || (raw[*i + 1] != '\0' && raw[*i + 1] != '/')) return;
    const char *home = shell_get(c->sh, "HOME");
    if (!home) return;
    add_quoted(c, home, strlen(home));
    *i += 1;
}

static void expand_core(Shell *sh, const char *raw, int split, Vec *out) {
    Ctx c = {sh, split, {0}, 0, out};
    str_init(&c.cur);
    size_t i = 0;
    expand_tilde(&c, raw, &i);
    while (raw[i]) {
        char ch = raw[i];
        if (ch == '\\') {
            if (raw[i + 1]) {
                add_quoted(&c, raw + i + 1, 1);
                i += 2;
            } else {
                add_quoted(&c, "\\", 1);
                i++;
            }
        } else if (ch == '\'') {
            const char *end = strchr(raw + i + 1, '\'');
            size_t n = end ? (size_t)(end - (raw + i + 1)) : strlen(raw + i + 1);
            add_quoted(&c, raw + i + 1, n);
            c.has = 1;
            i += end ? n + 2 : n + 1;
        } else if (ch == '"') {
            c.has = 1;
            i++;
            while (raw[i] && raw[i] != '"') {
                if (raw[i] == '\\' && raw[i + 1] && strchr("$`\"\\\n", raw[i + 1])) {
                    if (raw[i + 1] != '\n') add_quoted(&c, raw + i + 1, 1);
                    i += 2;
                } else if (raw[i] == '$') {
                    expand_dollar(&c, raw, &i, 1);
                } else {
                    add_quoted(&c, raw + i, 1);
                    i++;
                }
            }
            if (raw[i] == '"') i++;
        } else if (ch == '$') {
            expand_dollar(&c, raw, &i, 0);
        } else {
            add_quoted(&c, raw + i, 1);
            i++;
        }
    }
    if (split) {
        flush_field(&c);
    } else {
        vec_push(out, xstrdup(c.cur.data));
    }
    str_free(&c.cur);
}

void expand_word_fields(Shell *sh, const char *raw, Vec *out) {
    expand_core(sh, raw, 1, out);
}

char *expand_word_string(Shell *sh, const char *raw) {
    Vec v;
    vec_init(&v);
    expand_core(sh, raw, 0, &v);
    char *result = v.items[0];
    vec_free(&v);
    return result;
}

void expand_words(Shell *sh, const Vec *raw_words, Vec *out) {
    for (size_t i = 0; i < raw_words->len; i++) expand_word_fields(sh, raw_words->items[i], out);
}
