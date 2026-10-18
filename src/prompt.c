#include "prompt.h"

#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define EMBER_VERSION_STRING "0.1.0"

/* Working directory with $HOME shortened to "~". */
static char *shortened_cwd(const Shell *sh) {
    const char *pwd = shell_get(sh, "PWD");
    const char *home = shell_get(sh, "HOME");
    char cwd[PATH_MAX];
    if (!pwd && getcwd(cwd, sizeof cwd)) pwd = cwd;
    if (!pwd) return xstrdup("?");
    size_t hl = home ? strlen(home) : 0;
    if (hl > 1 && strncmp(pwd, home, hl) == 0 && (pwd[hl] == '\0' || pwd[hl] == '/')) {
        Str s;
        str_init(&s);
        str_putc(&s, '~');
        str_puts(&s, pwd + hl);
        char *out = str_take(&s);
        str_free(&s);
        return out;
    }
    return xstrdup(pwd);
}

static const char *base_name(const char *path) {
    if (strcmp(path, "/") == 0 || strcmp(path, "~") == 0) return path;
    const char *slash = strrchr(path, '/');
    return slash && slash[1] ? slash + 1 : path;
}

static void put_user(const Shell *sh, Str *out) {
    const char *user = shell_get(sh, "USER");
    if (!user || !*user) {
        struct passwd *pw = getpwuid(geteuid());
        user = pw ? pw->pw_name : "user";
    }
    str_puts(out, user);
}

static void put_host(Str *out, int full) {
    char host[256];
    if (gethostname(host, sizeof host) != 0) strcpy(host, "localhost");
    host[sizeof host - 1] = '\0';
    if (!full) {
        char *dot = strchr(host, '.');
        if (dot) *dot = '\0';
    }
    str_puts(out, host);
}

/* Every caller passes a literal format, so the check is safe to relax here. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
static void put_time(Str *out, const char *fmt) {
    char buf[64];
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (strftime(buf, sizeof buf, fmt, &tm) > 0) str_puts(out, buf);
}
#pragma GCC diagnostic pop

static size_t job_count(const Shell *sh) {
    size_t n = 0;
    for (size_t i = 0; i < sh->jobs.len; i++) {
        if (sh->jobs.items[i]->state != JOB_DONE) n++;
    }
    return n;
}

char *prompt_expand(Shell *sh, const char *fmt) {
    Str out;
    str_init(&out);
    for (const char *p = fmt; *p; p++) {
        if (*p != '\\' || !p[1]) {
            str_putc(&out, *p);
            continue;
        }
        char c = *++p;
        switch (c) {
        case 'u': put_user(sh, &out); break;
        case 'h': put_host(&out, 0); break;
        case 'H': put_host(&out, 1); break;
        case 'w': {
            char *w = shortened_cwd(sh);
            str_puts(&out, w);
            xfree(w);
            break;
        }
        case 'W': {
            char *w = shortened_cwd(sh);
            str_puts(&out, base_name(w));
            xfree(w);
            break;
        }
        case '$': str_putc(&out, geteuid() == 0 ? '#' : '$'); break;
        case '?': str_printf(&out, "%d", sh->last_status); break;
        case 'j': str_printf(&out, "%zu", job_count(sh)); break;
        case '!': str_printf(&out, "%lu", history_number(&sh->history, history_len(&sh->history))); break;
        case 't': put_time(&out, "%H:%M:%S"); break;
        case 'T': put_time(&out, "%I:%M:%S"); break;
        case 'A': put_time(&out, "%H:%M"); break;
        case '@': put_time(&out, "%I:%M %p"); break;
        case 'd': put_time(&out, "%a %b %d"); break;
        case 's': str_puts(&out, "ember"); break;
        case 'v': str_puts(&out, EMBER_VERSION_STRING); break;
        case 'n': str_putc(&out, '\n'); break;
        case 'r': str_putc(&out, '\r'); break;
        case 'a': str_putc(&out, '\a'); break;
        case 'e': str_putc(&out, '\033'); break;
        case '\\': str_putc(&out, '\\'); break;
        case '[':
        case ']': break;
        case '0': case '1': case '2': case '3': {
            int v = 0, digits = 0;
            while (digits < 3 && p[digits] >= '0' && p[digits] <= '7') v = v * 8 + (p[digits++] - '0');
            str_putc(&out, (char)v);
            p += digits - 1;
            break;
        }
        default:
            str_putc(&out, '\\');
            str_putc(&out, c);
            break;
        }
    }
    char *result = str_take(&out);
    str_free(&out);
    return result;
}

char *prompt_primary(Shell *sh) {
    const char *ps1 = shell_get(sh, "PS1");
    if (ps1) return prompt_expand(sh, ps1);
    return prompt_expand(sh, sh->last_status ? "ember[\\?]:\\w\\$ " : "ember:\\w\\$ ");
}

char *prompt_secondary(Shell *sh) {
    const char *ps2 = shell_get(sh, "PS2");
    return prompt_expand(sh, ps2 ? ps2 : "> ");
}
