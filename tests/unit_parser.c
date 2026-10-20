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

/* ---- compound commands ------------------------------------------------------ */

static Command *only_command(List *l) {
    return l->items[0].pipeline->cmds[0];
}

TEST(parser_if_then_fi) {
    List l;
    CHECK(parse("if true; then echo yes; fi", &l));
    Command *c = only_command(&l);
    CHECK_INT(c->kind, C_IF);
    CHECK_INT(c->nlists, 2);
    list_free(&l);
}

TEST(parser_if_elif_else_chain) {
    List l;
    CHECK(parse("if a; then b; elif c; then d; elif e; then f; else g; fi", &l));
    Command *c = only_command(&l);
    CHECK_INT(c->kind, C_IF);
    CHECK_INT(c->nlists, 7); /* 3 cond/then pairs + else */
    list_free(&l);
}

TEST(parser_if_across_lines) {
    List l;
    CHECK(parse("if true\nthen\n  echo a\n  echo b\nelse\n  echo c\nfi\necho after\n", &l));
    CHECK_INT(l.n, 2);
    CHECK_INT(only_command(&l)->kind, C_IF);
    CHECK_INT(only_command(&l)->lists[1]->n, 2);
    list_free(&l);
}

TEST(parser_while_and_until) {
    List l;
    CHECK(parse("while a; do b; done", &l));
    CHECK_INT(only_command(&l)->kind, C_WHILE);
    CHECK_INT(only_command(&l)->flag, 0);
    list_free(&l);
    CHECK(parse("until a; do b; done", &l));
    CHECK_INT(only_command(&l)->flag, 1);
    list_free(&l);
}

TEST(parser_for_with_and_without_in) {
    List l;
    CHECK(parse("for x in a b c; do echo $x; done", &l));
    Command *c = only_command(&l);
    CHECK_INT(c->kind, C_FOR);
    CHECK_STR(c->name, "x");
    CHECK_INT(c->flag, 1);
    CHECK_INT(c->words.len, 3);
    list_free(&l);
    CHECK(parse("for x\ndo\n echo $x\ndone", &l));
    CHECK_INT(only_command(&l)->flag, 0);
    list_free(&l);
    CHECK(parse("for x in; do :; done", &l));
    CHECK_INT(only_command(&l)->words.len, 0);
    CHECK_INT(only_command(&l)->flag, 1);
    list_free(&l);
}

TEST(parser_case_arms_and_patterns) {
    List l;
    CHECK(parse("case $x in\n a|b) echo ab;;\n (c) echo c;;\n *) echo other\nesac", &l));
    Command *c = only_command(&l);
    CHECK_INT(c->kind, C_CASE);
    CHECK_INT(c->nclauses, 3);
    CHECK_INT(c->clauses[0].patterns.len, 2);
    CHECK_STR(c->clauses[1].patterns.items[0], "c");
    CHECK_STR(c->clauses[2].patterns.items[0], "*");
    list_free(&l);
}

TEST(parser_case_empty_arm_and_inline) {
    List l;
    CHECK(parse("case x in x) ;; y) echo y;; esac", &l));
    CHECK_INT(only_command(&l)->nclauses, 2);
    CHECK_INT(only_command(&l)->clauses[0].body->n, 0);
    list_free(&l);
    CHECK(parse("case x in esac", &l));
    CHECK_INT(only_command(&l)->nclauses, 0);
    list_free(&l);
}

TEST(parser_function_definitions) {
    List l;
    CHECK(parse("f() { echo hi; }", &l));
    Command *c = only_command(&l);
    CHECK_INT(c->kind, C_FUNCDEF);
    CHECK_STR(c->name, "f");
    CHECK_INT(c->fn_body->kind, C_GROUP);
    list_free(&l);
    CHECK(parse("function g { echo hi; }", &l));
    CHECK_STR(only_command(&l)->name, "g");
    list_free(&l);
    CHECK(parse("h()\n{\n echo hi\n}\n", &l));
    CHECK_INT(only_command(&l)->kind, C_FUNCDEF);
    list_free(&l);
    CHECK(parse("k() ( echo sub )", &l));
    CHECK_INT(only_command(&l)->fn_body->kind, C_SUBSHELL);
    list_free(&l);
    CHECK(parse("m() if true; then :; fi", &l));
    CHECK_INT(only_command(&l)->fn_body->kind, C_IF);
    list_free(&l);
}

TEST(parser_compound_commands_take_redirections_and_pipes) {
    List l;
    CHECK(parse("while read x; do echo $x; done < in.txt | sort > out.txt", &l));
    CHECK_INT(l.items[0].pipeline->n, 2);
    CHECK_INT(l.items[0].pipeline->cmds[0]->kind, C_WHILE);
    CHECK_INT(l.items[0].pipeline->cmds[0]->nredirs, 1);
    CHECK_INT(l.items[0].pipeline->cmds[1]->nredirs, 1);
    list_free(&l);
}

TEST(parser_compound_commands_nest) {
    List l;
    CHECK(parse("for i in 1 2; do if [ $i = 1 ]; then echo one; else while false; do :; done; fi; done", &l));
    CHECK_INT(only_command(&l)->kind, C_FOR);
    list_free(&l);
}

TEST(parser_reserved_words_are_ordinary_arguments) {
    List l;
    CHECK(parse("echo if then fi done esac in do", &l));
    CHECK_INT(only_command(&l)->kind, C_SIMPLE);
    CHECK_INT(only_command(&l)->words.len, 8);
    list_free(&l);
    CHECK(parse("echo 'if' \"fi\"", &l));
    list_free(&l);
}

TEST(parser_quoted_reserved_word_is_not_a_keyword) {
    List l;
    CHECK(parse("'if' true", &l));
    CHECK_INT(only_command(&l)->kind, C_SIMPLE);
    list_free(&l);
}

TEST(parser_compound_syntax_errors) {
    List l;
    CHECK(!parse("if true; then echo a", &l));
    list_free(&l);
    CHECK(!parse("if; then a; fi", &l));
    list_free(&l);
    CHECK(!parse("if true; fi", &l));
    list_free(&l);
    CHECK(!parse("while true; do", &l));
    list_free(&l);
    CHECK(!parse("for 1x in a; do :; done", &l));
    list_free(&l);
    CHECK(!parse("for x in a b", &l));
    list_free(&l);
    CHECK(!parse("case x in a) echo", &l));
    list_free(&l);
    CHECK(!parse("case x a) ;; esac", &l));
    list_free(&l);
    CHECK(!parse("fi", &l));
    list_free(&l);
    CHECK(!parse("done", &l));
    list_free(&l);
    CHECK(!parse("f() echo hi", &l));
    list_free(&l);
    CHECK(!parse("then", &l));
    list_free(&l);
}
