#include "shell.h"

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
    return v ? v->value : NULL;
}

void shell_set(Shell *sh, const char *name, const char *value) {
    Var *v = find_var(sh, name);
    if (v) {
        char *copy = xstrdup(value);
        xfree(v->value);
        v->value = copy;
        return;
    }
    if (sh->nvars == sh->cvars) {
        sh->cvars = sh->cvars ? sh->cvars * 2 : 32;
        sh->vars = xrealloc(sh->vars, sh->cvars * sizeof(Var));
    }
    sh->vars[sh->nvars].name = xstrdup(name);
    sh->vars[sh->nvars].value = xstrdup(value);
    sh->vars[sh->nvars].exported = 0;
    sh->nvars++;
}

void shell_export(Shell *sh, const char *name) {
    Var *v = find_var(sh, name);
    if (!v) {
        shell_set(sh, name, "");
        v = find_var(sh, name);
    }
    v->exported = 1;
}

int shell_is_exported(const Shell *sh, const char *name) {
    const Var *v = find_var(sh, name);
    return v && v->exported;
}

int shell_unset(Shell *sh, const char *name) {
    Var *v = find_var(sh, name);
    if (!v) return 0;
    xfree(v->name);
    xfree(v->value);
    size_t idx = (size_t)(v - sh->vars);
    memmove(v, v + 1, (sh->nvars - idx - 1) * sizeof(Var));
    sh->nvars--;
    return 1;
}
