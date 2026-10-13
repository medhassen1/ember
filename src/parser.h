#ifndef EMBER_PARSER_H
#define EMBER_PARSER_H

#include "ast.h"
#include "token.h"

/* True if `word` has the shape NAME=value with NAME a valid identifier. */
int is_assignment_word(const char *word);

/* Parse a full token stream into a list of pipelines joined by ; & && ||.
 * Returns NULL on success or a malloc'd syntax-error message. */
char *parse_tokens(const TokenList *tokens, List *out);

/* Convenience: tokenize then parse a source string. */
char *parse_source(const char *src, List *out);

#endif
