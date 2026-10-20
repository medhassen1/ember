#include "shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Var *find_var(const Shell *sh, const char *name) {
    for (size_t i = 0; i < sh->nvars; i++) {
        if (strcmp(sh->vars[i].name, name) == 0) return &sh->vars[i];
    }
    return NULL;
}

const char *shell_get(const Shell *sh, const char *name) {
    const Var *v = find_var(sh, name);
    return v && v->isset ? v->value : NULL;
}

void shell_set(Shell *sh, const char *name, const char *value) {
    Var *v = find_var(sh, name);
    if (v && v->readonly) {
        fprintf(stderr, "ember: %s: readonly variable\n", name);
        sh->expand_error = 1; /* abort the command doing the assignment */
        return;
    }
    if (v) {
        char *copy = xstrdup(value);
        xfree(v->value);
        v->value = copy;
        v->isset = 1;
        return;
    }
    if (sh->nvars == sh->cvars) {
        sh->cvars = sh->cvars ? sh->cvars * 2 : 32;
        sh->vars = xrealloc(sh->vars, sh->cvars * sizeof(Var));
    }
    sh->vars[sh->nvars].name = xstrdup(name);
    sh->vars[sh->nvars].value = xstrdup(value);
    sh->vars[sh->nvars].exported = 0;
    sh->vars[sh->nvars].isset = 1;
    sh->vars[sh->nvars].readonly = 0;
    sh->nvars++;
}

void shell_export(Shell *sh, const char *name) {
    Var *v = find_var(sh, name);
    if (!v) {
        shell_set(sh, name, "");
        v = find_var(sh, name);
        v->isset = 0; /* exported but still unset: not in the environment, not in `set` */
    }
    v->exported = 1;
}

int shell_is_readonly(const Shell *sh, const char *name) {
    const Var *v = find_var(sh, name);
    return v && v->readonly;
}

void shell_set_readonly(Shell *sh, const char *name) {
    Var *v = find_var(sh, name);
    if (!v) {
        shell_set(sh, name, "");
        v = find_var(sh, name);
        v->isset = 0;
    }
    v->readonly = 1;
}

int shell_is_exported(const Shell *sh, const char *name) {
    const Var *v = find_var(sh, name);
    return v && v->exported;
}

int shell_unset(Shell *sh, const char *name) {
    Var *v = find_var(sh, name);
    if (!v) return 0;
    if (v->readonly) return 0;
    xfree(v->name);
    xfree(v->value);
    size_t idx = (size_t)(v - sh->vars);
    memmove(v, v + 1, (sh->nvars - idx - 1) * sizeof(Var));
    sh->nvars--;
    return 1;
}

char **shell_build_env(const Shell *sh) {
    size_t n = 0;
    for (size_t i = 0; i < sh->nvars; i++) n += sh->vars[i].exported && sh->vars[i].isset;
    char **env = xmalloc((n + 1) * sizeof(char *));
    size_t k = 0;
    for (size_t i = 0; i < sh->nvars; i++) {
        if (!sh->vars[i].exported || !sh->vars[i].isset) continue;
        size_t nl = strlen(sh->vars[i].name), vl = strlen(sh->vars[i].value);
        char *entry = xmalloc(nl + vl + 2);
        memcpy(entry, sh->vars[i].name, nl);
        entry[nl] = '=';
        memcpy(entry + nl + 1, sh->vars[i].value, vl + 1);
        env[k++] = entry;
    }
    env[k] = NULL;
    return env;
}

void shell_free_env(char **env) {
    if (!env) return;
    for (size_t i = 0; env[i]; i++) xfree(env[i]);
    xfree(env);
}

static int cmp_var(const void *a, const void *b) {
    return strcmp((*(const Var *const *)a)->name, (*(const Var *const *)b)->name);
}

size_t shell_var_count(const Shell *sh) {
    return sh->nvars;
}

const Var *shell_var_at(const Shell *sh, size_t sorted_index) {
    const Var **order = xmalloc((sh->nvars + 1) * sizeof(Var *));
    for (size_t i = 0; i < sh->nvars; i++) order[i] = &sh->vars[i];
    qsort(order, sh->nvars, sizeof(Var *), cmp_var);
    const Var *v = sorted_index < sh->nvars ? order[sorted_index] : NULL;
    xfree(order);
    return v;
}

/* ---- aliases ---- */

static Alias *find_alias(const Shell *sh, const char *name) {
    for (size_t i = 0; i < sh->naliases; i++) {
        if (strcmp(sh->aliases[i].name, name) == 0) return &sh->aliases[i];
    }
    return NULL;
}

const char *shell_alias_get(const Shell *sh, const char *name) {
    const Alias *a = find_alias(sh, name);
    return a ? a->value : NULL;
}

void shell_alias_set(Shell *sh, const char *name, const char *value) {
    Alias *a = find_alias(sh, name);
    if (a) {
        char *copy = xstrdup(value);
        xfree(a->value);
        a->value = copy;
        return;
    }
    if (sh->naliases == sh->caliases) {
        sh->caliases = sh->caliases ? sh->caliases * 2 : 8;
        sh->aliases = xrealloc(sh->aliases, sh->caliases * sizeof(Alias));
    }
    sh->aliases[sh->naliases].name = xstrdup(name);
    sh->aliases[sh->naliases].value = xstrdup(value);
    sh->naliases++;
}

int shell_alias_unset(Shell *sh, const char *name) {
    Alias *a = find_alias(sh, name);
    if (!a) return 0;
    xfree(a->name);
    xfree(a->value);
    size_t idx = (size_t)(a - sh->aliases);
    memmove(a, a + 1, (sh->naliases - idx - 1) * sizeof(Alias));
    sh->naliases--;
    return 1;
}

/* ---- lifecycle ---- */

void shell_set_params(Shell *sh, char *const *argv, size_t argc) {
    vec_free_all(&sh->params);
    for (size_t i = 0; i < argc; i++) vec_push(&sh->params, xstrdup(argv[i]));
}

void shell_init(Shell *sh, char **envp, const char *name) {
    memset(sh, 0, sizeof *sh);
    history_init(&sh->history);
    vec_init(&sh->params);
    jobs_init(&sh->jobs);
    sh->tty = -1;
    sh->warn_seq = (unsigned)-1;
    sh->name = xstrdup(name ? name : "ember");
    sh->pid = getpid();
    for (size_t i = 0; envp && envp[i]; i++) {
        const char *eq = strchr(envp[i], '=');
        if (!eq || eq == envp[i]) continue;
        char *key = xstrndup(envp[i], (size_t)(eq - envp[i]));
        shell_set(sh, key, eq + 1);
        shell_export(sh, key);
        xfree(key);
    }
    if (!shell_get(sh, "PATH")) shell_set(sh, "PATH", "/usr/local/bin:/usr/bin:/bin");
    if (!shell_get(sh, "IFS")) shell_set(sh, "IFS", " \t\n");
}

/* ---- functions ------------------------------------------------------------ */

static Func *find_func(const Shell *sh, const char *name) {
    for (size_t i = 0; i < sh->nfuncs; i++) {
        if (strcmp(sh->funcs[i].name, name) == 0) return &sh->funcs[i];
    }
    return NULL;
}

void shell_func_set(Shell *sh, const char *name, Command *body) {
    Func *f = find_func(sh, name);
    if (f) {
        Command *old = f->body;
        f->body = command_ref(body);
        command_free(old);
        return;
    }
    if (sh->nfuncs == sh->cfuncs) {
        sh->cfuncs = sh->cfuncs ? sh->cfuncs * 2 : 8;
        sh->funcs = xrealloc(sh->funcs, sh->cfuncs * sizeof *sh->funcs);
    }
    sh->funcs[sh->nfuncs].name = xstrdup(name);
    sh->funcs[sh->nfuncs].body = command_ref(body);
    sh->nfuncs++;
}

const Func *shell_func_get(const Shell *sh, const char *name) {
    return find_func(sh, name);
}

int shell_func_unset(Shell *sh, const char *name) {
    Func *f = find_func(sh, name);
    if (!f) return 0;
    xfree(f->name);
    command_free(f->body);
    size_t idx = (size_t)(f - sh->funcs);
    memmove(f, f + 1, (sh->nfuncs - idx - 1) * sizeof *f);
    sh->nfuncs--;
    return 1;
}

/* ---- function frames and `local` ------------------------------------------------ */

void shell_frame_push(Shell *sh) {
    if (sh->nframes == sh->cframes) {
        sh->cframes = sh->cframes ? sh->cframes * 2 : 8;
        sh->frames = xrealloc(sh->frames, sh->cframes * sizeof *sh->frames);
    }
    memset(&sh->frames[sh->nframes], 0, sizeof sh->frames[0]);
    sh->nframes++;
}

void shell_frame_pop(Shell *sh) {
    if (sh->nframes == 0) return;
    Frame *f = &sh->frames[sh->nframes - 1];
    for (size_t i = f->n; i-- > 0;) {
        LocalSave *s = &f->saves[i];
        if (s->was_set) {
            shell_set(sh, s->name, s->old);
            if (s->was_exported) shell_export(sh, s->name);
        } else {
            shell_unset(sh, s->name);
        }
        xfree(s->name);
        xfree(s->old);
    }
    xfree(f->saves);
    sh->nframes--;
}

void shell_local_declare(Shell *sh, const char *name) {
    if (sh->nframes == 0) return;
    Frame *f = &sh->frames[sh->nframes - 1];
    for (size_t i = 0; i < f->n; i++) {
        if (strcmp(f->saves[i].name, name) == 0) return;
    }
    if (f->n == f->cap) {
        f->cap = f->cap ? f->cap * 2 : 4;
        f->saves = xrealloc(f->saves, f->cap * sizeof *f->saves);
    }
    LocalSave *s = &f->saves[f->n++];
    const char *old = shell_get(sh, name);
    s->name = xstrdup(name);
    s->was_set = old != NULL;
    s->old = old ? xstrdup(old) : NULL;
    s->was_exported = shell_is_exported(sh, name);
}

void shell_free(Shell *sh) {
    while (sh->nframes) shell_frame_pop(sh);
    xfree(sh->frames);
    for (size_t i = 0; i < sh->nfuncs; i++) {
        xfree(sh->funcs[i].name);
        command_free(sh->funcs[i].body);
    }
    xfree(sh->funcs);
    for (size_t i = 0; i < 65; i++) xfree(sh->traps[i]);
    for (size_t i = 0; i < sh->nvars; i++) {
        xfree(sh->vars[i].name);
        xfree(sh->vars[i].value);
    }
    xfree(sh->vars);
    for (size_t i = 0; i < sh->naliases; i++) {
        xfree(sh->aliases[i].name);
        xfree(sh->aliases[i].value);
    }
    xfree(sh->aliases);
    history_free(&sh->history);
    vec_free_all(&sh->params);
    jobs_free(&sh->jobs);
    xfree(sh->name);
    memset(sh, 0, sizeof *sh);
}
