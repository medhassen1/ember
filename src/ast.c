#include "ast.h"

Command *command_new(void) {
    Command *c = xcalloc(1, sizeof *c);
    vec_init(&c->assigns);
    vec_init(&c->words);
    return c;
}

void command_free(Command *c) {
    if (!c) return;
    vec_free_all(&c->assigns);
    vec_free_all(&c->words);
    for (size_t i = 0; i < c->nredirs; i++) xfree(c->redirs[i].target);
    xfree(c->redirs);
    xfree(c);
}

void command_add_redir(Command *c, int fd, RedirKind kind, char *target) {
    if (c->nredirs == c->credirs) {
        c->credirs = c->credirs ? c->credirs * 2 : 4;
        c->redirs = xrealloc(c->redirs, c->credirs * sizeof(Redir));
    }
    c->redirs[c->nredirs].fd = fd;
    c->redirs[c->nredirs].kind = kind;
    c->redirs[c->nredirs].target = target;
    c->nredirs++;
}
