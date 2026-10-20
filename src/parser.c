#include "parser.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const Token *peek(const Parser *p) {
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
    return t == T_LESS || t == T_GREAT || t == T_DGREAT || t == T_LESSAND || t == T_GREATAND ||
           t == T_DLESS || t == T_DLESSDASH || t == T_TLESS || t == T_CLOBBER;
}

static RedirKind redirect_kind(TokenType t) {
    switch (t) {
    case T_LESS: return R_IN;
    case T_GREAT: return R_OUT;
    case T_DGREAT: return R_APPEND;
    case T_DLESS:
    case T_DLESSDASH: return R_HEREDOC;
    case T_TLESS: return R_HERESTR;
    case T_CLOBBER: return R_CLOBBER;
    case T_LESSAND: return R_DUP_IN;
    default: return R_DUP_OUT;
    }
}

static int default_fd(RedirKind k) {
    return (k == R_IN || k == R_DUP_IN || k == R_HEREDOC || k == R_HERESTR) ? 0 : 1;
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
    if (kind == R_HEREDOC) cmd->redirs[cmd->nredirs - 1].literal = (target->flags & TF_QUOTED_DELIM) != 0;
    return NULL;
}

static int word_is(const Token *t, const char *text) {
    return t->type == T_WORD && strcmp(t->text, text) == 0;
}

/* Token `k` positions ahead, stopping at the end of input. */
static const Token *peek_n(const Parser *p, size_t k) {
    const Token *t = &p->toks[p->pos];
    for (size_t i = 0; i < k && t->type != T_EOF; i++) t++;
    return t;
}

static int is_plain_name(const char *s) {
    if (!(isalpha((unsigned char)s[0]) || s[0] == '_')) return 0;
    for (size_t i = 1; s[i]; i++) {
        if (!(isalnum((unsigned char)s[i]) || s[i] == '_')) return 0;
    }
    return 1;
}

/* Words that close a compound list; only meaningful in command position. */
static int is_terminator_word(const Token *t) {
    static const char *const words[] = {"then", "elif", "else", "fi", "do", "done", "esac", "}"};
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        if (word_is(t, words[i])) return 1;
    }
    return 0;
}

static int at_list_end(const Token *t) {
    return t->type == T_EOF || t->type == T_RPAREN || t->type == T_DSEMI || is_terminator_word(t);
}

static char *parse_items(Parser *p, List *out, int nested);
static char *parse_command(Parser *p, Command **out);

/* Redirections that follow a compound command. */
static char *parse_trailing_redirs(Parser *p, Command *cmd) {
    for (;;) {
        const Token *t = peek(p);
        if (t->type != T_IONUMBER && !is_redirect(t->type)) return NULL;
        char *err = parse_redirect(p, cmd);
        if (err) return err;
    }
}

/* Body of a ( ) or { } command: a non-empty list followed by `close`. */
static char *parse_body(Parser *p, Command *cmd, const char *what) {
    cmd->body = list_new();
    char *err = parse_items(p, cmd->body, 1);
    if (err) return err;
    if (cmd->body->n == 0) return unexpected(peek(p));
    (void)what;
    return NULL;
}

static char *parse_subshell(Parser *p, Command **out) {
    advance(p); /* ( */
    Command *cmd = command_new_kind(C_SUBSHELL);
    char *err = parse_body(p, cmd, "subshell");
    if (!err && !accept(p, T_RPAREN)) err = unexpected(peek(p));
    if (!err) err = parse_trailing_redirs(p, cmd);
    if (err) {
        command_free(cmd);
        return err;
    }
    *out = cmd;
    return NULL;
}

static char *parse_group(Parser *p, Command **out) {
    advance(p); /* { */
    Command *cmd = command_new_kind(C_GROUP);
    char *err = parse_body(p, cmd, "group");
    if (!err) {
        if (word_is(peek(p), "}")) advance(p);
        else err = unexpected(peek(p));
    }
    if (!err) err = parse_trailing_redirs(p, cmd);
    if (err) {
        command_free(cmd);
        return err;
    }
    *out = cmd;
    return NULL;
}


/* ---- compound commands ----------------------------------------------------- */

static char *expect_word(Parser *p, const char *word) {
    if (word_is(peek(p), word)) {
        advance(p);
        return NULL;
    }
    return unexpected(peek(p));
}

/* A compound list that must contain at least one command. */
static char *parse_nonempty_list(Parser *p, List **out) {
    List *l = list_new();
    char *err = parse_items(p, l, 1);
    if (!err && l->n == 0) err = unexpected(peek(p));
    if (err) {
        list_delete(l);
        return err;
    }
    *out = l;
    return NULL;
}

/* Parses `list` and appends it to cmd->lists. */
static char *parse_list_into(Parser *p, Command *cmd) {
    List *l;
    char *err = parse_nonempty_list(p, &l);
    if (err) return err;
    command_add_list(cmd, l);
    return NULL;
}

static char *finish_compound(Parser *p, Command *cmd, Command **out, char *err) {
    if (!err) err = parse_trailing_redirs(p, cmd);
    if (err) {
        command_free(cmd);
        return err;
    }
    *out = cmd;
    return NULL;
}

static char *parse_if(Parser *p, Command **out) {
    advance(p); /* if */
    Command *cmd = command_new_kind(C_IF);
    char *err = parse_list_into(p, cmd);
    if (!err) err = expect_word(p, "then");
    if (!err) err = parse_list_into(p, cmd);
    while (!err && word_is(peek(p), "elif")) {
        advance(p);
        err = parse_list_into(p, cmd);
        if (!err) err = expect_word(p, "then");
        if (!err) err = parse_list_into(p, cmd);
    }
    if (!err && word_is(peek(p), "else")) {
        advance(p);
        err = parse_list_into(p, cmd);
    }
    if (!err) err = expect_word(p, "fi");
    return finish_compound(p, cmd, out, err);
}

static char *parse_while(Parser *p, Command **out) {
    int until = word_is(peek(p), "until");
    advance(p);
    Command *cmd = command_new_kind(C_WHILE);
    cmd->flag = until;
    char *err = parse_list_into(p, cmd);
    if (!err) err = expect_word(p, "do");
    if (!err) err = parse_list_into(p, cmd);
    if (!err) err = expect_word(p, "done");
    return finish_compound(p, cmd, out, err);
}

static char *parse_for(Parser *p, Command **out) {
    advance(p); /* for */
    const Token *name = peek(p);
    if (name->type != T_WORD || !is_plain_name(name->text)) return unexpected(name);
    advance(p);
    Command *cmd = command_new_kind(C_FOR);
    cmd->name = xstrdup(name->text);
    skip_newlines(p);
    char *err = NULL;
    if (word_is(peek(p), "in")) {
        advance(p);
        cmd->flag = 1;
        while (peek(p)->type == T_WORD) {
            vec_push(&cmd->words, xstrdup(peek(p)->text));
            advance(p);
        }
    }
    if (peek(p)->type == T_SEMI || peek(p)->type == T_NEWLINE) {
        while (peek(p)->type == T_SEMI || peek(p)->type == T_NEWLINE) advance(p);
    } else if (!word_is(peek(p), "do")) {
        err = unexpected(peek(p));
    }
    if (!err) err = expect_word(p, "do");
    if (!err) err = parse_list_into(p, cmd);
    if (!err) err = expect_word(p, "done");
    return finish_compound(p, cmd, out, err);
}

static char *parse_case(Parser *p, Command **out) {
    advance(p); /* case */
    const Token *subject = peek(p);
    if (subject->type != T_WORD) return unexpected(subject);
    advance(p);
    Command *cmd = command_new_kind(C_CASE);
    vec_push(&cmd->words, xstrdup(subject->text));
    skip_newlines(p);
    char *err = expect_word(p, "in");
    while (!err) {
        skip_newlines(p);
        if (word_is(peek(p), "esac")) {
            advance(p);
            break;
        }
        accept(p, T_LPAREN);
        Vec patterns;
        vec_init(&patterns);
        for (;;) {
            const Token *pt = peek(p);
            if (pt->type != T_WORD) {
                err = unexpected(pt);
                break;
            }
            vec_push(&patterns, xstrdup(pt->text));
            advance(p);
            if (!accept(p, T_PIPE)) break;
        }
        if (!err && !accept(p, T_RPAREN)) err = unexpected(peek(p));
        List *body = NULL;
        if (!err) {
            body = list_new();
            err = parse_items(p, body, 1);
        }
        if (err) {
            vec_free_all(&patterns);
            list_delete(body);
            break;
        }
        command_add_clause(cmd, patterns, body);
        if (!accept(p, T_DSEMI) && !word_is(peek(p), "esac")) err = unexpected(peek(p));
    }
    return finish_compound(p, cmd, out, err);
}

static char *parse_function(Parser *p, Command **out) {
    int keyword = word_is(peek(p), "function");
    if (keyword) advance(p);
    const Token *name = peek(p);
    if (name->type != T_WORD || !is_plain_name(name->text)) return unexpected(name);
    advance(p);
    if (accept(p, T_LPAREN)) {
        if (!accept(p, T_RPAREN)) return unexpected(peek(p));
    } else if (!keyword) {
        return unexpected(peek(p));
    }
    skip_newlines(p);
    Command *body = NULL;
    char *err = parse_command(p, &body);
    if (err) return err;
    if (body->kind == C_SIMPLE || body->kind == C_FUNCDEF) {
        command_free(body);
        return xstrdup("syntax error: a function body must be a compound command");
    }
    Command *cmd = command_new_kind(C_FUNCDEF);
    cmd->name = xstrdup(name->text);
    cmd->fn_body = body;
    *out = cmd;
    return NULL;
}

static int starts_function(const Parser *p) {
    const Token *t = peek(p);
    if (word_is(t, "function")) return 1;
    return t->type == T_WORD && is_plain_name(t->text) && peek_n(p, 1)->type == T_LPAREN &&
           peek_n(p, 2)->type == T_RPAREN;
}

static char *parse_simple(Parser *p, Command **out) {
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


static char *parse_command(Parser *p, Command **out) {
    const Token *t = peek(p);
    if (t->type == T_LPAREN) return parse_subshell(p, out);
    if (word_is(t, "{")) return parse_group(p, out);
    if (word_is(t, "if")) return parse_if(p, out);
    if (word_is(t, "while") || word_is(t, "until")) return parse_while(p, out);
    if (word_is(t, "for")) return parse_for(p, out);
    if (word_is(t, "case")) return parse_case(p, out);
    if (starts_function(p)) return parse_function(p, out);
    if (is_terminator_word(t)) return unexpected(t);
    return parse_simple(p, out);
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

/* Pipelines joined by ; & && || and newlines. At top level (`nested` == 0)
 * this stops after one logical line and rejects stray terminators; inside a
 * compound command it runs up to the closing token, which it leaves for the
 * caller. */
static char *parse_items(Parser *p, List *out, int nested) {
    skip_newlines(p);
    /* A leading ';' is a syntax error, unlike blank lines. */
    if (peek(p)->type == T_SEMI) return unexpected(peek(p));
    for (;;) {
        if (nested) skip_newlines(p);
        if (peek(p)->type == T_EOF || (nested && at_list_end(peek(p)))) break;
        Pipeline *pl;
        char *err = parse_pipeline(p, &pl);
        if (err) return err;
        ListOp op = OP_SEQ;
        int line_done = 0;
        const Token *t = peek(p);
        if (t->type == T_AND_IF || t->type == T_OR_IF) {
            op = t->type == T_AND_IF ? OP_AND : OP_OR;
            advance(p);
            skip_newlines(p);
            if (peek(p)->type == T_EOF || (nested && at_list_end(peek(p)))) {
                pipeline_free(pl);
                return peek(p)->type == T_EOF ? xstrdup("syntax error: unexpected end of input")
                                              : unexpected(peek(p));
            }
        } else if (t->type == T_SEMI || t->type == T_AMP) {
            op = t->type == T_AMP ? OP_BG : OP_SEQ;
            advance(p);
            if (peek(p)->type == T_NEWLINE) {
                skip_newlines(p);
                line_done = 1;
            }
        } else if (t->type == T_NEWLINE) {
            skip_newlines(p);
            line_done = 1;
        } else if (t->type == T_EOF || (nested && at_list_end(t))) {
            line_done = 1;
        } else {
            pipeline_free(pl);
            return unexpected(t);
        }
        list_add(out, pl, op);
        if (line_done && !nested) break;
        if (peek(p)->type == T_EOF && !nested) break;
    }
    return NULL;
}

void parser_init(Parser *p, const TokenList *tokens) {
    p->toks = tokens->items;
    p->pos = 0;
}

char *parser_next(Parser *p, List *out, int *eof) {
    skip_newlines(p);
    *eof = peek(p)->type == T_EOF;
    if (*eof) return NULL;
    return parse_items(p, out, 0);
}

char *parse_tokens(const TokenList *tokens, List *out) {
    Parser p;
    parser_init(&p, tokens);
    for (;;) {
        int eof;
        char *err = parser_next(&p, out, &eof);
        if (err) return err;
        if (eof) return NULL;
    }
}

char *parse_source(const char *src, List *out) {
    TokenList toks;
    tokens_init(&toks);
    char *err = tokenize(src, &toks);
    if (!err) err = parse_tokens(&toks, out);
    tokens_free(&toks);
    return err;
}
