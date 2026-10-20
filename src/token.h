#ifndef EMBER_TOKEN_H
#define EMBER_TOKEN_H

#include <stddef.h>

typedef enum {
    T_EOF,
    T_WORD,     /* raw text, quotes and backslashes intact */
    T_IONUMBER, /* digits immediately before a redirection operator */
    T_PIPE,     /* |  */
    T_AND_IF,   /* && */
    T_OR_IF,    /* || */
    T_SEMI,     /* ;  */
    T_AMP,      /* &  */
    T_NEWLINE,
    T_LESS,     /* <  */
    T_GREAT,    /* >  */
    T_DGREAT,   /* >> */
    T_LESSAND,  /* <& */
    T_GREATAND, /* >& */
    T_LPAREN,   /* (  */
    T_RPAREN,   /* )  */
    T_DSEMI,    /* ;; */
    T_DLESS,    /* << */
    T_DLESSDASH,/* <<- */
    T_TLESS,    /* <<< */
    T_CLOBBER   /* >| */
} TokenType;

/* Token flags. */
#define TF_QUOTED_DELIM 1 /* here-document whose delimiter was quoted: body is literal */

typedef struct {
    TokenType type;
    char *text; /* NULL for operators and T_EOF; for a here-document, the body */
    int flags;
} Token;

typedef struct {
    Token *items;
    size_t len;
    size_t cap;
} TokenList;

void tokens_init(TokenList *t);
void tokens_free(TokenList *t);
void tokens_push(TokenList *t, TokenType type, char *text);

/* Printable name such as "WORD" or "&&"; used in diagnostics and tests. */
const char *token_type_name(TokenType type);

/* Split `src` into tokens, ending with T_EOF.
 * Returns NULL on success, otherwise a malloc'd error message (xfree it). */
char *tokenize(const char *src, TokenList *out);

#endif
