# Ember

Ember is a POSIX-style Unix shell written in C11 with no dependencies beyond
libc. It runs interactively, as `-c 'command'`, and as a script interpreter,
and it is small enough to read: the tokenizer, parser, expander and executor
are each one file. About 8,300 lines of C, checked against dash on 179 scripts.

```console
$ ./ember -c 'echo hello | tr a-z A-Z && echo done'
HELLO
done
$ ember
ember:~$ for f in *.c; do printf '%-12s %5d\n' "$f" "$(wc -l < "$f")"; done
ember:~$ sleep 30 &            # job control, fg/bg, Ctrl-Z
ember:~$ cat <<EOF | sort -r   # here-documents, pipelines, $(( )) and more
```

## Language

- **Commands:** pipelines, `&&` `||` `;` `&`, `!`, subshells `( )`, groups `{ ; }`,
  `if`/`elif`/`else`, `while`, `until`, `for`, `case`, functions with `local`
  and `return`
- **Redirection:** `< > >> >| <& >&`, here-documents (`<<`, `<<-`, quoted
  delimiters) and here-strings (`<<<`), `exec` for permanent redirections
- **Expansion:** `{a,b}` `{1..9}`, `~` `~user`, `$v` `${v:-d}` `${v:=d}` `${v:?m}`
  `${v:+a}` `${#v}` `${v#p}` `${v%p}`, `$(cmd)` and backquotes, `$((1 + 2))`,
  IFS splitting, `"$@"`, globbing
- **Builtins:** `: . [ alias bg break cd command continue echo env eval exec
  exit export false fg getopts help history jobs kill local printf pwd read
  readonly return set shift source test trap true type ulimit umask unalias
  unset wait`
- **Options:** `set -e -u -x -f -a -C -n` and `-o` names; `$-`
- **Traps:** `trap 'cmds' EXIT INT TERM ...`

See [`docs/SCRIPTING.md`](docs/SCRIPTING.md), [`docs/EXPANSIONS.md`](docs/EXPANSIONS.md)
and the manual page [`docs/ember.1`](docs/ember.1).

## Interactive use

A termios line editor with history (arrows, Ctrl-R incremental search), Emacs
style editing keys (Ctrl-A/E/K/U/W/Y, Alt-B/F/D), UTF-8 aware motion, wrapped
lines that redraw correctly, Tab completion of commands, files and variables,
`PS1`/`PS2` escapes, and full job control with `Ctrl-Z`, `jobs`, `fg`, `bg`.
`~/.emberrc` is read at startup.

## Build and test

```bash
make                 # build ./ember (gcc or clang, warning-free with -Wall -Wextra -Wpedantic -Wshadow)
make test            # 232 unit tests, 286 end-to-end cases, 65 pseudo-terminal checks, 179 dash-conformance scripts
make fuzz            # random programs through the real binary (crash / hang / sanitizer detection)
make debug           # ASan + UBSan build
make test CFLAGS="-O1 -g -fsanitize=address,undefined"   # whole suite, instrumented
sudo install -m 755 ember /usr/local/bin/ && sudo install -m 644 docs/ember.1 /usr/local/share/man/man1/
```

Objects are rebuilt whenever the compiler flags change, so switching between
the optimised and instrumented builds needs no `make clean`.

## Quality

- Every suite runs in CI with gcc and clang, under AddressSanitizer and
  UBSan, and with `-Werror`.
- [`tests/conformance.sh`](tests/conformance.sh) diffs stdout and exit status
  against `sh` for every script in [`tests/corpus`](tests/corpus). The few
  intentional differences are documented in [`docs/CONFORMANCE.md`](docs/CONFORMANCE.md).
- Seeded fuzzers exercise the tokenizer, parser, arithmetic and expansion in
  process, and random programs through the binary itself. They have already
  found and fixed an unbounded brace expansion, an uninitialised field and a
  null `memcpy`.

## Limitations

- No `${v/pat/rep}`, arrays, `[[ ]]`, process substitution, `select`, or
  `set -o pipefail` behaviour (the option is accepted and ignored).
- Unix only (Linux tested).
- The tokenizer reads a whole script before running it, so an unterminated
  quote or here-document anywhere in a script stops it before the first line
  runs; ordinary syntax errors only stop execution at the offending statement.

See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) for how it fits together and
[`docs/ROADMAP.md`](docs/ROADMAP.md) for the build history.

## License

MIT, see [LICENSE](LICENSE).
