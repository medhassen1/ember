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
- [x] `if` / `elif` / `else`, `while` / `until`, `for`, `case`, `break` / `continue` with levels
- [x] Functions with `local`, `return`, positional parameters, `shift`, `eval`, `unset -f`
- [x] `test` / `[` with the POSIX argument-count rules
- [x] `set -e -u -x -f -a -C -n` and `-o` names, `$-`, `>|`
- [x] `trap` (signals and EXIT), `getopts`, `readonly`, exported-but-unset variables
- [x] Statement-by-statement script execution
- [x] Tab completion (commands, files, variables), Ctrl-R incremental history search, `~/.emberrc`

## Day 5 — Polish and release
- [x] `printf`, `command -v/-V`, `exec` (replace and permanent redirection), `umask`, `ulimit`
- [x] Conformance corpus: 179 scripts diffed against dash; 10 documented deliberate differences
- [x] Seeded in-process fuzzers (tokenizer, parser, arithmetic, brace and parameter expansion) and a process-level fuzzer; fixed what they found
- [x] Manual page, scripting guide, expansion rules, architecture notes, README
- [x] CI: gcc and clang, ASan/UBSan, `-Werror`, fuzz
- [x] Error messages use one `ember: context: message` style. They are not byte-for-byte
      those of dash or bash, so the conformance runner compares stdout and status only
- [ ] Not done: `set -o pipefail` semantics, `${v/pat/rep}`, arrays, `[[ ]]`, process substitution

Released as 0.1.0.
