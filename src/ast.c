#include "ast.h"

Command *command_new_kind(CmdKind kind) {
    Command *c = xcalloc(1, sizeof *c);
    c->kind = kind;
    c->refs = 1;
    vec_init(&c->assigns);
    vec_init(&c->words);
    return c;
}

Command *command_new(void) {
    return command_new_kind(C_SIMPLE);
}

Command *command_ref(Command *c) {
    c->refs++;
    return c;
}

void command_free(Command *c) {
    if (!c) return;
    if (--c->refs > 0) return;
    list_delete(c->body);
    for (size_t i = 0; i < c->nlists; i++) list_delete(c->lists[i]);
    xfree(c->lists);
    for (size_t i = 0; i < c->nclauses; i++) {
        vec_free_all(&c->clauses[i].patterns);
        list_delete(c->clauses[i].body);
    }
    xfree(c->clauses);
    xfree(c->name);
    command_free(c->fn_body);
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
    c->redirs[c->nredirs].literal = 0;
    c->nredirs++;
}

void command_add_list(Command *c, List *l) {
    c->lists = xrealloc(c->lists, (c->nlists + 1) * sizeof *c->lists);
    c->lists[c->nlists++] = l;
}

void command_add_clause(Command *c, Vec patterns, List *body) {
    c->clauses = xrealloc(c->clauses, (c->nclauses + 1) * sizeof *c->clauses);
    c->clauses[c->nclauses].patterns = patterns;
    c->clauses[c->nclauses].body = body;
    c->nclauses++;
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

List *list_new(void) {
    List *l = xmalloc(sizeof *l);
    list_init(l);
    return l;
}

void list_delete(List *l) {
    if (!l) return;
    list_free(l);
    xfree(l);
}
