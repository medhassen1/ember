#include "token.h"

#include <ctype.h>
#include <string.h>

#include "util.h"

void tokens_init(TokenList *t) {
    t->items = NULL;
    t->len = t->cap = 0;
}

void tokens_free(TokenList *t) {
    for (size_t i = 0; i < t->len; i++) xfree(t->items[i].text);
    xfree(t->items);
    tokens_init(t);
}

void tokens_push(TokenList *t, TokenType type, char *text) {
    if (t->len == t->cap) {
        t->cap = t->cap ? t->cap * 2 : 16;
        t->items = xrealloc(t->items, t->cap * sizeof(Token));
    }
    t->items[t->len].type = type;
    t->items[t->len].text = text;
    t->len++;
}

const char *token_type_name(TokenType type) {
    switch (type) {
    case T_EOF: return "end of input";
    case T_WORD: return "word";
    case T_IONUMBER: return "number";
    case T_PIPE: return "|";
    case T_AND_IF: return "&&";
    case T_OR_IF: return "||";
    case T_SEMI: return ";";
    case T_AMP: return "&";
    case T_NEWLINE: return "newline";
    case T_LESS: return "<";
    case T_GREAT: return ">";
    case T_DGREAT: return ">>";
    case T_LESSAND: return "<&";
    case T_GREATAND: return ">&";
    }
    return "?";
}
