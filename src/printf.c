/* The printf builtin (POSIX, plus %b and %q-free subset). */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "builtins.h"

/* The conversion formats below are assembled at run time, but only from the
 * flag, width and precision characters validated above and a fixed length
 * modifier, so they cannot carry a stray conversion. */
#pragma GCC diagnostic ignored "-Wformat-nonliteral"

typedef struct {
    char **args;
    int n, next;
    int status;
    int stop; /* \c or %b with \c: stop all output */
    const char *prog;
} Args;

static const char *next_arg(Args *a) {
    return a->next < a->n ? a->args[a->next++] : NULL;
}

/* Decode a backslash escape starting at s (s[0] is the char after '\').
 * Appends to out; returns characters consumed. `in_b` enables \0nnn and \c. */
static size_t escape(const char *s, Str *out, int in_b, int *stop) {
    switch (s[0]) {
    case 'a': str_putc(out, '\a'); return 1;
    case 'b': str_putc(out, '\b'); return 1;
    case 'f': str_putc(out, '\f'); return 1;
    case 'n': str_putc(out, '\n'); return 1;
    case 'r': str_putc(out, '\r'); return 1;
    case 't': str_putc(out, '\t'); return 1;
    case 'v': str_putc(out, '\v'); return 1;
    case '\\': str_putc(out, '\\'); return 1;
    case '"': str_putc(out, '"'); return 1;
    case '\'': str_putc(out, '\''); return 1;
    case 'c':
        if (in_b) {
            *stop = 1;
            return 1;
        }
        break;
    default: break;
    }
    if (s[0] >= '0' && s[0] <= '7') {
        size_t i = 0;
        int max = 3;
        if (in_b && s[0] == '0') { i = 1; max = 4; } /* %b: \0nnn */
        int v = 0, k = 0;
        size_t start = in_b && s[0] == '0' ? 1 : 0;
        i = start;
        while (k < (in_b && s[0] == '0' ? 3 : max) && s[i] >= '0' && s[i] <= '7') {
            v = v * 8 + (s[i] - '0');
            i++;
            k++;
        }
        str_putc(out, (char)v);
        return i;
    }
    if (s[0] == 'x' && isxdigit((unsigned char)s[1])) {
        int v = 0;
        size_t i = 1;
        for (int k = 0; k < 2 && isxdigit((unsigned char)s[i]); k++, i++) {
            v = v * 16 + (isdigit((unsigned char)s[i]) ? s[i] - '0' : (tolower((unsigned char)s[i]) - 'a' + 10));
        }
        str_putc(out, (char)v);
        return i;
    }
    str_putc(out, '\\');
    if (s[0]) {
        str_putc(out, s[0]);
        return 1;
    }
    return 0;
}

static void expand_b(const char *s, Str *out, int *stop) {
    for (size_t i = 0; s[i] && !*stop;) {
        if (s[i] == '\\' && s[i + 1]) {
            i += 1 + escape(s + i + 1, out, 1, stop);
        } else {
            str_putc(out, s[i++]);
        }
    }
}

static long long to_int(Args *a, const char *s) {
    if (!s || !*s) return 0;
    if ((s[0] == '\'' || s[0] == '"') && s[1]) return (unsigned char)s[1];
    char *end;
    errno = 0;
    long long v = strtoll(s, &end, 0);
    if (end == s || *end != '\0') {
        fprintf(stderr, "ember: %s: %s: invalid number\n", a->prog, s);
        a->status = 1;
        return end == s ? 0 : v;
    }
    if (errno == ERANGE) {
        fprintf(stderr, "ember: %s: %s: out of range\n", a->prog, s);
        a->status = 1;
    }
    return v;
}

static double to_double(Args *a, const char *s) {
    if (!s || !*s) return 0;
    char *end;
    double v = strtod(s, &end);
    if (end == s || *end != '\0') {
        fprintf(stderr, "ember: %s: %s: invalid number\n", a->prog, s);
        a->status = 1;
    }
    return v;
}

/* Handle one conversion; `spec` points just after '%'. Returns the bytes consumed. */
static size_t conversion(Args *a, const char *spec, Str *out) {
    char flags[8];
    size_t i = 0, nf = 0;
    while (spec[i] && strchr("-+ #0", spec[i]) && nf < sizeof flags - 1) flags[nf++] = spec[i++];
    flags[nf] = '\0';
    char width[16] = "", prec[16] = "";
    size_t k = 0;
    if (spec[i] == '*') {
        snprintf(width, sizeof width, "%lld", to_int(a, next_arg(a)));
        i++;
    } else {
        while (isdigit((unsigned char)spec[i]) && k < sizeof width - 1) width[k++] = spec[i++];
        width[k] = '\0';
    }
    int has_prec = 0;
    if (spec[i] == '.') {
        has_prec = 1;
        i++;
        if (spec[i] == '*') {
            snprintf(prec, sizeof prec, "%lld", to_int(a, next_arg(a)));
            i++;
        } else {
            k = 0;
            while (isdigit((unsigned char)spec[i]) && k < sizeof prec - 1) prec[k++] = spec[i++];
            prec[k] = '\0';
        }
    }
    char conv = spec[i];
    if (!conv) {
        fprintf(stderr, "ember: %s: missing format character\n", a->prog);
        a->status = 1;
        return i;
    }
    i++;
    char fmt[64];
    char buf[512];
    const char *arg;
    switch (conv) {
    case '%':
        str_putc(out, '%');
        break;
    case 'd':
    case 'i':
    case 'u':
    case 'o':
    case 'x':
    case 'X': {
        arg = next_arg(a);
        snprintf(fmt, sizeof fmt, "%%%s%s%s%s%sll%c", flags, width, has_prec ? "." : "", has_prec ? prec : "", "",
                 conv == 'i' ? 'd' : conv);
        long long v = to_int(a, arg);
        int n = snprintf(buf, sizeof buf, fmt, v);
        if (n > 0 && (size_t)n < sizeof buf) str_putn(out, buf, (size_t)n);
        break;
    }
    case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': {
        arg = next_arg(a);
        snprintf(fmt, sizeof fmt, "%%%s%s%s%s%c", flags, width, has_prec ? "." : "", has_prec ? prec : "", conv);
        int n = snprintf(buf, sizeof buf, fmt, to_double(a, arg));
        if (n > 0 && (size_t)n < sizeof buf) str_putn(out, buf, (size_t)n);
        break;
    }
    case 'c': {
        arg = next_arg(a);
        snprintf(fmt, sizeof fmt, "%%%s%ss", flags, width);
        char one[2] = {arg && *arg ? *arg : '\0', '\0'};
        int n = snprintf(buf, sizeof buf, fmt, one);
        if (n > 0 && (size_t)n < sizeof buf) str_putn(out, buf, (size_t)n);
        break;
    }
    case 's':
    case 'b': {
        arg = next_arg(a);
        Str text;
        str_init(&text);
        if (conv == 'b') expand_b(arg ? arg : "", &text, &a->stop);
        else str_puts(&text, arg ? arg : "");
        snprintf(fmt, sizeof fmt, "%%%s%s%s%ss", flags, width, has_prec ? "." : "", has_prec ? prec : "");
        int need = snprintf(NULL, 0, fmt, text.data);
        if (need >= 0) {
            char *big = xmalloc((size_t)need + 1);
            snprintf(big, (size_t)need + 1, fmt, text.data);
            str_putn(out, big, (size_t)need);
            xfree(big);
        }
        str_free(&text);
        break;
    }
    default:
        fprintf(stderr, "ember: %s: %%%c: invalid conversion\n", a->prog, conv);
        a->status = 2;
        a->stop = 1;
        break;
    }
    return i;
}

/* Run the format once. Returns the number of arguments it consumed. */
static int run_format(Args *a, const char *format, Str *out) {
    int start = a->next;
    for (size_t i = 0; format[i] && !a->stop;) {
        if (format[i] == '%') {
            i += 1 + conversion(a, format + i + 1, out);
        } else if (format[i] == '\\' && format[i + 1]) {
            i += 1 + escape(format + i + 1, out, 0, &a->stop);
        } else {
            str_putc(out, format[i++]);
        }
    }
    return a->next - start;
}

int cmd_printf(Shell *sh, int argc, char **argv) {
    (void)sh;
    if (argc >= 2 && strcmp(argv[1], "--") == 0) {
        argv++;
        argc--;
    }
    if (argc < 2) {
        fprintf(stderr, "ember: printf: usage: printf format [argument ...]\n");
        return 2;
    }
    Args a = {argv + 2, argc - 2, 0, 0, 0, "printf"};
    Str out;
    str_init(&out);
    /* The format is reused until every argument has been consumed. */
    do {
        int used = run_format(&a, argv[1], &out);
        if (used == 0) break;
    } while (a.next < a.n && !a.stop);
    if (out.len && fwrite(out.data, 1, out.len, stdout) != out.len) a.status = 1;
    str_free(&out);
    return a.status;
}
