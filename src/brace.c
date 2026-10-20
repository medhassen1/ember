#include "brace.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scan.h"

#define MAX_SEQUENCE 100000L
/* Stop producing words beyond this many: {1..1000}{1..1000}{1..1000} must not
 * try to build a billion strings. */
#define MAX_BRACE_WORDS 65536

/* Advance past one quoted, escaped or $-construct unit starting at s[i]. */
static size_t skip_unit(const char *s, size_t i) {
    char c = s[i];
    if (c == '\\') return s[i + 1] ? i + 2 : i + 1;
    if (c == '\'') {
        const char *e = strchr(s + i + 1, '\'');
        return e ? (size_t)(e - s) + 1 : strlen(s);
    }
    if (c == '"') {
        i++;
        while (s[i] && s[i] != '"') {
            if (s[i] == '\\' && s[i + 1]) {
                i += 2;
            } else if (s[i] == '$') {
                size_t e = scan_dollar_end(s, i);
                i = e ? e : i + 1;
            } else if (s[i] == '`') {
                size_t e = scan_backtick_end(s, i);
                i = e ? e : i + 1;
            } else {
                i++;
            }
        }
        return s[i] ? i + 1 : i;
    }
    if (c == '$') {
        size_t e = scan_dollar_end(s, i);
        return e ? e : i + 1;
    }
    if (c == '`') {
        size_t e = scan_backtick_end(s, i);
        return e ? e : i + 1;
    }
    return i + 1;
}

/* Index of the '}' matching the '{' at s[open], or 0 if there is none. */
static size_t find_close(const char *s, size_t open) {
    int depth = 1;
    size_t i = open + 1;
    while (s[i]) {
        if (s[i] == '{') {
            depth++;
            i++;
        } else if (s[i] == '}') {
            if (--depth == 0) return i;
            i++;
        } else {
            i = skip_unit(s, i);
        }
    }
    return 0;
}

/* Split inner on top-level commas into `parts`. Returns the number of parts. */
static size_t split_commas(const char *inner, size_t len, Vec *parts) {
    size_t start = 0, i = 0;
    int depth = 0;
    while (i < len) {
        if (inner[i] == '{') {
            depth++;
            i++;
        } else if (inner[i] == '}') {
            depth--;
            i++;
        } else if (inner[i] == ',' && depth == 0) {
            vec_push(parts, xstrndup(inner + start, i - start));
            start = ++i;
        } else {
            i = skip_unit(inner, i);
            if (i > len) i = len;
        }
    }
    vec_push(parts, xstrndup(inner + start, len - start));
    return parts->len;
}

static int parse_long(const char *s, size_t n, long *out) {
    if (n == 0) return 0;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') i++;
    if (i == n) return 0;
    for (size_t k = i; k < n; k++) {
        if (!isdigit((unsigned char)s[k])) return 0;
    }
    char *tmp = xstrndup(s, n);
    *out = strtol(tmp, NULL, 10);
    xfree(tmp);
    return 1;
}

static int has_leading_zero(const char *s, size_t n) {
    if (n && (s[0] == '-' || s[0] == '+')) {
        s++;
        n--;
    }
    return n > 1 && s[0] == '0';
}

/* Try to expand `inner` as {a..b[..step]}; pushes alternatives. Returns 1 on success. */
static int expand_sequence(const char *inner, Vec *alts) {
    const char *d1 = strstr(inner, "..");
    if (!d1) return 0;
    const char *d2 = strstr(d1 + 2, "..");
    size_t la = (size_t)(d1 - inner);
    size_t lb = d2 ? (size_t)(d2 - (d1 + 2)) : strlen(d1 + 2);
    const char *b = d1 + 2;
    long step = 1, x, y;
    if (d2) {
        size_t ls = strlen(d2 + 2);
        if (!parse_long(d2 + 2, ls, &step) || step == 0) return 0;
        if (step < 0) step = -step;
    }
    if (parse_long(inner, la, &x) && parse_long(b, lb, &y)) {
        long span = (x < y ? y - x : x - y) / step + 1;
        if (span > MAX_SEQUENCE) return 0;
        int pad = has_leading_zero(inner, la) || has_leading_zero(b, lb);
        int width = (int)(la > lb ? la : lb);
        long dir = x <= y ? 1 : -1;
        for (long k = 0; k < span; k++) {
            char buf[64];
            long v = x + dir * step * k;
            if (pad) snprintf(buf, sizeof buf, "%0*ld", width, v);
            else snprintf(buf, sizeof buf, "%ld", v);
            vec_push(alts, xstrdup(buf));
        }
        return 1;
    }
    if (la == 1 && lb == 1 && isalpha((unsigned char)inner[0]) && isalpha((unsigned char)b[0])) {
        int ca = (unsigned char)inner[0], cb = (unsigned char)b[0];
        int dir = ca <= cb ? 1 : -1;
        int span = (ca <= cb ? cb - ca : ca - cb) / (int)step + 1;
        for (int k = 0; k < span; k++) {
            char buf[2] = {(char)(ca + dir * (int)step * k), '\0'};
            vec_push(alts, xstrdup(buf));
        }
        return 1;
    }
    return 0;
}

void brace_expand(const char *raw, Vec *out) {
    if (out->len >= MAX_BRACE_WORDS) return;
    size_t i = 0;
    while (raw[i]) {
        if (raw[i] != '{') {
            i = skip_unit(raw, i);
            continue;
        }
        size_t close = find_close(raw, i);
        if (close == 0) {
            i++;
            continue;
        }
        size_t inner_len = close - i - 1;
        char *inner = xstrndup(raw + i + 1, inner_len);
        Vec alts;
        vec_init(&alts);
        int ok = 0;
        if (split_commas(inner, inner_len, &alts) >= 2) {
            ok = 1;
        } else {
            vec_free_all(&alts);
            vec_init(&alts);
            ok = expand_sequence(inner, &alts);
        }
        xfree(inner);
        if (!ok) {
            vec_free_all(&alts);
            i++;
            continue;
        }
        char *prefix = xstrndup(raw, i);
        const char *suffix = raw + close + 1;
        for (size_t k = 0; k < alts.len; k++) {
            Str word;
            str_init(&word);
            str_puts(&word, prefix);
            str_puts(&word, alts.items[k]);
            str_puts(&word, suffix);
            brace_expand(word.data, out);
            str_free(&word);
        }
        xfree(prefix);
        vec_free_all(&alts);
        return;
    }
    vec_push(out, xstrdup(raw));
}
