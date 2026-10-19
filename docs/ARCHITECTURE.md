# Architecture

```
 input line / script
        │
   tokenize()        token.c      raw words (quotes kept), operators
        │
   parse_tokens()    parser.c     List → Pipeline → Command  (ast.h)
        │
   exec_list()       exec.c       &&  ||  ;  &   short-circuit walk
        │
   run_pipeline_fg() exec.c       fork per stage, pipe() between them
        │
   run_command()     exec.c       alias → expand → redirect → builtin | exec
        │
   expand_words()    expand.c     $VAR ~ quotes IFS-splitting
```

## Why the tokenizer keeps quotes

Tokens carry the *raw* text of each word, including quote characters and
backslashes. Quote removal happens later in `expand.c`, in the same pass that
performs parameter expansion. That ordering is what makes `"$x"` and `$x`
differ (one field versus many) and lets `'$x'` stay literal. It also means
the parser never needs to understand quoting.

## Data model (`ast.h`)

| type       | meaning                                               |
| ---------- | ----------------------------------------------------- |
| `Command`  | leading `NAME=value` words, argv words, redirections  |
| `Pipeline` | one or more commands joined by `|`, optional `!`      |
| `List`     | pipelines each tagged with the operator that follows  |

A list is flat: `a && b || c ; d` is four items whose `op` fields are
`AND, OR, SEQ, SEQ`. `exec_list` applies the usual left-associative rule: an
item is skipped when the *previous* operator is `&&` and the running status is
non-zero, or the previous operator is `||` and the status is zero. Skipped
items leave the status untouched.

## Execution

- **External commands** are forked and `execve`'d with an environment built
  from the exported variables. Failure to find the program yields 127;
  failure to execute it (directory, no permission) yields 126; death by
  signal yields 128 + signal.
- **Builtins** run in the shell process so `cd`, `export` and friends affect
  it. Their redirections are applied with `dup2` after saving the original
  descriptors (`RedirState`) and are undone afterwards.
- **Pipelines** fork one child per stage, including builtins, so a builtin on
  the left of a pipe cannot change the parent shell (matching bash).
  The status is that of the last stage.
- **Prefix assignments** (`FOO=1 cmd`) are exported only to that command.
  For builtins they are applied and restored around the call.
- **Background** (`cmd &`) forks a child that runs the pipeline with stdin
  from `/dev/null`; finished children are reaped before each prompt.
  Real job control comes on day 2.

## Memory

Everything goes through `xmalloc` and friends in `util.c`, which also count
live allocations. Unit tests assert the counter returns to its starting value
after tearing down a parser or shell, which catches leaks without external
tools; the debug build adds AddressSanitizer and UBSan on top.

## Line editor

`linebuf.c` is a plain data structure (text plus cursor with insert, delete
and kill operations) and is unit-tested directly. `lineedit.c` wraps it with
termios raw mode, escape-sequence decoding and history browsing, and redraws
the whole line after every key. Limitations: bytes, not Unicode characters;
lines longer than the terminal width are not redrawn correctly.

## Expansion

`expand.c` builds each field as text plus a per-character quote mask (see
`docs/EXPANSIONS.md`). `scan.c` finds the end of nested `$(...)`, `${...}` and
backtick constructs for the tokenizer, the expander and the brace expander.
`brace.c` runs first and works on raw words; `arith.c` is a self-contained
recursive-descent evaluator. Command substitution forks a subshell through
`command_substitute` in `exec.c`. Expansions that must abort a command set
`sh->expand_error`, which the executor turns into a status.

## Here-documents

The tokenizer reads here-document bodies itself: after a newline it consumes
lines until each pending delimiter, then stores the body as the text of the
delimiter's word token. The parser turns that into a redirection whose target
is the body; the executor expands it (unless the delimiter was quoted) and
supplies it on a pipe or an unlinked temporary file.

## Known gaps (see the roadmap)

No `if`/`while`/`for`/`case`, no functions, no `test`, no `trap`. A script is
parsed as a whole before it runs, so a syntax error anywhere prevents any of it
from executing.
