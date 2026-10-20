# Scripting guide

Ember runs POSIX-style scripts. This page covers the pieces added for scripting
and how to write portable scripts.

## Running scripts

```bash
ember script.sh arg1 arg2      # $0 = script.sh, $1 = arg1, ...
ember -c 'echo $0 $1' name a   # $0 = name, $1 = a
echo 'echo hi' | ember         # script from standard input
```

A script is parsed and executed **one statement at a time**: everything before
a syntax error runs, the error is reported and the shell exits with status 2,
and a function defined on line 3 is callable on line 4.

## Control flow

```sh
if cmd; then ...; elif cmd; then ...; else ...; fi
while cmd; do ...; done          # until cmd; do ...; done
for x in a b c; do ...; done     # no "in": iterate "$@"
case $x in a|b) ...;; [0-9]*) ...;; *) ...;; esac
break [n]  continue [n]
```

`break` and `continue` take an optional level count. A loop's status is that of
the last command run in its body (0 if it never ran).

## Functions

```sh
greet() { local name=${1:-world}; echo "hello $name"; return 0; }
```

- Positional parameters (`$1`, `$#`, `"$@"`) are the function's own and are
  restored on return.
- `local` limits a variable to the function (and anything it calls); the old
  value, or its absence, comes back afterwards.
- `return [n]` leaves the function; it is an error outside a function or
  sourced file.
- Functions shadow builtins except the POSIX special builtins; `command name`
  bypasses a function, and `unset -f name` removes it.
- Recursion depth is limited to 500 calls.

## Shell options

| Option | Effect |
| --- | --- |
| `set -e` | Exit when a command fails, except in conditions, `&&`/`||` left sides and `!` pipelines. |
| `set -u` | Expanding an unset variable is an error (`"$@"` and `$*` are exempt). |
| `set -x` | Trace each simple command to stderr, prefixed with `$PS4` (default `+ `). |
| `set -f` | Disable pathname expansion. |
| `set -a` | Export every variable assigned from now on. |
| `set -C` | `>` refuses to overwrite an existing regular file; `>|` overrides. |
| `set -n` | Parse commands but do not run them (non-interactive only). |
| `set -o name` / `set +o name` | Long names: `allexport noclobber errexit noglob noexec nounset xtrace pipefail`. |

`$-` lists the single-letter options currently on.

## Traps

`trap 'commands' SIGNAL...` runs `commands` when the signal arrives, between
commands. `EXIT` (or `0`) runs when the shell exits and may change the exit
status with `exit n`. `trap '' SIG` ignores a signal, `trap - SIG` restores the
default, and `trap` alone lists traps. Traps are reset in subshells.

## Parsing options with getopts

```sh
while getopts ':vn:' opt; do
  case $opt in v) verbose=1;; n) count=$OPTARG;; :) echo "-$OPTARG needs a value";; \?) echo "bad -$OPTARG";; esac
done
shift $((OPTIND - 1))
```

A leading `:` in the option string selects silent mode. Set `OPTIND=1` to
restart parsing.

## Other builtins

`printf` (all POSIX conversions plus `%b`, with format reuse), `test` / `[`
(including `-a`, `-o`, parentheses and the POSIX argument-count rules),
`command [-v|-V]`, `exec` (replace the shell, or make redirections permanent
with no command), `eval`, `umask [-S]`, `ulimit [-HSa] [-cdflnstuv]`,
`readonly`, `type`, `read [-r]`.

## Portability notes

Ember is checked against dash on a corpus of scripts
(`tests/conformance.sh`). The deliberate differences, each documented next to
its test in `tests/corpus/*.why`, are bash-compatible conveniences; a script
that sticks to POSIX behaves the same under both.
