#include "expand.h"

#include <ctype.h>
#include <fnmatch.h>
#include <glob.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arith.h"
#include "brace.h"
#include "exec.h"
#include "scan.h"

/* ---- parameters ------------------------------------------------------------ */

static int is_name_start(char ch) {
    return isalpha((unsigned char)ch) || ch == '_';
}

static int is_name_char(char ch) {
    return isalnum((unsigned char)ch) || ch == '_';
}

static int is_valid_name(const char *s) {
    if (!is_name_start(*s)) return 0;
    for (s++; *s; s++) {
        if (!is_name_char(*s)) return 0;
    }
    return 1;
}

int parameter_is_set(Shell *sh, const char *name) {
    if (name[0] == '\0') return 0;
    if (strchr("?$!#@*-", name[0]) && name[1] == '\0') return 1;
    if (isdigit((unsigned char)name[0])) {
        size_t idx = (size_t)atoi(name);
        return idx == 0 || idx <= sh->params.len;
    }
    return shell_get(sh, name) != NULL;
}

/* First character of IFS used to join "$*"; space when IFS is unset. */
static void join_params(Shell *sh, Str *out, int use_ifs) {
    const char *ifs = shell_get(sh, "IFS");
    char sep = ' ';
    int have_sep = 1;
    if (use_ifs && ifs) {
        if (*ifs) sep = *ifs;
        else have_sep = 0;
    }
    for (size_t i = 0; i < sh->params.len; i++) {
        if (i && have_sep) str_putc(out, sep);
        str_puts(out, sh->params.items[i]);
    }
}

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
    if (strcmp(name, "-") == 0) {
        char flags[16];
        shell_option_flags(sh, flags, sizeof flags);
        return xstrdup(flags);
    }
    if (strcmp(name, "0") == 0) return xstrdup(sh->name);
    if (strcmp(name, "@") == 0 || strcmp(name, "*") == 0) {
        Str joined;
        str_init(&joined);
        join_params(sh, &joined, name[0] == '*');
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

int pattern_match(const char *pattern, const char *text) {
    return fnmatch(pattern, text, 0) == 0;
}

/* ---- expansion context -------------------------------------------------------- */

typedef struct {
    char *text;
    char *mask; /* one byte per character: 'q' quoted (literal), 'u' unquoted */
} Field;

typedef struct {
    Shell *sh;
    int split;     /* IFS splitting and pathname expansion apply */
    int heredoc;   /* here-document body: a double quote is an ordinary character */
    Str cur;       /* field being built */
    Str mask;
    int has;       /* the field exists even when empty (it was quoted) */
    int at_empty;  /* a quoted "$@" expanded to nothing in the current quotes */
    Field *fields;
    size_t nfields, cfields;
} Ctx;

static void ctx_init(Ctx *c, Shell *sh, int split, int heredoc) {
    memset(c, 0, sizeof *c);
    c->sh = sh;
    c->split = split;
    c->heredoc = heredoc;
    str_init(&c->cur);
    str_init(&c->mask);
}

static void ctx_free(Ctx *c) {
    str_free(&c->cur);
    str_free(&c->mask);
    for (size_t i = 0; i < c->nfields; i++) {
        xfree(c->fields[i].text);
        xfree(c->fields[i].mask);
    }
    xfree(c->fields);
}

static void flush_field(Ctx *c) {
    if (!c->has) return;
    if (c->nfields == c->cfields) {
        c->cfields = c->cfields ? c->cfields * 2 : 4;
        c->fields = xrealloc(c->fields, c->cfields * sizeof *c->fields);
    }
    c->fields[c->nfields].text = xstrdup(c->cur.data);
    c->fields[c->nfields].mask = xstrdup(c->mask.data);
    c->nfields++;
    str_clear(&c->cur);
    str_clear(&c->mask);
    c->has = 0;
}

/* Append `n` characters; `quoted` characters are protected from globbing. */
static void put_n(Ctx *c, const char *s, size_t n, int quoted) {
    for (size_t k = 0; k < n; k++) {
        str_putc(&c->cur, s[k]);
        str_putc(&c->mask, quoted ? 'q' : 'u');
    }
    if (n > 0 || quoted) c->has = 1;
}

static int is_ifs_white(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\n';
}

/* Append an expansion result; split on IFS when unquoted. */
static void add_expansion(Ctx *c, const char *value, int quoted) {
    if (quoted || !c->split) {
        put_n(c, value, strlen(value), quoted);
        return;
    }
    const char *ifs = shell_get(c->sh, "IFS");
    if (!ifs) ifs = " \t\n";
    const char *p = value;
    while (*p) {
        if (!strchr(ifs, *p)) {
            put_n(c, p, 1, 0);
            p++;
            continue;
        }
        if (is_ifs_white(*p)) {
            /* A run of IFS whitespace ends the field in progress. If a
             * non-whitespace IFS character follows, it belongs to the same
             * delimiter unless there was no field before the whitespace. */
            int had_field = c->has;
            while (*p && is_ifs_white(*p) && strchr(ifs, *p)) p++;
            flush_field(c);
            if (*p && strchr(ifs, *p) && !is_ifs_white(*p)) {
                if (!had_field) {
                    c->has = 1;
                    flush_field(c);
                }
                p++;
                while (*p && is_ifs_white(*p) && strchr(ifs, *p)) p++;
            }
        } else {
            /* A non-whitespace delimiter ends a field even when it is empty
             * ("a::b" has three fields); IFS whitespace after it is absorbed. */
            c->has = 1;
            flush_field(c);
            p++;
            while (*p && is_ifs_white(*p) && strchr(ifs, *p)) p++;
        }
    }
}

/* "$@" inside double quotes: every positional parameter is its own field. */
static void add_at_fields(Ctx *c) {
    Shell *sh = c->sh;
    if (sh->params.len == 0) {
        c->at_empty = 1;
        return;
    }
    for (size_t i = 0; i < sh->params.len; i++) {
        if (i) {
            c->has = 1;
            flush_field(c);
        }
        put_n(c, sh->params.items[i], strlen(sh->params.items[i]), 1);
        c->has = 1;
    }
}

/* `set -u`: using an unset variable or positional parameter is an error.
 * Returns 1 (after reporting) when the use must be refused. */
static int nounset_violation(Shell *sh, const char *name) {
    if (!sh->opt_nounset || parameter_is_set(sh, name)) return 0;
    if (strcmp(name, "@") == 0 || strcmp(name, "*") == 0) return 0;
    fprintf(stderr, "ember: %s: parameter not set\n", name);
    sh->expand_error = 2;
    return 1;
}

static void bad_substitution(Shell *sh, const char *inner) {
    fprintf(stderr, "ember: ${%s}: bad substitution\n", inner);
    sh->expand_error = 1;
}

static void process(Ctx *c, const char *raw, int dq);

/* Expand `raw` in a fresh non-splitting context and return it as a string. */
static char *sub_string(Shell *sh, const char *raw, int dq) {
    Ctx c;
    ctx_init(&c, sh, 0, 0);
    process(&c, raw, dq);
    char *r = xstrdup(c.cur.data);
    ctx_free(&c);
    return r;
}

/* As sub_string, but backslash-escape quoted glob characters so the result is
 * a shell pattern in which quoted text matches literally. */
static char *sub_pattern(Shell *sh, const char *raw, int dq) {
    Ctx c;
    ctx_init(&c, sh, 0, 0);
    process(&c, raw, dq);
    Str out;
    str_init(&out);
    for (size_t i = 0; i < c.cur.len; i++) {
        if (c.mask.data[i] == 'q' && strchr("*?[]\\!-", c.cur.data[i])) str_putc(&out, '\\');
        str_putc(&out, c.cur.data[i]);
    }
    char *r = str_take(&out);
    str_free(&out);
    ctx_free(&c);
    return r;
}

/* ---- ${...} ------------------------------------------------------------------- */

static size_t utf8_length(const char *s) {
    size_t n = 0;
    for (; *s; s++) {
        if (((unsigned char)*s & 0xC0) != 0x80) n++;
    }
    return n;
}

/* Remove the shortest/longest prefix or suffix of `value` matching `pat`. */
static char *trim_affix(const char *value, const char *pat, int suffix, int longest) {
    size_t len = strlen(value);
    char *tmp = xmalloc(len + 1);
    char *result = NULL;
    if (!suffix) {
        for (size_t k = 0; k <= len && !result; k++) {
            size_t take = longest ? len - k : k;
            memcpy(tmp, value, take);
            tmp[take] = '\0';
            if (pattern_match(pat, tmp)) result = xstrdup(value + take);
        }
    } else {
        for (size_t k = 0; k <= len && !result; k++) {
            size_t start = longest ? k : len - k;
            if (pattern_match(pat, value + start)) result = xstrndup(value, start);
        }
    }
    xfree(tmp);
    return result ? result : xstrdup(value);
}

static void expand_braced(Ctx *c, const char *inner, int quoted) {
    Shell *sh = c->sh;
    /* ${#name}: length */
    if (inner[0] == '#' && inner[1] != '\0') {
        const char *name = inner + 1;
        int valid = is_valid_name(name) || (strlen(name) == 1 && strchr("@*?$!-", name[0])) ||
                    (isdigit((unsigned char)name[0]) && strspn(name, "0123456789") == strlen(name));
        if (valid) {
            char buf[32];
            if (name[0] == '@' || name[0] == '*') {
                snprintf(buf, sizeof buf, "%zu", sh->params.len);
            } else {
                char *v = expand_parameter(sh, name);
                snprintf(buf, sizeof buf, "%zu", utf8_length(v));
                xfree(v);
            }
            add_expansion(c, buf, quoted);
            return;
        }
    }
    /* parameter name */
    size_t n = 0;
    if (is_name_start(inner[0])) {
        while (is_name_char(inner[n])) n++;
    } else if (isdigit((unsigned char)inner[0])) {
        while (isdigit((unsigned char)inner[n])) n++;
    } else if (inner[0] && strchr("@*#?$!-", inner[0])) {
        n = 1;
    }
    if (n == 0) {
        bad_substitution(sh, inner);
        return;
    }
    char *name = xstrndup(inner, n);
    const char *rest = inner + n;
    int is_set = parameter_is_set(sh, name);
    char *value = expand_parameter(sh, name);

    if (*rest == '\0') {
        if (nounset_violation(sh, name)) goto done;
        if (quoted && c->split && (strcmp(name, "@") == 0)) add_at_fields(c);
        else add_expansion(c, value, quoted);
        goto done;
    }

    int colon = 0;
    if (*rest == ':') {
        colon = 1;
        rest++;
    }
    char op = *rest;
    if (!op || !strchr("-=?+%#", op) || (colon && !strchr("-=?+", op))) {
        bad_substitution(sh, inner);
        goto done;
    }
    rest++;
    const char *word = rest;

    switch (op) {
    case '-': {
        int use = colon ? (!is_set || !*value) : !is_set;
        if (use) process(c, word, quoted);
        else add_expansion(c, value, quoted);
        break;
    }
    case '+': {
        int use = colon ? (is_set && *value) : is_set;
        if (use) process(c, word, quoted);
        break;
    }
    case '=': {
        int use = colon ? (!is_set || !*value) : !is_set;
        if (!use) {
            add_expansion(c, value, quoted);
        } else if (!is_valid_name(name)) {
            fprintf(stderr, "ember: %s: cannot assign in this way\n", name);
            sh->expand_error = 1;
        } else {
            char *w = sub_string(sh, word, quoted);
            shell_set(sh, name, w);
            add_expansion(c, w, quoted);
            xfree(w);
        }
        break;
    }
    case '?': {
        int use = colon ? (!is_set || !*value) : !is_set;
        if (!use) {
            add_expansion(c, value, quoted);
        } else {
            char *w = sub_string(sh, word, quoted);
            fprintf(stderr, "ember: %s: %s\n", name, *w ? w : "parameter null or not set");
            xfree(w);
            sh->expand_error = 2; /* a failed ${v?} ends a non-interactive shell */
        }
        break;
    }
    case '%':
    case '#': {
        int longest = *word == op;
        if (longest) word++;
        /* Quotes around the whole expansion do not quote the pattern. */
        char *pat = sub_pattern(sh, word, 0);
        char *r = trim_affix(value, pat, op == '%', longest);
        add_expansion(c, r, quoted);
        xfree(r);
        xfree(pat);
        break;
    }
    }
done:
    xfree(value);
    xfree(name);
}

/* ---- $... ------------------------------------------------------------------------ */

static void expand_arith(Ctx *c, const char *expr, int quoted) {
    char *text = sub_string(c->sh, expr, 1);
    long v = 0;
    char *err = NULL;
    if (arith_eval(c->sh, text, &v, &err) != 0) {
        fprintf(stderr, "ember: arithmetic: %s: %s\n", text, err);
        xfree(err);
        c->sh->expand_error = 1;
    } else {
        char buf[32];
        snprintf(buf, sizeof buf, "%ld", v);
        add_expansion(c, buf, quoted);
    }
    xfree(text);
}

/* Handle "$..." at raw[*i] == '$'. Advances *i past what it consumed. */
static void expand_dollar(Ctx *c, const char *raw, size_t *i, int quoted) {
    size_t at = *i;
    size_t j = at + 1;
    if (raw[j] == '(') {
        size_t end = scan_paren_end(raw, j);
        if (end == 0) {
            put_n(c, "$", 1, 1);
            *i = j;
            return;
        }
        if (raw[j + 1] == '(' && scan_paren_end(raw, j + 1) == end - 1) {
            char *expr = xstrndup(raw + j + 2, end - 1 - (j + 2) - 1);
            expand_arith(c, expr, quoted);
            xfree(expr);
        } else {
            char *cmd = xstrndup(raw + j + 1, end - 1 - (j + 1));
            char *out = command_substitute(c->sh, cmd);
            add_expansion(c, out, quoted);
            xfree(out);
            xfree(cmd);
        }
        *i = end;
        return;
    }
    if (raw[j] == '{') {
        size_t end = scan_brace_end(raw, j);
        if (end == 0) {
            put_n(c, "$", 1, 1);
            *i = j;
            return;
        }
        char *inner = xstrndup(raw + j + 1, end - 1 - (j + 1));
        expand_braced(c, inner, quoted);
        xfree(inner);
        *i = end;
        return;
    }
    char *name = NULL;
    if (is_name_start(raw[j])) {
        size_t k = j;
        while (is_name_char(raw[k])) k++;
        name = xstrndup(raw + j, k - j);
        j = k;
    } else if (isdigit((unsigned char)raw[j]) || (raw[j] && strchr("?$#@*!-", raw[j]) != NULL)) {
        name = xstrndup(raw + j, 1);
        j++;
    }
    if (!name) {
        put_n(c, "$", 1, 1); /* a lone '$' is literal */
        *i += 1;
        return;
    }
    if (nounset_violation(c->sh, name)) {
        xfree(name);
        *i = j;
        return;
    }
    if (quoted && c->split && strcmp(name, "@") == 0) {
        add_at_fields(c);
    } else {
        char *value = expand_parameter(c->sh, name);
        add_expansion(c, value, quoted);
        xfree(value);
    }
    xfree(name);
    *i = j;
}

static void expand_backtick(Ctx *c, const char *raw, size_t *i, int quoted) {
    size_t end = scan_backtick_end(raw, *i);
    if (end == 0) {
        put_n(c, "`", 1, 1);
        (*i)++;
        return;
    }
    Str inner;
    str_init(&inner);
    for (size_t k = *i + 1; k + 1 < end; k++) {
        if (raw[k] == '\\' && k + 1 < end - 1 && strchr(quoted ? "$`\\\"" : "$`\\", raw[k + 1])) k++;
        str_putc(&inner, raw[k]);
    }
    char *out = command_substitute(c->sh, inner.data);
    add_expansion(c, out, quoted);
    xfree(out);
    str_free(&inner);
    *i = end;
}

/* ---- the word scanner ---------------------------------------------------------------- */

/* Index of the double quote closing the one at raw[i]; strlen(raw) if none. */
static size_t find_dq_end(const char *raw, size_t i) {
    i++;
    while (raw[i] && raw[i] != '"') {
        if (raw[i] == '\\' && raw[i + 1]) {
            i += 2;
        } else if (raw[i] == '$') {
            size_t e = scan_dollar_end(raw, i);
            i = e ? e : i + 1;
        } else if (raw[i] == '`') {
            size_t e = scan_backtick_end(raw, i);
            i = e ? e : i + 1;
        } else {
            i++;
        }
    }
    return i;
}

static void process(Ctx *c, const char *raw, int dq) {
    size_t i = 0;
    while (raw[i]) {
        char ch = raw[i];
        if (dq) {
            const char *escapable = c->heredoc ? "$`\\\n" : "$`\"\\\n";
            if (ch == '\\' && raw[i + 1] && strchr(escapable, raw[i + 1])) {
                if (raw[i + 1] != '\n') put_n(c, raw + i + 1, 1, 1);
                i += 2;
            } else if (ch == '$') {
                expand_dollar(c, raw, &i, 1);
            } else if (ch == '`') {
                expand_backtick(c, raw, &i, 1);
            } else {
                put_n(c, raw + i, 1, 1);
                i++;
            }
            continue;
        }
        if (ch == '\\') {
            if (raw[i + 1]) {
                put_n(c, raw + i + 1, 1, 1);
                i += 2;
            } else {
                put_n(c, "\\", 1, 1);
                i++;
            }
        } else if (ch == '\'') {
            const char *end = strchr(raw + i + 1, '\'');
            size_t n = end ? (size_t)(end - (raw + i + 1)) : strlen(raw + i + 1);
            put_n(c, raw + i + 1, n, 1);
            c->has = 1;
            i += end ? n + 2 : n + 1;
        } else if (ch == '"') {
            size_t end = find_dq_end(raw, i);
            char *inner = xstrndup(raw + i + 1, end - (i + 1));
            size_t before = c->cur.len;
            int had = c->has;
            c->at_empty = 0;
            process(c, inner, 1);
            if (!(c->at_empty && c->cur.len == before && !had)) c->has = 1;
            c->at_empty = 0;
            xfree(inner);
            i = raw[end] ? end + 1 : end;
        } else if (ch == '$') {
            expand_dollar(c, raw, &i, 0);
        } else if (ch == '`') {
            expand_backtick(c, raw, &i, 0);
        } else {
            put_n(c, raw + i, 1, 0);
            i++;
        }
    }
}

/* Expand a leading ~ or ~user. Returns the number of raw bytes consumed. */
static size_t expand_tilde(Ctx *c, const char *raw) {
    if (raw[0] != '~') return 0;
    size_t n = 1;
    while (raw[n] && raw[n] != '/') {
        if (!is_name_char(raw[n]) && raw[n] != '.' && raw[n] != '-') return 0;
        n++;
    }
    const char *home = NULL;
    if (n == 1) {
        home = shell_get(c->sh, "HOME");
    } else {
        char *user = xstrndup(raw + 1, n - 1);
        struct passwd *pw = getpwnam(user);
        xfree(user);
        if (pw) home = pw->pw_dir;
    }
    if (!home) return 0;
    put_n(c, home, strlen(home), 1);
    return n;
}

static int field_has_glob(const Field *f) {
    for (size_t i = 0; f->text[i]; i++) {
        if (f->mask[i] == 'u' && strchr("*?[", f->text[i])) return 1;
    }
    return 0;
}

static void emit_field(Ctx *c, const Field *f, Vec *out) {
    if (c->split && !c->sh->noglob && field_has_glob(f)) {
        Str pat;
        str_init(&pat);
        for (size_t i = 0; f->text[i]; i++) {
            if (f->mask[i] == 'q' && strchr("*?[]\\", f->text[i])) str_putc(&pat, '\\');
            str_putc(&pat, f->text[i]);
        }
        glob_t g;
        int rc = glob(pat.data, 0, NULL, &g);
        if (rc == 0 && g.gl_pathc > 0) {
            for (size_t k = 0; k < g.gl_pathc; k++) vec_push(out, xstrdup(g.gl_pathv[k]));
            globfree(&g);
            str_free(&pat);
            return;
        }
        if (rc == 0) globfree(&g);
        str_free(&pat);
    }
    vec_push(out, xstrdup(f->text));
}

void expand_word_fields(Shell *sh, const char *raw, Vec *out) {
    Ctx c;
    ctx_init(&c, sh, 1, 0);
    size_t skip = expand_tilde(&c, raw);
    process(&c, raw + skip, 0);
    flush_field(&c);
    for (size_t i = 0; i < c.nfields; i++) emit_field(&c, &c.fields[i], out);
    ctx_free(&c);
}

char *expand_word_string(Shell *sh, const char *raw) {
    Ctx c;
    ctx_init(&c, sh, 0, 0);
    size_t skip = expand_tilde(&c, raw);
    process(&c, raw + skip, 0);
    char *r = xstrdup(c.cur.data);
    ctx_free(&c);
    return r;
}

char *expand_word_pattern(Shell *sh, const char *raw) {
    return sub_pattern(sh, raw, 0);
}

char *expand_heredoc_body(Shell *sh, const char *body) {
    Ctx c;
    ctx_init(&c, sh, 0, 1);
    process(&c, body, 1);
    char *r = xstrdup(c.cur.data);
    ctx_free(&c);
    return r;
}

void expand_words(Shell *sh, const Vec *raw_words, Vec *out) {
    for (size_t i = 0; i < raw_words->len; i++) {
        Vec braced;
        vec_init(&braced);
        brace_expand(raw_words->items[i], &braced);
        for (size_t k = 0; k < braced.len; k++) expand_word_fields(sh, braced.items[k], out);
        vec_free_all(&braced);
    }
}
