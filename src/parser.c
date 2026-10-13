#include "parser.h"

#include <ctype.h>
#include <stdlib.h>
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
    char *result = str_take(&msg);
    str_free(&msg);
    return result;
}

int is_assignment_word(const char *word) {
    if (!(isalpha((unsigned char)word[0]) || word[0] == '_')) return 0;
    size_t i = 1;
    while (isalnum((unsigned char)word[i]) || word[i] == '_') i++;
    return word[i] == '=';
}

static int is_redirect(TokenType t) {
    return t == T_LESS || t == T_GREAT || t == T_DGREAT || t == T_LESSAND || t == T_GREATAND;
}

static RedirKind redirect_kind(TokenType t) {
    switch (t) {
    case T_LESS: return R_IN;
    case T_GREAT: return R_OUT;
    case T_DGREAT: return R_APPEND;
    case T_LESSAND: return R_DUP_IN;
    default: return R_DUP_OUT;
    }
}

static int default_fd(RedirKind k) {
    return (k == R_IN || k == R_DUP_IN) ? 0 : 1;
}

/* Parses "[n] op word" at the cursor. */
static char *parse_redirect(Parser *p, Command *cmd) {
    int fd = -1;
    if (peek(p)->type == T_IONUMBER) fd = atoi(advance(p)->text);
    TokenType op = peek(p)->type;
    if (!is_redirect(op)) return unexpected(peek(p));
    advance(p);
    const Token *target = peek(p);
    if (target->type != T_WORD) return unexpected(target);
    advance(p);
    RedirKind kind = redirect_kind(op);
    command_add_redir(cmd, fd >= 0 ? fd : default_fd(kind), kind, xstrdup(target->text));
    return NULL;
}

static char *parse_command(Parser *p, Command **out) {
    Command *cmd = command_new();
    int saw_word = 0;
    for (;;) {
        const Token *t = peek(p);
        if (t->type == T_WORD) {
            advance(p);
            if (!saw_word && is_assignment_word(t->text)) vec_push(&cmd->assigns, xstrdup(t->text));
            else {
                saw_word = 1;
                vec_push(&cmd->words, xstrdup(t->text));
            }
        } else if (t->type == T_IONUMBER || is_redirect(t->type)) {
            char *err = parse_redirect(p, cmd);
            if (err) {
                command_free(cmd);
                return err;
            }
        } else {
            break;
        }
    }
    if (cmd->words.len == 0 && cmd->assigns.len == 0 && cmd->nredirs == 0) {
        command_free(cmd);
        return unexpected(peek(p));
    }
    *out = cmd;
    return NULL;
}

static char *parse_pipeline(Parser *p, Pipeline **out) {
    Pipeline *pl = pipeline_new();
    if (peek(p)->type == T_WORD && strcmp(peek(p)->text, "!") == 0) {
        advance(p);
        pl->negate = 1;
    }
    for (;;) {
        Command *cmd = NULL;
        char *err = parse_command(p, &cmd);
        if (err) {
            pipeline_free(pl);
            return err;
        }
        pipeline_add(pl, cmd);
        if (!accept(p, T_PIPE)) break;
        skip_newlines(p);
    }
    *out = pl;
    return NULL;
}

char *parse_tokens(const TokenList *tokens, List *out) {
    Parser p = {tokens->items, 0};
    skip_newlines(&p);
    /* A leading ';' is a syntax error, unlike blank lines. */
    if (peek(&p)->type == T_SEMI) return unexpected(peek(&p));
    while (peek(&p)->type != T_EOF) {
        Pipeline *pl;
        char *err = parse_pipeline(&p, &pl);
        if (err) return err;
        ListOp op = OP_SEQ;
        const Token *t = peek(&p);
        if (t->type == T_AND_IF || t->type == T_OR_IF) {
            op = t->type == T_AND_IF ? OP_AND : OP_OR;
            advance(&p);
            skip_newlines(&p);
            if (peek(&p)->type == T_EOF) {
                pipeline_free(pl);
                return xstrdup("syntax error: unexpected end of input");
            }
        } else if (t->type == T_SEMI || t->type == T_AMP) {
            op = t->type == T_AMP ? OP_BG : OP_SEQ;
            advance(&p);
            skip_newlines(&p);
        } else if (t->type == T_NEWLINE) {
            skip_newlines(&p);
        } else if (t->type != T_EOF) {
            pipeline_free(pl);
            return unexpected(t);
        }
        list_add(out, pl, op);
    }
    return NULL;
}

char *parse_source(const char *src, List *out) {
    TokenList toks;
    tokens_init(&toks);
    char *err = tokenize(src, &toks);
    if (!err) err = parse_tokens(&toks, out);
    tokens_free(&toks);
    return err;
}
