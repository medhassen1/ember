#include "complete.h"

#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "builtins.h"

static int cmp_str(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void sort_unique(Vec *v) {
    if (v->len < 2) return;
    qsort(v->items, v->len, sizeof(char *), cmp_str);
    size_t w = 1;
    for (size_t r = 1; r < v->len; r++) {
        if (strcmp(v->items[r], v->items[w - 1]) == 0) xfree(v->items[r]);
        else v->items[w++] = v->items[r];
    }
    v->len = w;
}

char *common_prefix(const Vec *items) {
    if (items->len == 0) return xstrdup("");
    const char *first = items->items[0];
    size_t n = strlen(first);
    for (size_t i = 1; i < items->len; i++) {
        const char *s = items->items[i];
        size_t k = 0;
        while (k < n && s[k] == first[k]) k++;
        n = k;
    }
    return xstrndup(first, n);
}

void complete_escape(const char *s, Str *out) {
    for (; *s; s++) {
        if (strchr(" \t\n'\"\\$`*?[]{}()<>|&;#!~", *s)) str_putc(out, '\\');
        str_putc(out, *s);
    }
}

/* Remove backslashes from a typed word to get the literal text. */
static char *unescape(const char *s) {
    Str out;
    str_init(&out);
    for (; *s; s++) {
        if (*s == '\\' && s[1]) s++;
        str_putc(&out, *s);
    }
    char *r = str_take(&out);
    str_free(&out);
    return r;
}

static void add_if_prefix(Vec *out, const char *name, const char *prefix) {
    if (strncmp(name, prefix, strlen(prefix)) == 0) vec_push(out, xstrdup(name));
}

static void complete_command(Shell *sh, const char *prefix, Vec *out) {
    size_t n;
    const Builtin *t = builtin_table(&n);
    for (size_t i = 0; i < n; i++) add_if_prefix(out, t[i].name, prefix);
    for (size_t i = 0; i < sh->nfuncs; i++) add_if_prefix(out, sh->funcs[i].name, prefix);
    for (size_t i = 0; i < sh->naliases; i++) add_if_prefix(out, sh->aliases[i].name, prefix);
    const char *path = shell_get(sh, "PATH");
    if (!path) return;
    char *copy = xstrdup(path);
    for (char *save = NULL, *dir = strtok_r(copy, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
        DIR *d = opendir(dir);
        if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.' && prefix[0] != '.') continue;
            if (strncmp(e->d_name, prefix, strlen(prefix)) != 0) continue;
            char full[4096];
            snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
            struct stat st;
            if (stat(full, &st) == 0 && S_ISREG(st.st_mode) && access(full, X_OK) == 0) {
                vec_push(out, xstrdup(e->d_name));
            }
        }
        closedir(d);
    }
    xfree(copy);
}

static void complete_variable(Shell *sh, const char *prefix, Vec *out) {
    for (size_t i = 0; i < shell_var_count(sh); i++) {
        const Var *v = shell_var_at(sh, i);
        if (v->isset) add_if_prefix(out, v->name, prefix);
    }
}

static void complete_file(Shell *sh, const char *word, Vec *out) {
    char *lit = unescape(word);
    const char *slash = strrchr(lit, '/');
    char *dir_part = slash ? xstrndup(lit, (size_t)(slash - lit) + 1) : xstrdup("");
    const char *base = slash ? slash + 1 : lit;
    char *open_dir = NULL;
    if (dir_part[0] == '~' && (dir_part[1] == '/' || dir_part[1] == '\0')) {
        const char *home = shell_get(sh, "HOME");
        Str s;
        str_init(&s);
        str_puts(&s, home ? home : "");
        str_puts(&s, dir_part + 1);
        open_dir = str_take(&s);
        str_free(&s);
    } else {
        open_dir = xstrdup(dir_part[0] ? dir_part : ".");
    }
    DIR *d = opendir(open_dir);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
            if (e->d_name[0] == '.' && base[0] != '.') continue;
            if (strncmp(e->d_name, base, strlen(base)) != 0) continue;
            char full[4096];
            snprintf(full, sizeof full, "%s/%s", open_dir, e->d_name);
            struct stat st;
            int is_dir = stat(full, &st) == 0 && S_ISDIR(st.st_mode);
            Str cand;
            str_init(&cand);
            complete_escape(dir_part, &cand);
            complete_escape(e->d_name, &cand);
            if (is_dir) str_putc(&cand, '/');
            vec_push(out, str_take(&cand));
            str_free(&cand);
        }
        closedir(d);
    }
    xfree(open_dir);
    xfree(dir_part);
    xfree(lit);
}

/* Start of the word under the cursor and whether it is in command position. */
static size_t word_start(const char *line, size_t len, int *command_pos) {
    size_t start = 0;
    int in_single = 0, in_double = 0;
    int cmd = 1;
    for (size_t i = 0; i < len; i++) {
        char c = line[i];
        if (c == '\\' && i + 1 < len && !in_single) {
            i++;
            continue;
        }
        if (in_single) { if (c == '\'') in_single = 0; continue; }
        if (in_double) { if (c == '"') in_double = 0; continue; }
        if (c == '\'') in_single = 1;
        else if (c == '"') in_double = 1;
        else if (c == ' ' || c == '\t') {
            start = i + 1;
            cmd = 0;
        } else if (strchr("|&;(", c)) {
            start = i + 1;
            cmd = 1;
        }
    }
    /* A command position persists across leading blanks after an operator. */
    if (!cmd) {
        size_t k = start;
        while (k > 0 && (line[k - 1] == ' ' || line[k - 1] == '\t')) k--;
        cmd = k == 0 || strchr("|&;(", line[k - 1]) != NULL;
    }
    *command_pos = cmd;
    return start;
}

char *complete_line(Shell *sh, const char *line, size_t *start, Vec *out) {
    size_t len = strlen(line);
    int cmd;
    *start = word_start(line, len, &cmd);
    char *word = xstrndup(line + *start, len - *start);
    if (word[0] == '$' && word[1] != '(' && word[1] != '{') {
        Vec names;
        vec_init(&names);
        complete_variable(sh, word + 1, &names);
        for (size_t i = 0; i < names.len; i++) {
            Str s;
            str_init(&s);
            str_putc(&s, '$');
            str_puts(&s, names.items[i]);
            vec_push(out, str_take(&s));
            str_free(&s);
        }
        vec_free_all(&names);
    } else if (cmd && !strchr(word, '/') && word[0] != '~') {
        complete_command(sh, word, out);
    } else {
        complete_file(sh, word, out);
    }
    sort_unique(out);
    char *common = common_prefix(out);
    xfree(word);
    return common;
}
