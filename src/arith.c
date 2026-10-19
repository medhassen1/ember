#include "arith.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 24

typedef struct {
    Shell *sh;
    const char *p;
    int skip;   /* >0 while parsing a branch that must not have effects */
    int depth;  /* nesting of variable-value evaluation */
    char *err;
} Arith;

static long fail(Arith *a, const char *msg) {
    if (!a->err) a->err = xstrdup(msg);
    return 0;
}

static void skip_ws(Arith *a) {
    while (*a->p == ' ' || *a->p == '\t' || *a->p == '\n') a->p++;
}

static long wrap_add(long x, long y) { return (long)((unsigned long)x + (unsigned long)y); }
static long wrap_sub(long x, long y) { return (long)((unsigned long)x - (unsigned long)y); }
static long wrap_mul(long x, long y) { return (long)((unsigned long)x * (unsigned long)y); }

static long parse_expr(Arith *a);
static long parse_assign(Arith *a);

/* Evaluate the text of a variable as an expression (so x="1+2" works). */
static long variable_value(Arith *a, const char *name) {
    const char *v = shell_get(a->sh, name);
    if (!v || !*v) return 0;
    if (a->depth >= MAX_DEPTH) return fail(a, "expression recursion level exceeded");
    Arith sub = {a->sh, v, 0, a->depth + 1, NULL};
    long r = parse_expr(&sub);
    skip_ws(&sub);
    if (!sub.err && *sub.p) sub.err = xstrdup("syntax error in variable value");
    if (sub.err) {
        if (!a->err) a->err = sub.err;
        else xfree(sub.err);
        return 0;
    }
    return r;
}

static long parse_number(Arith *a) {
    const char *s = a->p;
    char *end;
    errno = 0;
    int base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) base = 16;
    else if (s[0] == '0' && s[1] != '\0') base = 8;
    long v = (long)strtoul(s, &end, base == 8 ? 8 : (base == 16 ? 16 : 10));
    if (end == s || (base == 16 && end == s + 2)) return fail(a, "invalid number");
    if (isalnum((unsigned char)*end) || *end == '_') return fail(a, "invalid number");
    a->p = end;
    return v;
}

static long parse_primary(Arith *a) {
    skip_ws(a);
    char c = *a->p;
    if (c == '(') {
        a->p++;
        long v = parse_expr(a);
        skip_ws(a);
        if (*a->p != ')') return fail(a, "missing )");
        a->p++;
        return v;
    }
    if (isdigit((unsigned char)c)) return parse_number(a);
    if (isalpha((unsigned char)c) || c == '_') {
        const char *s = a->p;
        while (isalnum((unsigned char)*a->p) || *a->p == '_') a->p++;
        char *name = xstrndup(s, (size_t)(a->p - s));
        long v = variable_value(a, name);
        xfree(name);
        return v;
    }
    if (c == '\0') return fail(a, "unexpected end of expression");
    return fail(a, "syntax error: unexpected character");
}

static long parse_unary(Arith *a) {
    skip_ws(a);
    char c = *a->p;
    if (c == '+' || c == '-' || c == '!' || c == '~') {
        if ((c == '+' || c == '-') && a->p[1] == c) return fail(a, "++ and -- are not supported");
        a->p++;
        long v = parse_unary(a);
        switch (c) {
        case '-': return wrap_sub(0, v);
        case '!': return !v;
        case '~': return ~v;
        default: return v;
        }
    }
    return parse_primary(a);
}

typedef struct {
    const char *text;
    int prec;
} BinOp;

/* Longest operators first so "<<" wins over "<" and "<=" over "<". */
static const BinOp BINOPS[] = {
    {"||", 1}, {"&&", 2}, {"==", 6}, {"!=", 6}, {"<<", 8}, {">>", 8}, {"<=", 7},
    {">=", 7}, {"<", 7},  {">", 7},  {"|", 3},  {"^", 4},  {"&", 5},  {"+", 9},
    {"-", 9},  {"*", 10}, {"/", 10}, {"%", 10},
};

static const BinOp *peek_binop(const Arith *a) {
    for (size_t i = 0; i < sizeof BINOPS / sizeof BINOPS[0]; i++) {
        size_t n = strlen(BINOPS[i].text);
        if (strncmp(a->p, BINOPS[i].text, n) != 0) continue;
        /* "|" / "&" / "<" / ">" followed by "=" is an assignment operator, not ours. */
        if (n == 1 && a->p[1] == '=' && strchr("|&^+-*/%<>", a->p[0]) &&
            a->p[0] != '<' && a->p[0] != '>')
            return NULL;
        if (n == 2 && (a->p[0] == '<' || a->p[0] == '>') && a->p[0] == a->p[1] && a->p[2] == '=')
            return NULL;
        return &BINOPS[i];
    }
    return NULL;
}

static long apply_binop(Arith *a, const char *op, long x, long y) {
    switch (op[0]) {
    case '+': return wrap_add(x, y);
    case '-': return wrap_sub(x, y);
    case '*': return wrap_mul(x, y);
    case '/':
    case '%':
        if (a->skip) return 0;
        if (y == 0) return fail(a, "division by zero");
        if (y == -1) return op[0] == '/' ? wrap_sub(0, x) : 0;
        return op[0] == '/' ? x / y : x % y;
    case '|': return op[1] == '|' ? (x || y) : (x | y);
    case '&': return op[1] == '&' ? (x && y) : (x & y);
    case '^': return x ^ y;
    case '=': return x == y;
    case '!': return x != y;
    case '<':
        if (op[1] == '<') return (long)((unsigned long)x << ((unsigned long)y & 63));
        return op[1] == '=' ? x <= y : x < y;
    case '>':
        if (op[1] == '>') return x >> ((unsigned long)y & 63);
        return op[1] == '=' ? x >= y : x > y;
    }
    return 0;
}

static long parse_binary(Arith *a, int min_prec) {
    long left = parse_unary(a);
    for (;;) {
        skip_ws(a);
        const BinOp *op = peek_binop(a);
        if (!op || op->prec < min_prec) return left;
        a->p += strlen(op->text);
        int short_circuit = (op->text[0] == '|' && op->text[1] == '|' && left) ||
                            (op->text[0] == '&' && op->text[1] == '&' && !left);
        if (short_circuit) a->skip++;
        long right = parse_binary(a, op->prec + 1);
        if (short_circuit) a->skip--;
        left = apply_binop(a, op->text, left, right);
        if (a->err) return 0;
    }
}

static long parse_ternary(Arith *a) {
    long cond = parse_binary(a, 1);
    skip_ws(a);
    if (*a->p != '?') return cond;
    a->p++;
    if (!cond) a->skip++;
    long yes = parse_assign(a);
    if (!cond) a->skip--;
    skip_ws(a);
    if (*a->p != ':') return fail(a, "expected : in conditional expression");
    a->p++;
    if (cond) a->skip++;
    long no = parse_assign(a);
    if (cond) a->skip--;
    return cond ? yes : no;
}

/* Is there an assignment operator at a->p? Returns its length (0 if none)
 * and stores the binary operator text (or "" for plain "="). */
static size_t assign_op(const Arith *a, char *binop) {
    static const char *const ops[] = {"<<=", ">>=", "+=", "-=", "*=", "/=", "%=", "&=", "^=", "|=", "="};
    for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++) {
        size_t n = strlen(ops[i]);
        if (strncmp(a->p, ops[i], n) != 0) continue;
        if (strcmp(ops[i], "=") == 0 && a->p[1] == '=') return 0; /* "==" */
        size_t k = n - 1;
        memcpy(binop, ops[i], k);
        binop[k] = '\0';
        return n;
    }
    return 0;
}

static long parse_assign(Arith *a) {
    skip_ws(a);
    const char *save = a->p;
    if (isalpha((unsigned char)*a->p) || *a->p == '_') {
        const char *s = a->p;
        while (isalnum((unsigned char)*a->p) || *a->p == '_') a->p++;
        const char *name_end = a->p;
        skip_ws(a);
        char binop[4];
        size_t n = assign_op(a, binop);
        if (n) {
            char *name = xstrndup(s, (size_t)(name_end - s));
            a->p += n;
            long rhs = parse_assign(a);
            long result = rhs;
            if (binop[0] && !a->err) result = apply_binop(a, binop, variable_value(a, name), rhs);
            if (!a->skip && !a->err) {
                char buf[32];
                snprintf(buf, sizeof buf, "%ld", result);
                shell_set(a->sh, name, buf);
            }
            xfree(name);
            return result;
        }
        a->p = save;
    }
    return parse_ternary(a);
}

/* expr := assign (',' assign)* ; the value is the last one's */
static long parse_expr(Arith *a) {
    long v = parse_assign(a);
    skip_ws(a);
    while (!a->err && *a->p == ',') {
        a->p++;
        v = parse_assign(a);
        skip_ws(a);
    }
    return v;
}

int arith_eval(Shell *sh, const char *expr, long *out, char **err) {
    Arith a = {sh, expr, 0, 0, NULL};
    skip_ws(&a);
    if (!*a.p) {
        *out = 0;
        return 0; /* an empty expression is 0 */
    }
    long v = parse_expr(&a);
    skip_ws(&a);
    if (!a.err && *a.p) a.err = xstrdup("syntax error in expression");
    if (a.err) {
        *err = a.err;
        return -1;
    }
    *out = v;
    return 0;
}
