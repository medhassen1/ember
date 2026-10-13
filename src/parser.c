#include "parser.h"

#include <ctype.h>
#include <string.h>

typedef struct {
    const Token *toks;
    size_t pos;
} Parser;

static const Token *peek(Parser *p) {
    return &p->toks[p->pos];
}

static const Token *advance(Parser *p) {
    const Token *t = &p->toks[p->pos];
    if (t->type != T_EOF) p->pos++;
    return t;
}

static int accept(Parser *p, TokenType type) {
    if (peek(p)->type == type) {
        advance(p);
        return 1;
    }
    return 0;
}

static void skip_newlines(Parser *p) {
    while (peek(p)->type == T_NEWLINE) advance(p);
}

static char *unexpected(const Token *t) {
    Str msg;
    str_init(&msg);
    if (t->type == T_EOF) str_puts(&msg, "syntax error: unexpected end of input");
    else if (t->type == T_NEWLINE) str_puts(&msg, "syntax error near unexpected token `newline'");
    else if (t->type == T_WORD) str_printf(&msg, "syntax error near unexpected word `%s'", t->text);
    else str_printf(&msg, "syntax error near unexpected token `%s'", token_type_name(t->type));
    return str_take(&msg);
}

int is_assignment_word(const char *word) {
    if (!(isalpha((unsigned char)word[0]) || word[0] == '_')) return 0;
    size_t i = 1;
    while (isalnum((unsigned char)word[i]) || word[i] == '_') i++;
    return word[i] == '=';
}
