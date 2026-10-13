#include "expand.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    if (strcmp(name, "#") == 0) {
        snprintf(buf, sizeof buf, "%zu", sh->params.len);
        return xstrdup(buf);
    }
    if (strcmp(name, "0") == 0) return xstrdup(sh->name);
    if (strcmp(name, "@") == 0 || strcmp(name, "*") == 0) {
        Str joined;
        str_init(&joined);
        for (size_t i = 0; i < sh->params.len; i++) {
            if (i) str_putc(&joined, ' ');
            str_puts(&joined, sh->params.items[i]);
        }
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
