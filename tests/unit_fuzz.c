/* Seeded randomised robustness tests: arbitrary input must never crash, hang
 * or leak in the tokenizer, parser or expander. Run under ASan/UBSan in CI. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "arith.h"
#include "brace.h"
#include "expand.h"
#include "parser.h"
#include "test.h"
#include "token.h"

static unsigned long long g_state;

static void seed(unsigned long long s) {
    g_state = s ? s : 0x9E3779B97F4A7C15ULL;
}

static unsigned long long rnd(void) {
    g_state ^= g_state << 13;
    g_state ^= g_state >> 7;
    g_state ^= g_state << 17;
    return g_state;
}

static size_t below(size_t n) {
    return (size_t)(rnd() % n);
}

static const char *const PIECES[] = {
    "a", "b", "echo", "x=1", "$x", "${x}", "${x:-d}", "${x#a}", "${#x}", "$((1+2))", "$(echo hi)", "`echo t`",
    "\"q\"", "'q'", "\\", "\\n", "*", "?", "[a-c]", "{a,b}", "{1..3}", "~", "|", "||", "&&", ";", "&", ";;",
    "(", ")", "{", "}", "<", ">", ">>", "<<", "<<-", "<<<", ">|", ">&", "<&", "2>", "!", "#", "\n", " ", "  ",
    "if", "then", "elif", "else", "fi", "while", "until", "do", "done", "for", "in", "case", "esac", "function",
    "f()", "$", "$(", "${", "`", "\"", "'", "$((", "))", "<<EOF\nbody\nEOF\n", "<<'E'\n$x\nE\n", "=", "$?", "$@",
    "\"$@\"", "$*", "--", "-", "%", "!!", "\xc3\xa9", "\xff", "\t",
};
#define NPIECES (sizeof PIECES / sizeof PIECES[0])

static char *random_program(size_t max_pieces) {
    Str s;
    str_init(&s);
    size_t n = 1 + below(max_pieces);
    for (size_t i = 0; i < n; i++) {
        str_puts(&s, PIECES[below(NPIECES)]);
        if (below(3) != 0) str_putc(&s, ' ');
    }
    char *r = str_take(&s);
    str_free(&s);
    return r;
}

static void parse_only(const char *src) {
    List l;
    list_init(&l);
    char *err = parse_source(src, &l);
    xfree(err);
    list_free(&l);
}

TEST(fuzz_tokenizer_and_parser_survive_token_soup) {
    seed(1);
    long before = xalloc_live();
    for (int i = 0; i < 20000; i++) {
        char *p = random_program(24);
        parse_only(p);
        xfree(p);
    }
    CHECK_INT(xalloc_live(), before);
}

TEST(fuzz_parser_survives_random_bytes) {
    seed(2);
    long before = xalloc_live();
    for (int i = 0; i < 5000; i++) {
        size_t n = below(80);
        char *buf = xmalloc(n + 1);
        for (size_t k = 0; k < n; k++) {
            buf[k] = (char)(1 + below(255));
        }
        buf[n] = '\0';
        parse_only(buf);
        xfree(buf);
    }
    CHECK_INT(xalloc_live(), before);
}

static const char *const SEEDS[] = {
    "for i in 1 2 3; do echo $i; done",
    "if [ -f x ]; then echo yes; elif true; then echo no; else echo maybe; fi",
    "case $x in a|b) echo ab;; *) echo other;; esac",
    "f() { local v=1; echo ${v:-d}; return 3; }; f && echo ok",
    "cat <<EOF | tr a b\nhello $x\nEOF\necho done",
    "while read l; do echo \"$l\"; done < file > out 2>&1",
    "echo $((1 + 2 * (3 - 1))) $(echo `echo nested`) {a,b}{1..3} \"$@\" '$x'",
    "( cd /; pwd ) && { echo a; echo b; } || echo c &",
};

TEST(fuzz_parser_survives_mutated_programs) {
    seed(3);
    long before = xalloc_live();
    for (int i = 0; i < 20000; i++) {
        const char *base = SEEDS[below(sizeof SEEDS / sizeof SEEDS[0])];
        Str s;
        str_init(&s);
        str_puts(&s, base);
        size_t edits = 1 + below(4);
        for (size_t e = 0; e < edits && s.len > 0; e++) {
            size_t at = below(s.len);
            switch (below(4)) {
            case 0: s.data[at] = (char)(1 + below(126)); break;                       /* replace */
            case 1: memmove(s.data + at, s.data + at + 1, s.len - at); s.len--; break; /* delete */
            case 2: str_puts(&s, PIECES[below(NPIECES)]); break;                      /* append */
            default: s.len = at; s.data[at] = '\0'; break;                            /* truncate */
            }
        }
        parse_only(s.data);
        str_free(&s);
    }
    CHECK_INT(xalloc_live(), before);
}

TEST(fuzz_arithmetic_never_crashes) {
    seed(4);
    static const char *const ATOMS[] = {"1", "0", "-1", "9223372036854775807", "x", "(", ")", "+", "-", "*", "/", "%",
                                        "<<", ">>", "&", "|", "^", "~", "!", "?", ":", "=", "+=", "&&", "||", ",",
                                        "==", "<", "0x", "08", "  ", "y=", "$", "2e", "))"};
    long before = xalloc_live();
    Shell sh;
    char *envp[] = {(char *)"x=5", NULL};
    shell_init(&sh, envp, "ember");
    for (int i = 0; i < 20000; i++) {
        Str s;
        str_init(&s);
        size_t n = below(10);
        for (size_t k = 0; k < n; k++) {
            str_puts(&s, ATOMS[below(sizeof ATOMS / sizeof ATOMS[0])]);
            if (below(2)) str_putc(&s, ' ');
        }
        long v = 0;
        char *err = NULL;
        if (arith_eval(&sh, s.data, &v, &err) != 0) xfree(err);
        str_free(&s);
    }
    shell_free(&sh);
    CHECK_INT(xalloc_live(), before);
}

TEST(fuzz_brace_expansion_is_bounded_and_leak_free) {
    seed(5);
    static const char *const ATOMS[] = {"{", "}", ",", "..", "1", "9", "a", "z", "-", "{1..", "x", "$", "'", "\"", "\\", "{a,b}", "{1..1000}"};
    long before = xalloc_live();
    for (int i = 0; i < 10000; i++) {
        Str s;
        str_init(&s);
        size_t n = 1 + below(8);
        for (size_t k = 0; k < n; k++) str_puts(&s, ATOMS[below(sizeof ATOMS / sizeof ATOMS[0])]);
        Vec out;
        vec_init(&out);
        brace_expand(s.data, &out);
        CHECK(out.len >= 1);
        vec_free_all(&out);
        str_free(&s);
    }
    CHECK_INT(xalloc_live(), before);
}

TEST(fuzz_expansion_of_random_words_is_leak_free) {
    seed(6);
    long before = xalloc_live();
    int saved_err = dup(STDERR_FILENO); /* expansion errors are expected noise here */
    int devnull = open("/dev/null", O_WRONLY);
    dup2(devnull, STDERR_FILENO);
    close(devnull);
    Shell sh;
    char *envp[] = {(char *)"x=hello world", (char *)"e=", NULL};
    shell_init(&sh, envp, "ember");
    static const char *const ATOMS[] = {"a", "$x", "${x}", "${x:-d}", "${e:=z}", "${x#h*}", "${x%%o*}", "${#x}", "${x:+y}", "${",
                                        "}", "\"", "'", "\\", "$((1+1))", "$(", "`", "~", "*", "?", "[", "$@", "\"$@\"", "$*", "${9}", "${x:?m}", "$", "$-"};
    for (int i = 0; i < 20000; i++) {
        Str s;
        str_init(&s);
        size_t n = 1 + below(6);
        for (size_t k = 0; k < n; k++) str_puts(&s, ATOMS[below(sizeof ATOMS / sizeof ATOMS[0])]);
        /* Skip words that would start a command substitution: those fork and run. */
        if (strstr(s.data, "$(") == NULL && strchr(s.data, '`') == NULL) {
            Vec out;
            vec_init(&out);
            expand_word_fields(&sh, s.data, &out);
            sh.expand_error = 0;
            vec_free_all(&out);
            char *one = expand_word_string(&sh, s.data);
            sh.expand_error = 0;
            xfree(one);
        }
        str_free(&s);
    }
    shell_free(&sh);
    dup2(saved_err, STDERR_FILENO);
    close(saved_err);
    CHECK_INT(xalloc_live(), before);
}

TEST(brace_expansion_output_is_capped) {
    Vec out;
    vec_init(&out);
    brace_expand("{1..1000}{1..1000}{1..1000}", &out);
    CHECK(out.len <= 100000);
    vec_free_all(&out);
    vec_init(&out);
    brace_expand("{a,b}{c,d}{e,f}", &out);
    CHECK_INT(out.len, 8); /* well under the cap: unaffected */
    vec_free_all(&out);
}
