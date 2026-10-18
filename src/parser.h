#ifndef EMBER_PARSER_H
#define EMBER_PARSER_H

#include "ast.h"
#include "token.h"

/* True if `word` has the shape NAME=value with NAME a valid identifier. */
int is_assignment_word(const char *word);

/* Cursor over a token stream; lets callers parse and run one line at a time. */
typedef struct {
    const Token *toks;
    size_t pos;
} Parser;

void parser_init(Parser *p, const TokenList *tokens);
/* Parse the next logical line into `out`. Sets *eof once the stream is
 * exhausted (and `out` stays empty). Returns NULL or a malloc'd error. */
char *parser_next(Parser *p, List *out, int *eof);

/* Parse a full token stream into a list of pipelines joined by ; & && ||.
 * Returns NULL on success or a malloc'd syntax-error message. */
char *parse_tokens(const TokenList *tokens, List *out);

/* Convenience: tokenize then parse a source string. */
char *parse_source(const char *src, List *out);

#endif
