# Architecture

```
 input line / script
        │
   tokenize()        token.c      raw words (quotes kept), operators, here-doc bodies
        │
   parser_next()     parser.c     one logical line → List → Pipeline → Command  (ast.h)
        │
   exec_list()       exec.c       &&  ||  ;  &   short-circuit walk, set -e, traps
        │
   run_pipeline_fg() exec.c       fork per stage, pipe() between them, jobs
        │
   run_command()     exec.c       simple | ( ) | { } | if | while | for | case | funcdef
        │
   run_simple()      exec.c       alias → expand → redirect → function | builtin | exec
        │
   expand_words()    expand.c     brace ~ $ $( ) $(( )) IFS-split glob quote-removal
```

Scripts are parsed and run one logical line at a time, so statements before a
syntax error execute and functions defined early exist for later lines.

## Why the tokenizer keeps quotes

Tokens carry the *raw* text of each word, including quote characters and
backslashes. Quote removal happens later in `expand.c`, in the same pass that
performs parameter expansion. That ordering is what makes `"$x"` and `$x`
differ (one field versus many) and lets `'$x'` stay literal. It also means
the parser never needs to understand quoting.

## Data model (`ast.h`)

| type       | meaning                                               |
| ---------- | ----------------------------------------------------- |
| `Command`  | a `CmdKind` (simple, subshell, group, if, while, for, case, function definition) with words, assignments, redirections and nested `List`s |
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
- **Background and jobs** (`cmd &`, Ctrl-Z) put each pipeline in its own
  process group; `jobs.c` tracks them, hands the terminal to the foreground
  group and reports state changes before each prompt.
- **Compound commands** run in the shell process (`run_compound`). Loop
  control is a pair of counters (`brk`, `cont`) that `exec_list` checks between
  commands and loops consume; `return` sets a flag that the function-call
  boundary clears. `set -e` is suppressed through a counter that conditions,
  `&&`/`||` left sides and `!` pipelines raise while they run.
- **Functions** live in a table of reference-counted `Command` bodies. A call
  swaps in new positional parameters and pushes a `Frame` that remembers
  variables made `local`; popping the frame restores them.
- **`exec`** is intercepted in `run_simple`: with no command its redirections
  are applied permanently, otherwise the process image is replaced.

## Memory

Everything goes through `xmalloc` and friends in `util.c`, which also count
live allocations. Unit tests assert the counter returns to its starting value
after tearing down a parser or shell, which catches leaks without external
tools; the debug build adds AddressSanitizer and UBSan on top.

## Line editor

`linebuf.c` is a plain data structure (text plus cursor with insert, delete,
kill and replace operations) and is unit-tested directly; `layout.c` computes
wrapped-line geometry as pure arithmetic; `complete.c` and
`history_search_back` are pure functions. `lineedit.c` ties them to termios raw
mode, escape-sequence decoding, Tab completion, Ctrl-R search and a full redraw
after every key. The pseudo-terminal tests in `tests/pty_*.py` drive it for
real.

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

## Other modules

| File | Role |
| --- | --- |
| `shell.c` | variables (with export/readonly/unset states), aliases, functions, call frames |
| `shopts.c` | `set` and the option table; `$-` |
| `trap.c` | `trap`, signal flag handling, EXIT traps |
| `flow.c` | `break` `continue` `return` `local` `eval` |
| `testcmd.c` | `test` / `[` with the POSIX argument-count rules |
| `getopts.c`, `printf.c`, `misc.c` | `getopts`, `printf`, `command -v`, `umask`, `ulimit` |
| `signals.c` | signal name table |

## Testing layers

1. **Unit tests** (`tests/unit_*.c`, a ~60-line harness in `tests/test.h`)
   including seeded fuzzers that also assert the allocation counter returns to
   its starting value.
2. **End-to-end** (`tests/e2e.sh`): small scripts with expected stdout and status.
3. **Pseudo-terminal** (`tests/pty_*.py`): the editor, completion and job control.
4. **Conformance** (`tests/conformance.sh`): 179 scripts diffed against dash.
5. **Process fuzz** (`tests/fuzz_shell.py`): random programs against the real
   binary, looking for signals, hangs and sanitizer output.

## Known gaps

No `${v/pat/rep}` substitution, arrays, `[[ ]]`, process substitution, or
`pipefail` behaviour. The tokenizer scans a whole script before parsing, so a
lexical error (unterminated quote or here-document) is reported before any of
the script runs.
