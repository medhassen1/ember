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

Pipeline *pipeline_new(void) {
    return xcalloc(1, sizeof(Pipeline));
}

void pipeline_free(Pipeline *p) {
    if (!p) return;
    for (size_t i = 0; i < p->n; i++) command_free(p->cmds[i]);
    xfree(p->cmds);
    xfree(p);
}

void pipeline_add(Pipeline *p, Command *c) {
    p->cmds = xrealloc(p->cmds, (p->n + 1) * sizeof(Command *));
    p->cmds[p->n++] = c;
}

void list_init(List *l) {
    l->items = NULL;
    l->n = l->cap = 0;
}

void list_free(List *l) {
    for (size_t i = 0; i < l->n; i++) pipeline_free(l->items[i].pipeline);
    xfree(l->items);
    list_init(l);
}

void list_add(List *l, Pipeline *p, ListOp op) {
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 8;
        l->items = xrealloc(l->items, l->cap * sizeof(ListItem));
    }
    l->items[l->n].pipeline = p;
    l->items[l->n].op = op;
    l->n++;
}
