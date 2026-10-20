# Changelog

## [Unreleased]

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
