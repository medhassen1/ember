# Expansions

The order in which Ember expands a simple command's words, and the rules each
step follows. It matches POSIX `sh` (checked against dash by the conformance
corpus) with a few bash-compatible extensions, listed at the end.

## Order

1. **Alias expansion** of the first word.
2. **Brace expansion** (`{a,b}`, `{1..5}`), on the raw word.
3. **Tilde expansion** (`~`, `~/x`, `~user`) at the start of a word.
4. **Parameter expansion** (`$x`, `${x:-d}`), **command substitution**
   (`$(cmd)`, `` `cmd` ``) and **arithmetic expansion** (`$((1+2))`),
   left to right.
5. **Field splitting** of the unquoted results of step 4, using `$IFS`.
6. **Pathname expansion** (`*`, `?`, `[...]`) of fields containing unquoted
   pattern characters.
7. **Quote removal**.

Assignments (`name=value`), redirection targets, here-strings and here-document
bodies skip steps 2, 5 and 6: they never brace-expand, split or glob.

## How quoting is tracked

The expander builds each field as text plus a parallel mask with one byte per
character: `q` for characters that came from quotes, backslashes or expansions
inside double quotes, `u` for unquoted ones. Splitting only looks at unquoted
expansion results; globbing only treats unquoted `* ? [` as pattern
characters. When a field is turned into a glob pattern, quoted pattern
characters get a backslash so they match themselves. This is why
`"*.txt"`, `\*` and `'*'` are literal while `$pat` (with `pat='*.txt'`) globs.

`"$@"` is the one expansion that yields several fields inside double quotes:
each positional parameter becomes its own field, and with no parameters the
word disappears entirely. `"$*"` joins the parameters with the first character
of `$IFS` (a space if `IFS` is unset, nothing if it is empty).

## Parameter expansion

| Form | Result |
| --- | --- |
| `${v:-w}` / `${v-w}` | `w` if `v` is unset or null (`:`) / unset (no colon) |
| `${v:=w}` / `${v=w}` | as above, and assign `w` to `v` first |
| `${v:?m}` / `${v?m}` | print `m` to stderr and fail; a non-interactive shell exits with status 2 |
| `${v:+w}` / `${v+w}` | `w` if `v` is set and non-null (`:`) / set (no colon), else empty |
| `${#v}` | length in characters (UTF-8 aware); `${#@}`, `${#*}` give the parameter count |
| `${v#p}` `${v##p}` | remove the shortest / longest prefix matching pattern `p` |
| `${v%p}` `${v%%p}` | remove the shortest / longest suffix matching `p` |

The word after an operator is itself expanded (`${a:-${b:-$(date)}}`). In a
trim pattern, quoting inside the pattern makes characters literal, but
double quotes around the whole `${...}` do not.

Positional parameters beyond `$9` need braces: `${10}`; `$10` is `$1` followed
by `0`.

## Command substitution

`$(...)` and backticks run the text in a forked subshell, capture its standard
output, strip trailing newlines, and splice the result in. Inside double
quotes the result is one field; unquoted, it is split and globbed. The
substitution cannot change the parent's variables. In an assignment-only
command (`x=$(false)`) the command's status is the substitution's status.

## Arithmetic

`$(( expr ))` evaluates with 64-bit signed integers and wrapping overflow.
Operators, loosest to tightest: `,` assignments (`= += -= *= /= %= <<= >>= &=
^= |=`), `?:`, `||`, `&&`, `|`, `^`, `&`, `== !=`, `< <= > >=`, `<< >>`,
`+ -`, `* / %`, unary `+ - ! ~`. Constants may be decimal, octal (`010`) or
hex (`0x10`). A bare name reads that variable; `&&`, `||` and `?:` evaluate
only the branch they need, so `1 || 1/0` is 1. Division by zero and syntax
errors abort the command with status 1 and a message.

## Here-documents and here-strings

`cmd <<DELIM` reads lines up to a line consisting only of `DELIM`. With an
unquoted delimiter the body undergoes parameter, command and arithmetic
expansion (backslash escapes `$`, `` ` ``, `\` and newline); with any quoting in
the delimiter (`<<'EOF'`, `<<\EOF`) it is literal. `<<-` strips leading tabs
from body lines and from the delimiter line. Several here-documents may
start on one line; their bodies follow in order. Bodies under 4 KiB travel
through a pipe, larger ones through an unlinked temporary file.
`cmd <<< word` feeds the expanded word plus a newline.

## Deliberate differences from dash

Each is recorded next to its test in `tests/corpus/*.why`:

- the comma operator and recursive evaluation of variable values in `$(( ))`
  (as bash does);
- `[^...]` negates a bracket expression (libc `fnmatch`, as in bash);
- `${#@}` is the parameter count rather than the length of the joined string;
- `echo` does not interpret backslash escapes without `-e`;
- brace expansion and `<<<` exist at all (dash has neither).
