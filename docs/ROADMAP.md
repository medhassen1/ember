# Roadmap

## Day 1 — A working shell
- [x] Repository scaffold, Makefile, CI
- [ ] Vector and string utilities, tracked allocator
- [ ] Tokenizer with quoting, operators and comments
- [ ] Parser producing an AST (pipelines, and-or lists, redirections)
- [ ] Variable and tilde expansion
- [ ] Executor with pipes, redirections and exit statuses
- [ ] Builtins, aliases and history
- [ ] Line editor, prompt, `-c` and script modes
- [ ] Unit tests and end-to-end tests

## Day 2 — Job control
- [ ] Background jobs, `jobs`, `fg`, `bg`, `wait`
- [ ] Process groups, terminal control, signal handling
- [ ] Subshells `( ... )` and brace groups

## Day 3 — Expansions
- [ ] Globbing, brace expansion
- [ ] Command substitution `$( )` and backticks
- [ ] Here-documents and here-strings
- [ ] Parameter expansion operators `${v:-d}`, `${#v}`

## Day 4 — Scripting
- [ ] `if` / `while` / `until` / `for` / `case`
- [ ] Functions, `local`, `return`, positional parameters, `shift`
- [ ] `test` / `[` builtin, tab completion

## Day 5 — Polish
- [ ] POSIX conformance sweep, error message review
- [ ] Fuzzing the tokenizer and parser
- [ ] Documentation and release
