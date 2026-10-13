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

## Features (day 1)

- Quoting: single quotes, double quotes, backslash escapes, `#` comments
- Operators: `|` `&&` `||` `;` newlines, redirections `> >> < 2> 2>>`, `2>&1`
- Expansion: `$VAR`, `${VAR}`, `$?`, `$$`, `$#`, `~` and `~/path`
- Builtins: `cd` (with `cd -` and `OLDPWD`), `pwd`, `echo`, `export`, `unset`,
  `env`, `exit`, `true`, `false`, `type`, `alias`, `unalias`, `history`,
  `source` / `.`, `set`, `shift`, `read`, `wait`, `help`
- Modes: interactive, `-c 'command'`, and script files
- A small termios line editor with history (arrows, Home/End, Ctrl-A/E/K/U)

## Build and test

```bash
make            # build ./ember
make test       # 77 unit tests, 149 end-to-end cases, pty editor tests
make debug      # build ./ember with ASan and UBSan
make test CFLAGS="-O0 -g -fsanitize=address,undefined"   # whole suite, instrumented
```

Objects are rebuilt whenever the compiler flags change, so switching between
the optimised and instrumented builds needs no `make clean`.

## Limitations

Subshells, globbing, command substitution, here-documents, `${v:-d}`,
`if`/`while`/functions and real job control are not here yet; see the roadmap.
A line that uses them is rejected with a syntax error rather than misread.

See `docs/ARCHITECTURE.md` for how it fits together and `docs/ROADMAP.md`
for what is next.
