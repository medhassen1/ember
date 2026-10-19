# Ember

Ember is a small POSIX-style Unix shell written in C11 with no dependencies
beyond libc. It is meant to be read: the tokenizer, parser, expander and
executor are each one short file.

```console
$ ./ember -c 'echo hello | tr a-z A-Z && echo done'
HELLO
done
$ ember
ember:~$ cat /etc/hostname > /tmp/h; wc -c < /tmp/h
ember:~$ false || echo "status was $?"
```

## Features

- Quoting: single quotes, double quotes, backslash escapes, `#` comments
- Operators: `|` `&&` `||` `;` newlines, redirections `> >> < 2> 2>>`, `2>&1`
- Expansion: `$VAR`, `${v:-d}` `${v:=d}` `${v:?m}` `${v:+a}` `${#v}` `${v#p}` `${v%p}`,
  `$(cmd)` and backticks, `$((arith))`, `{a,b}` and `{1..5}`, `~` and `~user`,
  `*` `?` `[...]` globbing, IFS field splitting, `"$@"`
- Here-documents (`<<`, `<<-`, quoted delimiters) and here-strings (`<<<`)
- Job control (`&`, `jobs`, `fg`, `bg`, `wait`, `kill`), subshells `( )`, groups `{ ; }`
- Builtins: `cd` (with `cd -` and `OLDPWD`), `pwd`, `echo`, `export`, `unset`,
  `env`, `exit`, `true`, `false`, `type`, `alias`, `unalias`, `history`,
  `source` / `.`, `set`, `shift`, `read`, `wait`, `help`
- Modes: interactive, `-c 'command'`, and script files
- A small termios line editor with history (arrows, Home/End, Ctrl-A/E/K/U)

## Build and test

```bash
make            # build ./ember
make test       # unit tests, end-to-end cases, pty tests, and the dash conformance corpus
make debug      # build ./ember with ASan and UBSan
make test CFLAGS="-O0 -g -fsanitize=address,undefined"   # whole suite, instrumented
```

Objects are rebuilt whenever the compiler flags change, so switching between
the optimised and instrumented builds needs no `make clean`.

## Limitations

`if`/`while`/`for`/`case`, functions, `test` and `trap` are not here yet; see
the roadmap. A line that uses them is rejected with a syntax error rather
than misread.

See `docs/ARCHITECTURE.md` for how it fits together, `docs/EXPANSIONS.md` for
the expansion rules and `docs/ROADMAP.md` for what is next.
