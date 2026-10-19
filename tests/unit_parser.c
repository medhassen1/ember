#include "parser.h"
#include "test.h"
#include "util.h"

static char *g_err;

static int parse(const char *src, List *l) {
    list_init(l);
    xfree(g_err);
    g_err = parse_source(src, l);
    return g_err == NULL;
}

TEST(parser_simple_command) {
    List l;
    CHECK(parse("echo hello world", &l));
    CHECK_INT(l.n, 1);
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->words.len, 3);
    CHECK_STR(c->words.items[0], "echo");
    CHECK_STR(c->words.items[2], "world");
    list_free(&l);
}

TEST(parser_pipeline_has_all_stages) {
    List l;
    CHECK(parse("a | b | c", &l));
    CHECK_INT(l.n, 1);
    CHECK_INT(l.items[0].pipeline->n, 3);
    list_free(&l);
}

TEST(parser_and_or_chain_operators) {
    List l;
    CHECK(parse("a && b || c ; d", &l));
    CHECK_INT(l.n, 4);
    CHECK_INT(l.items[0].op, OP_AND);
    CHECK_INT(l.items[1].op, OP_OR);
    CHECK_INT(l.items[2].op, OP_SEQ);
    CHECK_INT(l.items[3].op, OP_SEQ);
    list_free(&l);
}

TEST(parser_newlines_separate_commands) {
    List l;
    CHECK(parse("a\n\nb\nc\n", &l));
    CHECK_INT(l.n, 3);
    list_free(&l);
}

TEST(parser_background_operator) {
    List l;
    CHECK(parse("sleep 1 & echo x", &l));
    CHECK_INT(l.n, 2);
    CHECK_INT(l.items[0].op, OP_BG);
    list_free(&l);
}

TEST(parser_redirections_with_default_and_explicit_fds) {
    List l;
    CHECK(parse("cmd <in >out 2>>err 3>&1", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->words.len, 1);
    CHECK_INT(c->nredirs, 4);
    CHECK_INT(c->redirs[0].fd, 0);
    CHECK_INT(c->redirs[0].kind, R_IN);
    CHECK_INT(c->redirs[1].fd, 1);
    CHECK_INT(c->redirs[1].kind, R_OUT);
    CHECK_INT(c->redirs[2].fd, 2);
    CHECK_INT(c->redirs[2].kind, R_APPEND);
    CHECK_INT(c->redirs[3].fd, 3);
    CHECK_INT(c->redirs[3].kind, R_DUP_OUT);
    CHECK_STR(c->redirs[3].target, "1");
    list_free(&l);
}

TEST(parser_redirection_may_precede_command) {
    List l;
    CHECK(parse(">out echo hi", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->words.len, 2);
    CHECK_INT(c->nredirs, 1);
    list_free(&l);
}

TEST(parser_leading_assignments_are_split_off) {
    List l;
    CHECK(parse("A=1 B=2 env C=3", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->assigns.len, 2);
    CHECK_STR(c->assigns.items[1], "B=2");
    CHECK_INT(c->words.len, 2);
    CHECK_STR(c->words.items[1], "C=3");
    list_free(&l);
}

TEST(parser_assignment_only_command) {
    List l;
    CHECK(parse("X=5", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->assigns.len, 1);
    CHECK_INT(c->words.len, 0);
    list_free(&l);
}

TEST(parser_quoted_equals_is_not_an_assignment) {
    CHECK(is_assignment_word("A=1"));
    CHECK(is_assignment_word("_x9="));
    CHECK(!is_assignment_word("1A=1"));
    CHECK(!is_assignment_word("=x"));
    CHECK(!is_assignment_word("a-b=1"));
    CHECK(!is_assignment_word("'A'=1"));
}

TEST(parser_negation) {
    List l;
    CHECK(parse("! false", &l));
    CHECK_INT(l.items[0].pipeline->negate, 1);
    CHECK_INT(l.items[0].pipeline->cmds[0]->words.len, 1);
    list_free(&l);
}

TEST(parser_empty_and_comment_only_input) {
    List l;
    CHECK(parse("", &l));
    CHECK_INT(l.n, 0);
    CHECK(parse("  # nothing\n\n", &l));
    CHECK_INT(l.n, 0);
}

TEST(parser_continuation_after_operators) {
    List l;
    CHECK(parse("a |\n b &&\n c", &l));
    CHECK_INT(l.n, 2);
    CHECK_INT(l.items[0].pipeline->n, 2);
    list_free(&l);
}

TEST(parser_rejects_bad_syntax) {
    List l;
    CHECK(!parse("| a", &l));
    CHECK(strstr(g_err, "`|'") != NULL);
    CHECK(!parse("a | | b", &l));
    CHECK(!parse("a &&", &l));
    CHECK(strstr(g_err, "end of input") != NULL);
    CHECK(!parse("; a", &l));
    CHECK(!parse("a >", &l));
    CHECK(strstr(g_err, "end of input") != NULL);
    CHECK(!parse("a >\nb", &l));
    CHECK(strstr(g_err, "newline") != NULL);
    CHECK(!parse("a > > b", &l));
    CHECK(!parse("echo 'x", &l));
    CHECK(strstr(g_err, "unterminated") != NULL);
}

TEST(parser_does_not_leak) {
    xfree(g_err);
    g_err = NULL;
    long before = xalloc_live();
    List l;
    CHECK(parse("A=1 a b >o 2>&1 | c && d || e ; f &", &l));
    list_free(&l);
    CHECK(!parse("a | | b", &l));
    xfree(g_err);
    g_err = NULL;
    CHECK_INT(xalloc_live(), before);
}

TEST(parser_subshell_holds_a_nested_list) {
    List l;
    CHECK(parse("(echo a; echo b) | cat", &l));
    CHECK_INT(l.n, 1);
    Pipeline *pl = l.items[0].pipeline;
    CHECK_INT(pl->n, 2);
    CHECK_INT(pl->cmds[0]->kind, C_SUBSHELL);
    CHECK_INT(pl->cmds[0]->body->n, 2);
    CHECK_INT(pl->cmds[1]->kind, C_SIMPLE);
    list_free(&l);
}

TEST(parser_group_with_redirection_and_newlines) {
    List l;
    CHECK(parse("{ echo a\n echo b\n} > out", &l));
    CHECK_INT(l.n, 1);
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->kind, C_GROUP);
    CHECK_INT(c->body->n, 2);
    CHECK_INT(c->nredirs, 1);
    list_free(&l);
}

TEST(parser_nested_compounds) {
    List l;
    CHECK(parse("( { (echo x) ; } )", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->kind, C_SUBSHELL);
    CHECK_INT(c->body->items[0].pipeline->cmds[0]->kind, C_GROUP);
    list_free(&l);
}

TEST(parser_rejects_malformed_compounds) {
    List l;
    CHECK(!parse("( )", &l));
    CHECK(!parse("{ }", &l));
    CHECK(!parse("(echo a", &l));
    CHECK(!parse("{ echo a", &l));
    CHECK(!parse("echo a )", &l));
    CHECK(!parse("}", &l));
    CHECK(!parse("{ echo a }", &l));
    list_free(&l);
}

TEST(parser_next_yields_one_line_at_a_time) {
    TokenList t;
    tokens_init(&t);
    xfree(tokenize("a; b\nc && d\n\n(e\nf)\n", &t));
    Parser p;
    parser_init(&p, &t);
    List l;
    int eof = 0;
    list_init(&l);
    CHECK(parser_next(&p, &l, &eof) == NULL);
    CHECK_INT(l.n, 2);
    list_free(&l);
    CHECK(parser_next(&p, &l, &eof) == NULL);
    CHECK_INT(l.n, 2);
    list_free(&l);
    CHECK(parser_next(&p, &l, &eof) == NULL);
    CHECK_INT(l.n, 1);
    CHECK_INT(l.items[0].pipeline->cmds[0]->kind, C_SUBSHELL);
    list_free(&l);
    CHECK(parser_next(&p, &l, &eof) == NULL);
    CHECK(eof);
    tokens_free(&t);
}

TEST(parser_heredoc_becomes_a_redirection_with_the_body) {
    List l;
    CHECK(parse("cat <<EOF\nhello\nEOF\n", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->nredirs, 1);
    CHECK_INT(c->redirs[0].kind, R_HEREDOC);
    CHECK_INT(c->redirs[0].fd, 0);
    CHECK_STR(c->redirs[0].target, "hello\n");
    CHECK_INT(c->redirs[0].literal, 0);
    list_free(&l);
}

TEST(parser_quoted_delimiter_marks_the_body_literal) {
    List l;
    CHECK(parse("cat <<'X'\n$y\nX\n", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->redirs[0].literal, 1);
    list_free(&l);
}

TEST(parser_here_string_and_explicit_fd) {
    List l;
    CHECK(parse("cat <<< word 3<<EOF\nbody\nEOF\n", &l));
    Command *c = l.items[0].pipeline->cmds[0];
    CHECK_INT(c->nredirs, 2);
    CHECK_INT(c->redirs[0].kind, R_HERESTR);
    CHECK_INT(c->redirs[0].fd, 0);
    CHECK_INT(c->redirs[1].kind, R_HEREDOC);
    CHECK_INT(c->redirs[1].fd, 3);
    list_free(&l);
}

TEST(parser_heredoc_followed_by_more_commands) {
    List l;
    CHECK(parse("cat <<EOF | wc -l\na\nb\nEOF\necho next\n", &l));
    CHECK_INT(l.n, 2);
    CHECK_INT(l.items[0].pipeline->n, 2);
    list_free(&l);
}

TEST(parser_heredoc_missing_delimiter_word_is_a_syntax_error) {
    List l;
    CHECK(!parse("cat <<\n", &l));
    CHECK(g_err != NULL);
    list_free(&l);
}
