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
    R_HERESTR,  /* [n]<<< word */
    R_CLOBBER   /* [n]>| file: like > but ignores set -C */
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
    C_GROUP,    /* { list; } */
    C_IF,       /* if / elif / else / fi */
    C_WHILE,    /* while / until */
    C_FOR,      /* for NAME [in words]; do list; done */
    C_CASE,     /* case WORD in pattern) list ;; ... esac */
    C_FUNCDEF   /* name() compound-command */
} CmdKind;

/* One `pattern | pattern) list ;;` arm of a case command. */
typedef struct {
    Vec patterns;  /* raw words */
    List *body;
} CaseClause;

struct Command {
    CmdKind kind;
    int refs;        /* reference count; functions keep their bodies alive */
    Vec assigns;     /* raw "NAME=value" words that precede the command */
    Vec words;       /* raw words: argv before expansion */
    Redir *redirs;
    size_t nredirs;
    size_t credirs;
    List *body;      /* subshell / group contents */
    List **lists;    /* C_IF: cond, then, [cond, then, ...] [else]; C_WHILE: cond, body; C_FOR: body */
    size_t nlists;
    char *name;      /* C_FOR loop variable; C_FUNCDEF function name */
    int flag;        /* C_WHILE: 1 for `until`; C_FOR: 1 when an `in` word list was given */
    CaseClause *clauses;
    size_t nclauses;
    Command *fn_body; /* C_FUNCDEF: the compound command to run when called */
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
/* Append a body list to a compound command (takes ownership). */
void command_add_list(Command *c, List *l);
/* Append a case arm (takes ownership of the patterns and the body). */
void command_add_clause(Command *c, Vec patterns, List *body);
Pipeline *pipeline_new(void);
void pipeline_free(Pipeline *p);
void pipeline_add(Pipeline *p, Command *c);
void list_init(List *l);
void list_free(List *l);
void list_add(List *l, Pipeline *p, ListOp op);
List *list_new(void);
void list_delete(List *l); /* list_free + free the struct itself */

#endif
