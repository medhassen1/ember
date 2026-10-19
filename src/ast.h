#ifndef EMBER_AST_H
#define EMBER_AST_H

#include <stddef.h>

#include "util.h"

typedef enum {
    R_IN,       /* [n]< file  */
    R_OUT,      /* [n]> file  */
    R_APPEND,   /* [n]>> file */
    R_DUP_IN,   /* [n]<& fd   */
    R_DUP_OUT,  /* [n]>& fd   */
    R_HEREDOC,  /* [n]<< delim: target holds the body */
    R_HERESTR   /* [n]<<< word */
} RedirKind;

typedef struct {
    int fd;          /* descriptor being redirected */
    RedirKind kind;
    char *target;    /* raw word, expanded at run time (a here-document's body) */
    int literal;     /* here-document with a quoted delimiter: body is not expanded */
} Redir;

typedef struct List List;
typedef struct Command Command;

typedef enum {
    C_SIMPLE,   /* words, assignments, redirections */
    C_SUBSHELL, /* ( list ) */
    C_GROUP     /* { list; } */
} CmdKind;

struct Command {
    CmdKind kind;
    int refs;        /* reference count; functions keep their bodies alive */
    Vec assigns;     /* raw "NAME=value" words that precede the command */
    Vec words;       /* raw words: argv before expansion */
    Redir *redirs;
    size_t nredirs;
    size_t credirs;
    List *body;      /* subshell / group contents */
};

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

struct List {
    ListItem *items;
    size_t n;
    size_t cap;
};

Command *command_new(void);
Command *command_new_kind(CmdKind kind);
Command *command_ref(Command *c);
void command_free(Command *c);
void command_add_redir(Command *c, int fd, RedirKind kind, char *target);
Pipeline *pipeline_new(void);
void pipeline_free(Pipeline *p);
void pipeline_add(Pipeline *p, Command *c);
void list_init(List *l);
void list_free(List *l);
void list_add(List *l, Pipeline *p, ListOp op);
List *list_new(void);
void list_delete(List *l); /* list_free + free the struct itself */

#endif
