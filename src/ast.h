#ifndef EMBER_AST_H
#define EMBER_AST_H

#include <stddef.h>

#include "util.h"

typedef enum {
    R_IN,       /* [n]< file  */
    R_OUT,      /* [n]> file  */
    R_APPEND,   /* [n]>> file */
    R_DUP_IN,   /* [n]<& fd   */
    R_DUP_OUT   /* [n]>& fd   */
} RedirKind;

typedef struct {
    int fd;          /* descriptor being redirected */
    RedirKind kind;
    char *target;    /* raw word, expanded at run time */
} Redir;

typedef struct {
    Vec assigns;     /* raw "NAME=value" words that precede the command */
    Vec words;       /* raw words: argv before expansion */
    Redir *redirs;
    size_t nredirs;
    size_t credirs;
} Command;

typedef struct {
    Command **cmds;
    size_t n;
    int negate;      /* leading "!" */
} Pipeline;

/* How a pipeline is joined to the one after it. */
typedef enum {
    OP_SEQ,  /* ; or newline */
    OP_AND,  /* && */
    OP_OR,   /* || */
    OP_BG    /* &  */
} ListOp;

typedef struct {
    Pipeline *pipeline;
    ListOp op;
} ListItem;

typedef struct {
    ListItem *items;
    size_t n;
    size_t cap;
} List;

Command *command_new(void);
void command_free(Command *c);
void command_add_redir(Command *c, int fd, RedirKind kind, char *target);
Pipeline *pipeline_new(void);
void pipeline_free(Pipeline *p);
void pipeline_add(Pipeline *p, Command *c);
void list_init(List *l);
void list_free(List *l);
void list_add(List *l, Pipeline *p, ListOp op);

#endif
