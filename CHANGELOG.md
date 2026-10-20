# Changelog

First release. Entries are grouped by build day.

## [0.1.0] - 2026-10-20

### Added
- Allocation wrappers with a live counter, growable strings and pointer vectors.
- Tokenizer for words, single/double quotes, backslashes, comments, `| || && ; & < > >> <& >&` and `N>` forms.
- Parser producing pipelines and and-or lists with redirections, leading assignments and `!` negation.
- Expansion of `$VAR`, `${VAR}`, `$?`, `$$`, `$#`, `$@`, `$0`, `$1..`, tilde, quote removal and IFS field splitting.
- Executor with fork/exec, pipes, redirections (saved and restored for builtins), `&&`/`||`/`;`/`&`, aliases, temporary prefix assignments and POSIX exit statuses (126, 127, 128+signal).
- Builtins: `cd`, `pwd`, `echo`, `export`, `unset`, `env`, `exit`, `true`, `false`, `:`, `type`, `alias`, `unalias`, `history`, `set`, `shift`, `read`, `wait`, `source`/`.`, `help`.
- Interactive line editor with history, prompt showing cwd and failing status, `~/.emberrc`.
- `-c`, script-file and piped-stdin modes.
- 77 unit tests, 149 end-to-end cases, pty-driven editor tests, four example scripts, CI with sanitizers.
- Job control: process groups, terminal hand-off, `jobs`, `fg`, `bg`, `wait`, `kill`, `disown`, `%n`/`%name` job specs, `$!`, stopped-job exit warning, signal names in job reports.
- Subshells `( ... )` and brace groups `{ ...; }`; parser rewritten around nested lists.
- Expansion rewritten around per-character quote tracking: globbing (`* ? [...]`), brace expansion, `$(..)` and backtick command substitution, `$((..))` arithmetic with C operators, `${v:-d}` `${v:=d}` `${v:?m}` `${v:+a}` `${#v}` `${v#p}` `${v%p}` families, POSIX IFS splitting, `"$@"`/`"$*"`, `~user`.
- Here-documents (`<<`, `<<-`, quoted delimiters, several per line) and here-strings (`<<<`).
- Assignment-only commands report the status of their last command substitution; a failed expansion aborts the command (`${v:?}` also exits a script).
- Conformance corpus of scripts diffed against dash, with documented deliberate differences.
- Editor: wrapped-line redraw, window resize handling, UTF-8 aware motion, word motion and kill/yank, PS1/PS2 prompt escapes.

### Added (day 4: scripting)
- `if`/`elif`/`else`, `while`, `until`, `for`, `case`; `break`/`continue` with levels.
- Functions (`name() {}` and `function name`), `local`, `return`, `eval`, `unset -f`.
- `test` and `[` following the POSIX argument-count rules, checked against dash.
- Shell options `set -e -u -x -f -a -C -n` and `set -o name`; `$-`; the `>|` operator.
- `trap` for signals and `EXIT`; `getopts`; `readonly`; `export NAME` of an unset variable no longer creates it.
- Scripts execute one statement at a time, so statements before a syntax error run.
- Tab completion of commands, files and variables; Ctrl-R incremental history search.

### Added (day 5: polish)
- `printf` (POSIX conversions, `%b`, format reuse), `command -v/-V` and `command name`, `exec`, `umask`, `ulimit`.
- Conformance corpus of 179 scripts compared with dash, with documented differences.
- Seeded fuzzers (unit-level and process-level) and a `make fuzz` target.
- Manual page `docs/ember.1`, scripting guide, conformance report; CI with gcc, clang, sanitizers, `-Werror` and fuzzing.

### Fixed
- Brace expansion no longer tries to build billions of words (`{1..1000}{1..1000}{1..1000}` is capped).
- New variables now initialise their `readonly` flag (found by the unit-test run order).
- `jobs` with an empty job table no longer calls `memcpy` with a null pointer (found by the process fuzzer).
- `${v#"a*"}`-style trims no longer let quotes around the whole expansion quote the pattern.

### Known limitations
- `pipefail` is accepted but ignored; no `${v/pat/rep}`, arrays, `[[ ]]` or process substitution.
- A lexical error (unterminated quote or here-document) stops a script before any of it runs.
