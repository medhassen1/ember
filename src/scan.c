#include "scan.h"

#include <string.h>

/* Skip a single-quoted string starting at s[i] == '\''. Returns the index past
 * the closing quote or 0 when unterminated. */
static size_t skip_single(const char *s, size_t i) {
    i++;
    while (s[i] && s[i] != '\'') i++;
    return s[i] ? i + 1 : 0;
}

static size_t skip_double(const char *s, size_t i);

/* Skip one nested unit that begins with '$' inside a larger scan. */
static size_t skip_dollar(const char *s, size_t i) {
    return scan_dollar_end(s, i);
}

size_t scan_backtick_end(const char *s, size_t i) {
    i++;
    while (s[i]) {
        if (s[i] == '\\' && s[i + 1]) {
            i += 2;
        } else if (s[i] == '`') {
            return i + 1;
        } else {
            i++;
        }
    }
    return 0;
}

/* Skip a double-quoted string starting at s[i] == '"'. */
static size_t skip_double(const char *s, size_t i) {
    i++;
    while (s[i] && s[i] != '"') {
        if (s[i] == '\\' && s[i + 1]) {
            i += 2;
        } else if (s[i] == '$') {
            size_t e = skip_dollar(s, i);
            if (e == 0) return 0;
            i = e;
        } else if (s[i] == '`') {
            size_t e = scan_backtick_end(s, i);
            if (e == 0) return 0;
            i = e;
        } else {
            i++;
        }
    }
    return s[i] ? i + 1 : 0;
}

/* Common walker: s[i] is an opener; stop at the matching `close` at depth 0. */
static size_t scan_nested(const char *s, size_t i, char open, char close) {
    int depth = 1;
    i++;
    while (s[i]) {
        char c = s[i];
        if (c == '\\' && s[i + 1]) {
            i += 2;
        } else if (c == '\'') {
            size_t e = skip_single(s, i);
            if (e == 0) return 0;
            i = e;
        } else if (c == '"') {
            size_t e = skip_double(s, i);
            if (e == 0) return 0;
            i = e;
        } else if (c == '`') {
            size_t e = scan_backtick_end(s, i);
            if (e == 0) return 0;
            i = e;
        } else if (c == '$' && (s[i + 1] == '(' || s[i + 1] == '{')) {
            size_t e = skip_dollar(s, i);
            if (e == 0) return 0;
            i = e;
        } else if (c == open) {
            depth++;
            i++;
        } else if (c == close) {
            if (--depth == 0) return i + 1;
            i++;
        } else {
            i++;
        }
    }
    return 0;
}

size_t scan_paren_end(const char *s, size_t i) {
    return scan_nested(s, i, '(', ')');
}

size_t scan_brace_end(const char *s, size_t i) {
    return scan_nested(s, i, '{', '}');
}

size_t scan_dollar_end(const char *s, size_t i) {
    if (s[i + 1] == '(') return scan_paren_end(s, i + 1);
    if (s[i + 1] == '{') return scan_brace_end(s, i + 1);
    return i + 1;
}
