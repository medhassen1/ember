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
    } else if (isdigit((unsigned char)raw[j]) || strchr("?$#@*", raw[j]) != NULL) {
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
