# Roadmap

## Day 1 — A working shell
- [x] Repository scaffold, Makefile, CI
- [x] Vector and string utilities, tracked allocator
- [x] Tokenizer with quoting, operators and comments
- [x] Parser producing an AST (pipelines, and-or lists, redirections)
- [x] Variable and tilde expansion
- [x] Executor with pipes, redirections and exit statuses
- [x] Builtins, aliases and history
- [x] Line editor, prompt, `-c` and script modes
- [x] Unit tests and end-to-end tests
- [x] `read`, `shift`, `wait`; pty-driven tests of the line editor; example scripts

## Day 2 — Job control
- [x] Background jobs, `jobs`, `fg`, `bg`, `wait`, `kill`, `disown`
- [x] Process groups, terminal control, signal handling (SIGINT, SIGTSTP, SIGCHLD, SIGWINCH)
- [x] Subshells `( ... )` and brace groups
- [x] Wrapped-line redraw, UTF-8 aware editing, word motion and yank, PS1/PS2 escapes

## Day 3 — Expansions
- [x] Globbing, brace expansion
- [x] Command substitution `$( )` and backticks, arithmetic `$(( ))`
- [x] Here-documents and here-strings
- [x] Parameter expansion operators `${v:-d}`, `${#v}`, `${v#p}`, `${v%p}`; IFS splitting rules; `"$@"`
- [x] Conformance corpus run against dash (`tests/conformance.sh`)

## Day 4 — Scripting
- [ ] `if` / `while` / `until` / `for` / `case`
- [ ] Functions, `local`, `return`, positional parameters, `shift`
- [ ] `test` / `[` builtin, tab completion

## Day 5 — Polish
- [ ] POSIX conformance sweep, error message review
- [ ] Fuzzing the tokenizer and parser
- [ ] Documentation and release
